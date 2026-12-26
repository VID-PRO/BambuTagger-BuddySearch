#include "web_server.h"

#include <ArduinoJson.h>
#include <DNSServer.h>
#include <HTTPClient.h>
#include <LittleFS.h>
#include <Update.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <esp_heap_caps.h>
#include <esp_system.h>
#include <stdio.h>
#include <string.h>

#include "Inventory.h"
#include "NetworkManager.h"
#include "Settings.h"
#include "display/backlight.h"
#include "logbuf.h"
#include "ui/BuddyUi.h"
#include "version.h"
#include "web_assets.h"

WebServer server(80);

namespace {

DNSServer s_dns;
volatile uint32_t s_rebootAt = 0;
bool s_dnsStarted = false;
IPAddress s_dnsIp;

struct OtaUploadState {
  bool active = false;
  bool completed = false;
  bool ok = false;
  bool failed = false;
  char error[96] = "";
  size_t written = 0;
  size_t total = 0;
} s_otaUp;

// OTA images are first collected completely in PSRAM. Only after the network
// transfer has finished is the flash written in one go with the backlight off:
// flash erase/write pauses the cache that also feeds the PSRAM RGB framebuffer,
// which would otherwise cause visible scanout glitches during the update.
constexpr size_t kOtaMaxImage = 0x400000;  // 4 MB OTA app slot

uint8_t *s_otaImage = nullptr;
size_t s_otaImageLen = 0;
size_t s_otaImageCap = 0;

void otaImageFree() {
  if (s_otaImage) free(s_otaImage);
  s_otaImage = nullptr;
  s_otaImageLen = 0;
  s_otaImageCap = 0;
}

bool otaImageReserve(size_t need) {
  if (need <= s_otaImageCap) return true;
  if (need > kOtaMaxImage) return false;
  size_t cap = s_otaImageCap ? s_otaImageCap : 262144;
  while (cap < need) cap *= 2;
  if (cap > kOtaMaxImage) cap = kOtaMaxImage;
  uint8_t *p = (uint8_t *) heap_caps_realloc(s_otaImage, cap, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!p) return false;
  s_otaImage = p;
  s_otaImageCap = cap;
  return true;
}

bool writeImageToFlash(const uint8_t *img, size_t len, char *errOut, size_t errOutLen) {
  auto setErr = [&](const char *fallback) {
    if (!errOut || errOutLen == 0) return;
    const char *e = Update.errorString();
    strlcpy(errOut, (e && e[0]) ? e : fallback, errOutLen);
  };
  if (errOut && errOutLen) errOut[0] = '\0';
  if (len == 0) {
    if (errOut && errOutLen) strlcpy(errOut, "Die Firmware-Datei ist leer.", errOutLen);
    return false;
  }
  if (!Update.begin(len)) {
    setErr("Update konnte nicht gestartet werden.");
    return false;
  }
  uiOtaProgress(98, "Firmware wird geschrieben...");
  displayBacklightBlank();  // hide RGB scanout glitches while flash writes pause the cache
  LOG_I("OTA: schreibe %u Bytes in den Flash (Display bleibt kurz aus)", (unsigned) len);
  const size_t chunk = 4096;
  size_t off = 0;
  while (off < len) {
    size_t n = len - off;
    if (n > chunk) n = chunk;
    if (Update.write((uint8_t *) (img + off), n) != n) {
      setErr("Schreiben in den Flash fehlgeschlagen.");
      Update.abort();
      displayBacklightRestore();
      return false;
    }
    off += n;
  }
  if (!Update.end(true)) {
    setErr("Update-Abschluss fehlgeschlagen.");
    displayBacklightRestore();
    return false;
  }
  return true;
}

void scheduleReboot(uint32_t delayMs) {
  s_rebootAt = millis() + delayMs;
  if (s_rebootAt == 0) s_rebootAt = 1;
}

void addCommonHeaders() {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Access-Control-Allow-Methods", "GET, POST, PUT, DELETE, OPTIONS");
  server.sendHeader("Access-Control-Allow-Headers", "Content-Type");
}

void sendJson(int code, const JsonDocument &doc) {
  String out;
  serializeJson(doc, out);
  addCommonHeaders();
  server.sendHeader("Cache-Control", "no-store");
  server.send(code, "application/json; charset=utf-8", out);
}

void sendError(int code, const char *msg) {
  DynamicJsonDocument doc(256);
  doc["error"] = msg ? msg : "Fehler";
  sendJson(code, doc);
}

bool readJsonBody(JsonDocument &doc, String &err) {
  if (!server.hasArg("plain")) {
    err = "Leerer Request-Body";
    return false;
  }
  DeserializationError e = deserializeJson(doc, server.arg("plain"));
  if (e) {
    err = "Ungültiges JSON";
    return false;
  }
  return true;
}

void copyStr(char *dst, size_t dstLen, const char *src) { strlcpy(dst, src ? src : "", dstLen); }

bool validHostname(const char *s) {
  size_t n = strlen(s);
  if (n < 3 || n > 31) return false;
  if (!((s[0] >= 'a' && s[0] <= 'z') || (s[0] >= 'A' && s[0] <= 'Z'))) return false;
  for (size_t i = 1; i < n; i++) {
    char c = s[i];
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-')) return false;
  }
  return true;
}

bool validHexColor(const char *s) {
  if (!s || strlen(s) != 7 || s[0] != '#') return false;
  for (int i = 1; i < 7; i++) {
    char c = s[i];
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
  }
  return true;
}

bool equalsIgnoreCase(const char *a, const char *b) {
  if (!a || !b) return false;
  while (*a && *b) {
    char ca = *a, cb = *b;
    if (ca >= 'A' && ca <= 'Z') ca = (char) (ca - 'A' + 'a');
    if (cb >= 'A' && cb <= 'Z') cb = (char) (cb - 'A' + 'a');
    if (ca != cb) return false;
    a++;
    b++;
  }
  return *a == '\0' && *b == '\0';
}

void trimInPlace(char *s) {
  if (!s) return;
  char *start = s;
  while (*start == ' ' || *start == '\t') start++;
  if (start != s) memmove(s, start, strlen(start) + 1);
  size_t len = strlen(s);
  while (len > 0 && (s[len - 1] == ' ' || s[len - 1] == '\t')) s[--len] = '\0';
}

bool shelfConfigChanged(const BuddySettings &a, const BuddySettings &b) {
  for (int i = 0; i < BUDDYSEARCH_MAX_SHELVES; i++) {
    if (a.shelves[i].enabled != b.shelves[i].enabled) return true;
    if (strcmp(a.shelves[i].name, b.shelves[i].name) != 0) return true;
    if (a.shelves[i].led_pin != b.shelves[i].led_pin) return true;
    if (a.shelves[i].rows != b.shelves[i].rows) return true;
    if (a.shelves[i].cols != b.shelves[i].cols) return true;
    if (a.shelves[i].pixels_per_spool != b.shelves[i].pixels_per_spool) return true;
  }
  return false;
}

bool validateShelves(const BuddySettings &cfg, char *error, size_t errorLen) {
  int enabled = 0;
  for (int i = 0; i < BUDDYSEARCH_MAX_SHELVES; i++) {
    const ShelfConfig &sh = cfg.shelves[i];
    if (!sh.enabled) continue;
    if (sh.name[0] == '\0') {
      snprintf(error, errorLen, "Regal %d braucht einen Namen.", i + 1);
      return false;
    }
    if (!buddyPinAllowedForLed(sh.led_pin)) {
      snprintf(error, errorLen,
               "Regal %s: GPIO %d ist belegt (Display/Touch/PSRAM). Erlaubt: 10, 11, 12, 13, 17, 18.",
               sh.name, sh.led_pin);
      return false;
    }
    for (int j = 0; j < i; j++) {
      const ShelfConfig &other = cfg.shelves[j];
      if (!other.enabled) continue;
      if (equalsIgnoreCase(sh.name, other.name)) {
        snprintf(error, errorLen, "Regalname '%s' wird doppelt verwendet.", sh.name);
        return false;
      }
      if (sh.led_pin == other.led_pin) {
        snprintf(error, errorLen, "GPIO %d wird von mehreren Regalen verwendet.", sh.led_pin);
        return false;
      }
    }
    if (sh.rows < 1 || sh.rows > 12 || sh.cols < 1 || sh.cols > 12 ||
        sh.pixels_per_spool < 1 || sh.pixels_per_spool > 8) {
      snprintf(error, errorLen, "Regal %s: ungueltiges Raster (1-12 Reihen/Spalten, 1-8 Pixel).", sh.name);
      return false;
    }
    if (sh.rows * sh.cols * sh.pixels_per_spool > BUDDYSEARCH_MAX_LEDS) {
      snprintf(error, errorLen, "Regal %s: zu viele LEDs (maximal %d).", sh.name, BUDDYSEARCH_MAX_LEDS);
      return false;
    }
    enabled++;
  }
  if (enabled == 0) {
    snprintf(error, errorLen, "Mindestens ein Regal muss aktiviert sein.");
    return false;
  }
  return true;
}

void fillLedJson(JsonObject l) {
  l["brightness"] = settings.brightness;
  l["highlightColor"] = settings.highlight_color;
  l["pulse"] = settings.pulse;
  l["spoolColor"] = settings.spool_color;
  JsonArray allowed = l.createNestedArray("allowedPins");
  size_t allowedCount = 0;
  const int *allowedPins = buddyAllowedLedPins(allowedCount);
  for (size_t i = 0; i < allowedCount; i++) allowed.add(allowedPins[i]);
  JsonArray shelves = l.createNestedArray("shelves");
  for (int i = 0; i < BUDDYSEARCH_MAX_SHELVES; i++) {
    const ShelfConfig &sh = settings.shelves[i];
    JsonObject s = shelves.createNestedObject();
    s["name"] = sh.name;
    s["pin"] = sh.led_pin;
    s["enabled"] = sh.enabled;
    s["rows"] = sh.rows;
    s["cols"] = sh.cols;
    s["pixelsPerSpool"] = sh.pixels_per_spool;
    s["count"] = buddyLedsPerShelf(sh);
  }
}

void fillMetaJson(JsonObject o) {
  o["name"] = BUDDYSEARCH_NAME;
  o["version"] = BUDDYSEARCH_VERSION;
  o["build"] = String(__DATE__) + " " + __TIME__;
  char chip[56];
  snprintf(chip, sizeof(chip), "%s rev %d", ESP.getChipModel(), (int) ESP.getChipRevision());
  o["chip"] = chip;
  uint64_t mac = ESP.getEfuseMac();
  char macStr[18];
  snprintf(macStr, sizeof(macStr), "%02X:%02X:%02X:%02X:%02X:%02X", (unsigned) ((mac >> 40) & 0xFF),
           (unsigned) ((mac >> 32) & 0xFF), (unsigned) ((mac >> 24) & 0xFF),
           (unsigned) ((mac >> 16) & 0xFF), (unsigned) ((mac >> 8) & 0xFF), (unsigned) (mac & 0xFF));
  o["mac"] = macStr;
  o["uptimeSec"] = millis() / 1000UL;
  o["heapFree"] = ESP.getFreeHeap();
  o["heapTotal"] = ESP.getHeapSize();
  o["psramFree"] = ESP.getPsramSize() > 0 ? ESP.getFreePsram() : 0;
  o["psramTotal"] = ESP.getPsramSize();
  o["flashUsed"] = ESP.getSketchSize();
  o["flashTotal"] = ESP.getSketchSize() + ESP.getFreeSketchSpace();
}

void fillConfigJson(const BuddySettings &cfg, JsonObject root) {
  JsonObject net = root.createNestedObject("network");
  net["ssid"] = cfg.wifi_ssid;
  net["passSet"] = cfg.wifi_password[0] != '\0';
  net["hostname"] = cfg.hostname;
  net["apAlwaysOn"] = cfg.ap_always_on;
  net["apSsid"] = cfg.ap_ssid;
  net["apPassSet"] = cfg.ap_password[0] != '\0';

  JsonObject b = root.createNestedObject("bambuddy");
  b["url"] = cfg.bambuddy_url;
  b["apiKeySet"] = cfg.bambuddy_api_key[0] != '\0';
  b["locationFormat"] = cfg.location_format;

  fillLedJson(root.createNestedObject("led"));
}

void fillStatusJson(JsonDocument &doc) {
  JsonObject root = doc.to<JsonObject>();
  fillMetaJson(root.createNestedObject("meta"));

  bool sta = WiFi.status() == WL_CONNECTED;
  bool ap = (WiFi.getMode() & WIFI_AP) && WiFi.softAPIP() != IPAddress(0, 0, 0, 0);
  JsonObject n = root.createNestedObject("network");
  n["mode"] = sta && ap ? "ap_sta" : sta ? "sta" : ap ? "ap" : "offline";
  n["staConnected"] = sta;
  n["ssid"] = sta ? WiFi.SSID() : String(settings.wifi_ssid);
  n["ip"] = sta ? WiFi.localIP().toString() : String("");
  n["rssi"] = sta ? WiFi.RSSI() : 0;
  n["hostname"] = settings.hostname;
  n["apActive"] = ap;
  n["apSsid"] = settings.ap_ssid;
  n["apIp"] = ap ? WiFi.softAPIP().toString() : String("");
  n["apClients"] = ap ? (int) WiFi.softAPgetStationNum() : 0;

  InventorySnapshot inv = inventorySnapshot();
  JsonObject iv = root.createNestedObject("inventory");
  iv["configured"] = inv.configured;
  iv["loaded"] = inv.loaded;
  iv["loading"] = inv.loading;
  iv["error"] = inv.error;
  iv["updatedAgoSec"] = (inv.loaded && inv.updated_ms > 0) ? (int32_t)((millis() - inv.updated_ms) / 1000UL) : -1;
  iv["spoolCount"] = (int) inv.spools.size();
  int placedCount = 0;
  for (const auto &sp : inv.spools) if (sp.placed) placedCount++;
  iv["placedCount"] = placedCount;
  JsonArray spools = iv.createNestedArray("spools");
  for (const auto &sp : inv.spools) {
    JsonObject o = spools.createNestedObject();
    o["id"] = sp.id;
    o["material"] = sp.material;
    o["subtype"] = sp.subtype;
    o["brand"] = sp.brand;
    o["colorName"] = sp.color_name;
    o["colorHex"] = sp.color_hex;
    o["location"] = sp.location;
    o["shelf"] = sp.shelf;
    o["row"] = sp.row;
    o["col"] = sp.col;
    o["placed"] = sp.placed;
  }
  JsonObject sr = iv.createNestedObject("search");
  sr["query"] = inv.query;
  sr["active"] = inv.search_active;
  JsonArray mid = sr.createNestedArray("matchedIds");
  for (int id : inv.matched_ids) mid.add(id);

  fillLedJson(root.createNestedObject("led"));

  JsonObject ota = root.createNestedObject("ota");
  ota["active"] = s_otaUp.active;
  ota["progress"] = (s_otaUp.active && s_otaUp.total > 0) ? (int) (s_otaUp.written * 100 / s_otaUp.total) : 0;
  ota["error"] = s_otaUp.error;
}

void fillConfigResponse(JsonDocument &doc, bool rebootRequired) {
  JsonObject root = doc.to<JsonObject>();
  fillConfigJson(settings, root.createNestedObject("config"));
  root["rebootRequired"] = rebootRequired;
}

void fillStatusResponse() {
  DynamicJsonDocument doc(24576);
  fillStatusJson(doc);
  sendJson(200, doc);
}

// ---- Handlers --------------------------------------------------------------

void handleMeta() {
  DynamicJsonDocument doc(1024);
  fillMetaJson(doc.to<JsonObject>());
  sendJson(200, doc);
}

void handleStatus() { fillStatusResponse(); }

void handleGetConfig() {
  DynamicJsonDocument doc(6144);
  fillConfigResponse(doc, false);
  sendJson(200, doc);
}

void handleLogs() {
  const size_t maxRecs = 80;
  LogRecord *recs = (LogRecord *) malloc(sizeof(LogRecord) * maxRecs);
  if (!recs) return sendError(500, "Nicht genügend Speicher für das Protokoll.");
  size_t n = logSnapshot(recs, maxRecs);
  DynamicJsonDocument doc(16384);
  JsonArray lines = doc.createNestedArray("lines");
  for (size_t i = 0; i < n; i++) {
    JsonObject l = lines.createNestedObject();
    l["t"] = (double) recs[i].ms / 1000.0;
    char lvl[2] = {recs[i].level, 0};
    l["level"] = lvl;
    l["msg"] = String(recs[i].msg);
  }
  free(recs);
  sendJson(200, doc);
}

void handleSearch() {
  DynamicJsonDocument body(4096);
  String err;
  if (!readJsonBody(body, err)) return sendError(400, err.c_str());
  if (!body.is<JsonObject>()) return sendError(400, "Ungültiger Request");
  String q = body["query"] | "";
  if (body.containsKey("ids") && body["ids"].is<JsonArray>()) {
    std::vector<int> ids;
    JsonArray arr = body["ids"].as<JsonArray>();
    if (arr.size() <= 512) ids.reserve(arr.size());
    for (JsonVariant v : arr) {
      if (!v.is<int>()) continue;
      int id = v.as<int>();
      if (id > 0 && ids.size() <= 512) ids.push_back(id);
    }
    if (ids.empty() && q.length() == 0) inventoryClearSearch();
    else inventorySetMatchedIds(ids, q.c_str());
  } else {
    inventorySetSearch(q.c_str());
  }
  fillStatusResponse();
}

void handleClearSearch() {
  inventoryClearSearch();
  fillStatusResponse();
}

void handleInventoryRefresh() {
  inventoryFetch();
  fillStatusResponse();
}

void handlePutBambuddy() {
  DynamicJsonDocument body(2048);
  String err;
  if (!readJsonBody(body, err)) return sendError(400, err.c_str());
  if (!body.is<JsonObject>()) return sendError(400, "Ungültiger Request");

  bool changed = false;
  bool endpointChanged = false;
  bool formatChanged = false;

  if (body.containsKey("url")) {
    const char *url = body["url"] | "";
    if (strlen(url) >= sizeof(settings.bambuddy_url)) return sendError(400, "Bambuddy-URL ist zu lang.");
    if (strcmp(settings.bambuddy_url, url) != 0) {
      copyStr(settings.bambuddy_url, sizeof(settings.bambuddy_url), url);
      changed = true;
      endpointChanged = true;
    }
  }
  if (body.containsKey("apiKey")) {
    const char *key = body["apiKey"] | "";
    if (key[0] != '\0') {
      if (strlen(key) >= sizeof(settings.bambuddy_api_key)) return sendError(400, "API-Key ist zu lang.");
      if (strcmp(settings.bambuddy_api_key, key) != 0) {
        copyStr(settings.bambuddy_api_key, sizeof(settings.bambuddy_api_key), key);
        changed = true;
        endpointChanged = true;
      }
    }
  }
  if (body.containsKey("locationFormat")) {
    const char *fmt = body["locationFormat"] | "";
    if (strlen(fmt) >= BUDDYSEARCH_LOCATION_FORMAT_LEN) {
      return sendError(400, "Location-Format ist zu lang (maximal 63 Zeichen).");
    }
    char buf[BUDDYSEARCH_LOCATION_FORMAT_LEN];
    copyStr(buf, sizeof(buf), fmt);
    trimInPlace(buf);
    if (!buddyLocationFormatValid(buf)) {
      return sendError(400, "Location-Format muss {shelf}, {row} und {col} je einmal enthalten.");
    }
    if (strcmp(settings.location_format, buf) != 0) {
      copyStr(settings.location_format, sizeof(settings.location_format), buf);
      changed = true;
      formatChanged = true;
    }
  }

  if (changed) {
    settingsSave();
    LOG_I("Bambuddy-Konfiguration gespeichert (URL=%s, Location-Format=%s)", settings.bambuddy_url,
          settings.location_format);
    if (endpointChanged) inventoryRequestRefresh();
    if (formatChanged) inventoryReapplyLayout();
  }
  DynamicJsonDocument doc(6144);
  fillConfigResponse(doc, false);
  sendJson(200, doc);
}

void handlePutLed() {
  DynamicJsonDocument body(4096);
  String err;
  if (!readJsonBody(body, err)) return sendError(400, err.c_str());
  if (!body.is<JsonObject>()) return sendError(400, "Ungültiger Request");

  BuddySettings next = settings;
  if (body.containsKey("brightness")) {
    int b = body["brightness"] | -1;
    if (b < 0 || b > 100) return sendError(400, "Helligkeit muss zwischen 0 und 100 Prozent liegen.");
    next.brightness = (uint8_t) b;
  }
  if (body.containsKey("highlightColor")) {
    const char *color = body["highlightColor"] | "";
    if (!validHexColor(color)) return sendError(400, "Farbe muss das Format #RRGGBB haben.");
    copyStr(next.highlight_color, sizeof(next.highlight_color), color);
  }
  if (body.containsKey("pulse")) {
    next.pulse = body["pulse"].as<bool>();
  }
  if (body.containsKey("spoolColor")) {
    next.spool_color = body["spoolColor"].as<bool>();
  }
  if (body.containsKey("shelves")) {
    if (!body["shelves"].is<JsonArray>()) return sendError(400, "shelves muss eine Liste sein.");
    JsonArray arr = body["shelves"].as<JsonArray>();
    if (arr.size() > BUDDYSEARCH_MAX_SHELVES) {
      char msg[64];
      snprintf(msg, sizeof(msg), "Es werden maximal %d Regale unterstuetzt.", BUDDYSEARCH_MAX_SHELVES);
      return sendError(400, msg);
    }
    for (size_t i = 0; i < arr.size(); i++) {
      if (!arr[i].is<JsonObject>()) return sendError(400, "Ungueltiger Regaleintrag.");
      JsonObject o = arr[i];
      ShelfConfig &sh = next.shelves[i];
      if (o.containsKey("name")) {
        const char *nm = o["name"] | "";
        if (strlen(nm) >= sizeof(sh.name)) return sendError(400, "Regalname darf maximal 31 Zeichen lang sein.");
        copyStr(sh.name, sizeof(sh.name), nm);
        trimInPlace(sh.name);
        if (strlen(sh.name) == 0 && (o["enabled"] | false)) {
          char msg[64];
          snprintf(msg, sizeof(msg), "Regal %u braucht einen Namen.", (unsigned) (i + 1));
          return sendError(400, msg);
        }
      }
      if (o.containsKey("pin")) {
        int pin = o["pin"] | -1;
        if (!buddyPinAllowedForLed(pin)) {
          return sendError(400, "Regal-GPIO ist belegt. Erlaubt: 10, 11, 12, 13, 17, 18.");
        }
        sh.led_pin = pin;
      }
      if (o.containsKey("enabled")) {
        sh.enabled = o["enabled"].as<bool>();
      }
      if (o.containsKey("rows")) {
        int v = o["rows"] | -1;
        if (v < 1 || v > 12) return sendError(400, "Reihen pro Regal muessen zwischen 1 und 12 liegen.");
        sh.rows = v;
      }
      if (o.containsKey("cols")) {
        int v = o["cols"] | -1;
        if (v < 1 || v > 12) return sendError(400, "Spalten pro Regal muessen zwischen 1 und 12 liegen.");
        sh.cols = v;
      }
      if (o.containsKey("pixelsPerSpool")) {
        int v = o["pixelsPerSpool"] | -1;
        if (v < 1 || v > 8) return sendError(400, "Pixel pro Spule muessen zwischen 1 und 8 liegen.");
        sh.pixels_per_spool = v;
      }
      if ((long) sh.rows * sh.cols * sh.pixels_per_spool > BUDDYSEARCH_MAX_LEDS) {
        char msg[80];
        snprintf(msg, sizeof(msg), "Regal %u hat zu viele LEDs (maximal %d).", (unsigned) (i + 1),
                 BUDDYSEARCH_MAX_LEDS);
        return sendError(400, msg);
      }
    }
  }

  char validationError[128] = "";
  bool shelvesChanged = shelfConfigChanged(next, settings);
  if (shelvesChanged && !validateShelves(next, validationError, sizeof(validationError))) {
    return sendError(400, validationError);
  }

  bool changed = next.brightness != settings.brightness || next.pulse != settings.pulse ||
                 next.spool_color != settings.spool_color ||
                 strcasecmp(next.highlight_color, settings.highlight_color) != 0 || shelvesChanged;
  if (changed) {
    settings = next;
    // Keep the backlight off for the whole apply cycle: flash write, layout
    // update and the synchronous LVGL page rebuild/flush. This prevents any
    // partial RGB scanout during the rebuild from being visible as flicker.
    displayBacklightBlank();
    settingsSave();
    LOG_I("LED-Konfiguration gespeichert (%d Regal(e), Helligkeit %u%%, Farbe %s, Spulenfarbe %s, Puls %s)",
          buddyEnabledShelves(), settings.brightness, settings.highlight_color,
          settings.spool_color ? "an" : "aus", settings.pulse ? "an" : "aus");
    if (shelvesChanged) inventoryReapplyLayout();
    uiApplySettingsNow();
    displayBacklightRestore();
  }
  DynamicJsonDocument doc(6144);
  fillConfigResponse(doc, false);
  sendJson(200, doc);
}

void handlePutWifi() {
  DynamicJsonDocument body(2048);
  String err;
  if (!readJsonBody(body, err)) return sendError(400, err.c_str());
  if (!body.is<JsonObject>()) return sendError(400, "Ungültiger Request");

  bool changed = false;
  if (body.containsKey("ssid")) {
    const char *ssid = body["ssid"] | "";
    if (strlen(ssid) > 32) return sendError(400, "WLAN-Name ist zu lang.");
    if (strcmp(settings.wifi_ssid, ssid) != 0) {
      copyStr(settings.wifi_ssid, sizeof(settings.wifi_ssid), ssid);
      changed = true;
    }
  }
  if (body.containsKey("pass")) {
    const char *pass = body["pass"] | "";
    if (strlen(pass) >= sizeof(settings.wifi_password)) return sendError(400, "WLAN-Passwort ist zu lang.");
    if (pass[0] != '\0' && strcmp(settings.wifi_password, pass) != 0) {
      copyStr(settings.wifi_password, sizeof(settings.wifi_password), pass);
      changed = true;
    }
  }
  if (body.containsKey("hostname")) {
    const char *hn = body["hostname"] | "";
    if (hn[0] != '\0' && strcmp(settings.hostname, hn) != 0) {
      if (!validHostname(hn)) return sendError(400, "Ungültiger Hostname (3-31 Zeichen, Beginn mit Buchstabe).");
      copyStr(settings.hostname, sizeof(settings.hostname), hn);
      for (char *p = settings.hostname; *p; p++) {
        if (*p >= 'A' && *p <= 'Z') *p = (char)(*p - 'A' + 'a');
      }
      changed = true;
    }
  }
  if (body.containsKey("apAlwaysOn")) {
    bool v = body["apAlwaysOn"].as<bool>();
    if (v != settings.ap_always_on) {
      settings.ap_always_on = v;
      changed = true;
    }
  }
  if (body.containsKey("apSsid")) {
    const char *s = body["apSsid"] | "";
    size_t len = strlen(s);
    if (len < 8 || len > 32) return sendError(400, "Hotspot-Name muss 8-32 Zeichen lang sein.");
    if (strcmp(settings.ap_ssid, s) != 0) {
      copyStr(settings.ap_ssid, sizeof(settings.ap_ssid), s);
      changed = true;
    }
  }
  if (body.containsKey("apPass")) {
    const char *p = body["apPass"] | "";
    if (p[0] != '\0') {
      size_t len = strlen(p);
      if (len < 8 || len >= sizeof(settings.ap_password)) {
        return sendError(400, "Hotspot-Passwort muss 8-64 Zeichen lang sein.");
      }
      if (strcmp(settings.ap_password, p) != 0) {
        copyStr(settings.ap_password, sizeof(settings.ap_password), p);
        changed = true;
      }
    }
  }
  if (changed) {
    settingsSave();
    LOG_I("Netzwerk-Konfiguration gespeichert - Neustart");
    scheduleReboot(1000);
  }
  DynamicJsonDocument doc(6144);
  fillConfigResponse(doc, changed);
  sendJson(200, doc);
}

void handleWifiScan() {
  addCommonHeaders();
  server.send(200, "application/json; charset=utf-8", networkScanJson());
}

void failOta(const char *msg) {
  if (msg && msg[0]) strlcpy(s_otaUp.error, msg, sizeof(s_otaUp.error));
  else strlcpy(s_otaUp.error, "Update fehlgeschlagen", sizeof(s_otaUp.error));
  s_otaUp.failed = true;
  s_otaUp.ok = false;
  s_otaUp.active = false;
  uiOtaEnd();
  LOG_E("OTA fehlgeschlagen: %s", s_otaUp.error);
}

void handleOtaUpload() {
  HTTPUpload &up = server.upload();
  static int s_lastUploadPct = -1;
  switch (up.status) {
    case UPLOAD_FILE_START: {
      memset(&s_otaUp, 0, sizeof(s_otaUp));
      otaImageFree();
      s_otaUp.active = true;
      s_lastUploadPct = -1;
      int contentLen = server.clientContentLength();
      s_otaUp.total = contentLen > 600 ? (size_t) contentLen - 400 : 0;
      if (contentLen > (int) kOtaMaxImage) {
        failOta("Die Firmware-Datei ist zu gross.");
        return;
      }
      if (!otaImageReserve(contentLen > 0 ? (size_t) contentLen : 262144)) {
        failOta("Nicht genug PSRAM fuer die Firmware-Datei.");
        return;
      }
      uiOtaBegin("Firmware wird empfangen...");
      LOG_I("OTA-Upload gestartet (%d Bytes)", contentLen);
      break;
    }
    case UPLOAD_FILE_WRITE: {
      if (!s_otaUp.active || s_otaUp.failed) return;
      if (!otaImageReserve(s_otaImageLen + up.currentSize)) {
        otaImageFree();
        failOta("Die Firmware-Datei ist zu gross.");
        return;
      }
      memcpy(s_otaImage + s_otaImageLen, up.buf, up.currentSize);
      s_otaImageLen += up.currentSize;
      s_otaUp.written = s_otaImageLen;
      if (s_otaUp.total > 0) {
        int pct = (int) (s_otaUp.written * 100 / s_otaUp.total);
        if (pct > 99) pct = 99;
        if (s_lastUploadPct < 0 || pct / 5 != s_lastUploadPct / 5) {
          s_lastUploadPct = pct;
          char msg[64];
          snprintf(msg, sizeof(msg), "Firmware wird empfangen... %d%%", pct);
          uiOtaProgress(pct, msg);
        }
      }
      break;
    }
    case UPLOAD_FILE_END: {
      s_otaUp.completed = true;
      if (s_otaUp.failed) {
        otaImageFree();
        s_otaUp.active = false;
        return;
      }
      if (s_otaImageLen == 0) {
        otaImageFree();
        failOta("Die Firmware-Datei ist leer.");
        return;
      }
      char err[96];
      size_t len = s_otaImageLen;
      bool ok = writeImageToFlash(s_otaImage, len, err, sizeof(err));
      otaImageFree();
      if (!ok) {
        failOta(err);
        return;
      }
      s_otaUp.written = len;
      s_otaUp.active = false;
      s_otaUp.ok = true;
      uiOtaProgress(100, "Update abgeschlossen! Neustart...");
      LOG_I("OTA-Abbild geschrieben (%u Bytes)", (unsigned) len);
      break;
    }
    case UPLOAD_FILE_ABORTED: {
      s_otaUp.completed = true;
      otaImageFree();
      if (!s_otaUp.failed) failOta("Upload wurde abgebrochen.");
      break;
    }
    default:
      break;
  }
}

// ---- GitHub release OTA -----------------------------------------------------

struct GhReleaseInfo {
  bool ok = false;
  bool update = false;
  String tag;
  String url;
  int size = 0;
  String error;
};

static const char *const GITHUB_REPO = "VID-PRO/BambuTagger-BuddySearch";

static String currentVersionClean() {
  String v = BUDDYSEARCH_VERSION;
  if (v.startsWith("v") || v.startsWith("V")) v = v.substring(1);
  return v;
}

static bool releaseVerNewer(const String &a, const String &b) {
  int va[3] = {0, 0, 0}, vb[3] = {0, 0, 0};
  auto parse = [](const String &s, int out[3]) {
    int comp = 0;
    for (size_t i = 0; i < s.length() && comp < 3; i++) {
      char c = s[i];
      if (c == '.') comp++;
      else if (c >= '0' && c <= '9') out[comp] = out[comp] * 10 + (c - '0');
    }
  };
  parse(a, va);
  parse(b, vb);
  for (int i = 0; i < 3; i++) {
    if (va[i] != vb[i]) return va[i] > vb[i];
  }
  return false;
}

static GhReleaseInfo fetchLatestRelease() {
  GhReleaseInfo r;
  if (WiFi.status() != WL_CONNECTED) {
    r.error = "Keine WLAN-Verbindung.";
    return r;
  }
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.setTimeout(12000);
  http.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);
  if (!http.begin(client, String("https://api.github.com/repos/") + GITHUB_REPO + "/releases/latest")) {
    r.error = "GitHub-Verbindung fehlgeschlagen.";
    return r;
  }
  http.addHeader("User-Agent", String("BambuTagger-BuddySearch/") + BUDDYSEARCH_VERSION);
  http.addHeader("Accept", "application/vnd.github+json");
  int code = http.GET();
  if (code != 200) {
    if (code == 404) r.error = "Kein GitHub-Release gefunden.";
    else r.error = String("GitHub API HTTP ") + code;
    http.end();
    return r;
  }
  DynamicJsonDocument filter(512);
  filter["tag_name"] = true;
  JsonObject fa = filter.createNestedArray("assets").createNestedObject();
  fa["name"] = true;
  fa["browser_download_url"] = true;
  fa["size"] = true;
  DynamicJsonDocument doc(8192);
  DeserializationError err = deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
  http.end();
  if (err) {
    r.error = String("JSON: ") + err.c_str();
    return r;
  }
  String tag = doc["tag_name"] | "";
  if (tag.startsWith("v") || tag.startsWith("V")) tag = tag.substring(1);
  if (tag.length() == 0) {
    r.error = "Kein Release-Tag gefunden.";
    return r;
  }
  // Never pick the factory image for OTA - only app-only images are safe.
  // The headless N16R8 build must not pull the display firmware (and vice versa).
#ifdef BUDDYSEARCH_HEADLESS
  static const char *const preferred[] = {"BambuTagger-BuddySearch-headless-ota.bin"};
#else
  static const char *const preferred[] = {"BambuTagger-BuddySearch-ota.bin", "firmware.bin"};
#endif
  String url, assetName;
  int size = 0;
  JsonArray assets = doc["assets"].as<JsonArray>();
  for (const char *want : preferred) {
    for (JsonObject asset : assets) {
      String name = asset["name"] | "";
      if (name == want) {
        url = asset["browser_download_url"] | "";
        assetName = name;
        size = asset["size"] | 0;
        break;
      }
    }
    if (url.length() > 0) break;
  }
  if (url.length() == 0) {
    r.error = "Release enthaelt kein OTA-Image (BambuTagger-BuddySearch-ota.bin / firmware.bin).";
    return r;
  }
  r.tag = tag;
  r.url = url;
  r.size = size;
  r.ok = true;
  r.update = releaseVerNewer(tag, currentVersionClean());
  LOG_I("GitHub-Release: v%s, Asset %s (%d Bytes), Update=%s", tag.c_str(), assetName.c_str(), size,
        r.update ? "ja" : "nein");
  return r;
}

void handleOtaCheck() {
  GhReleaseInfo info = fetchLatestRelease();
  DynamicJsonDocument doc(768);
  doc["ok"] = info.ok;
  doc["current"] = String("v") + BUDDYSEARCH_VERSION;
  if (!info.ok) {
    doc["error"] = info.error;
  } else {
    doc["latest"] = String("v") + info.tag;
    doc["tag"] = info.tag;
    doc["update"] = info.update;
    doc["size"] = info.size;
  }
  sendJson(200, doc);
}

void handleOtaGithub() {
  if (s_otaUp.active) {
    return sendError(409, "Auf dem Geraet laeuft bereits ein Firmware-Update.");
  }
  GhReleaseInfo info = fetchLatestRelease();
  if (!info.ok) return sendError(502, info.error.c_str());
  if (!info.update) return sendError(409, "Bereits aktuell.");

  memset(&s_otaUp, 0, sizeof(s_otaUp));
  s_otaUp.active = true;
  s_otaUp.total = info.size > 0 ? (size_t) info.size : 0;
  uiOtaBegin("GitHub-Release wird geladen...");
  LOG_I("GitHub-OTA gestartet: v%s (%d Bytes)", info.tag.c_str(), info.size);

  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.setTimeout(30000);
  http.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);
  if (!http.begin(client, info.url)) {
    failOta("Download-Verbindung fehlgeschlagen");
    return sendError(502, s_otaUp.error);
  }
  http.addHeader("User-Agent", String("BambuTagger-BuddySearch/") + BUDDYSEARCH_VERSION);
  int code = http.GET();
  if (code != 200) {
    http.end();
    char msg[64];
    snprintf(msg, sizeof(msg), "Download-Fehler (HTTP %d)", code);
    failOta(msg);
    return sendError(502, s_otaUp.error);
  }
  int contentSize = http.getSize();
  if (s_otaUp.total == 0 && contentSize > 0) s_otaUp.total = (size_t) contentSize;
  if ((contentSize > 0 && (size_t) contentSize > kOtaMaxImage) ||
      (s_otaUp.total > kOtaMaxImage)) {
    http.end();
    failOta("Die Firmware-Datei ist zu gross.");
    return sendError(502, s_otaUp.error);
  }
  otaImageFree();
  size_t reserveBytes = contentSize > 0 ? (size_t) contentSize
                       : (s_otaUp.total > 0 ? s_otaUp.total : 262144);
  if (!otaImageReserve(reserveBytes)) {
    http.end();
    failOta("Nicht genug PSRAM fuer die Firmware-Datei.");
    return sendError(500, s_otaUp.error);
  }
  WiFiClient *stream = http.getStreamPtr();
  uint8_t *buf = (uint8_t *) malloc(1024);
  if (!buf) {
    http.end();
    otaImageFree();
    failOta("Speicherreservierung fehlgeschlagen");
    return sendError(500, s_otaUp.error);
  }
  bool writeOk = true;
  int lastPct = -1;
  uint32_t t0 = millis();
  while (http.connected() && (contentSize <= 0 || s_otaImageLen < (size_t) contentSize)) {
    if ((uint32_t) (millis() - t0) > 180000UL) {
      writeOk = false;
      break;
    }
    int avail = stream->available();
    if (avail > 0) {
      int toRead = avail > 1024 ? 1024 : avail;
      int n = stream->readBytes(buf, toRead);
      if (n <= 0) break;
      if (!otaImageReserve(s_otaImageLen + (size_t) n)) {
        writeOk = false;
        failOta("Die Firmware-Datei ist zu gross.");
        break;
      }
      memcpy(s_otaImage + s_otaImageLen, buf, (size_t) n);
      s_otaImageLen += (size_t) n;
      s_otaUp.written = s_otaImageLen;
      if (s_otaUp.total > 0) {
        int pct = (int) (s_otaUp.written * 100 / s_otaUp.total);
        if (pct > 99) pct = 99;
        if (lastPct < 0 || pct / 5 != lastPct / 5) {
          lastPct = pct;
          char msg[64];
          snprintf(msg, sizeof(msg), "Firmware wird geladen... %d%%", pct);
          uiOtaProgress(pct, msg);
        }
      }
    } else {
      delay(2);
    }
    if (contentSize <= 0 && !http.connected()) break;
  }
  free(buf);
  http.end();

  if (!writeOk || s_otaImageLen == 0 ||
      (contentSize > 0 && s_otaImageLen != (size_t) contentSize)) {
    otaImageFree();
    if (!s_otaUp.failed) failOta("Download unvollstaendig");
    return sendError(500, s_otaUp.error);
  }

  char err[96];
  size_t imageLen = s_otaImageLen;
  bool flashOk = writeImageToFlash(s_otaImage, imageLen, err, sizeof(err));
  otaImageFree();
  if (!flashOk) {
    failOta(err);
    return sendError(500, s_otaUp.error);
  }
  s_otaUp.written = imageLen;
  s_otaUp.active = false;
  s_otaUp.ok = true;
  uiOtaProgress(100, "Update abgeschlossen! Neustart...");
  DynamicJsonDocument doc(192);
  doc["ok"] = true;
  doc["tag"] = String("v") + info.tag;
  doc["size"] = (uint32_t) imageLen;
  sendJson(200, doc);
  LOG_I("GitHub-OTA erfolgreich (v%s, %u Bytes) - Neustart in 1,5 s", info.tag.c_str(),
        (unsigned) imageLen);
  scheduleReboot(1500);
}

void handleOtaPost() {
  if (!s_otaUp.completed) return sendError(400, "Keine Firmware-Datei empfangen.");
  bool ok = s_otaUp.ok;
  char err[96];
  strlcpy(err, s_otaUp.error, sizeof(err));
  s_otaUp.completed = false;
  if (!ok) {
    if (err[0] == '\0') strlcpy(err, "Update fehlgeschlagen", sizeof(err));
    return sendError(400, err);
  }
  DynamicJsonDocument doc(64);
  doc["ok"] = true;
  sendJson(200, doc);
  LOG_I("OTA erfolgreich - Neustart in 1,2 s");
  scheduleReboot(1200);
}

void handleReboot() {
  DynamicJsonDocument doc(64);
  doc["ok"] = true;
  sendJson(200, doc);
  LOG_I("Neustart über Web-Oberfläche");
  scheduleReboot(500);
}

void handleReset() {
  DynamicJsonDocument body(128);
  String err;
  if (!readJsonBody(body, err)) return sendError(400, err.c_str());
  const char *confirm = body["confirm"] | "";
  if (strcmp(confirm, "RESET") != 0) return sendError(400, "Bitte mit RESET bestätigen.");
  LOG_W("Werkseinstellungen wiederhergestellt");
  settingsReset();
  DynamicJsonDocument doc(64);
  doc["ok"] = true;
  sendJson(200, doc);
  scheduleReboot(900);
}

// ---- Assets / captive portal ----------------------------------------------

void serveAsset(const WebAsset *asset) {
  addCommonHeaders();
  server.sendHeader("Content-Encoding", "gzip");
  server.sendHeader("Vary", "Accept-Encoding");
  server.sendHeader("Cache-Control", "no-cache");
  server.send_P(200, asset->content_type, (const char *) asset->data, asset->length);
}

bool isCaptiveProbe(const String &uri) {
  static const char *probes[] = {"/generate_204", "/gen_204", "/hotspot-detect.html", "/library/test/success.html",
                                 "/connecttest.txt", "/ncsi.txt", "/fwlink", "/redirect", "/canonical.html"};
  for (const char *p : probes) {
    if (uri == p) return true;
  }
  return false;
}

void handleNotFound() {
  String uri = server.uri();
  if (server.method() == HTTP_OPTIONS) {
    addCommonHeaders();
    server.send(204, "text/plain", "");
    return;
  }
  if (uri.startsWith("/api/")) return sendError(404, "Unbekannter API-Endpunkt");
  if (server.method() != HTTP_GET && server.method() != HTTP_HEAD) {
    addCommonHeaders();
    server.send(405, "text/plain", "Method Not Allowed");
    return;
  }
  if (isCaptiveProbe(uri)) {
    bool ap = (WiFi.getMode() & WIFI_AP) && WiFi.softAPIP() != IPAddress(0, 0, 0, 0);
    if (ap) {
      server.sendHeader("Location", String("http://") + WiFi.softAPIP().toString() + "/");
      server.send(302, "text/plain", "");
    } else {
      server.send(204, "text/plain", "");
    }
    return;
  }
  const WebAsset *asset = webAssetFind(uri.c_str());
  if (asset) {
    serveAsset(asset);
    return;
  }
  int slash = uri.lastIndexOf('/');
  String last = slash >= 0 ? uri.substring(slash + 1) : uri;
  if (last.indexOf('.') >= 0) {
    addCommonHeaders();
    server.send(404, "text/plain", "Not found");
    return;
  }
  const WebAsset *index = webAssetFind("/");
  if (index) {
    serveAsset(index);
    return;
  }
  addCommonHeaders();
  server.send(404, "text/plain", "Not found");
}

void setupRoutes() {
  server.on("/api/meta", HTTP_GET, handleMeta);
  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/api/config", HTTP_GET, handleGetConfig);
  server.on("/api/logs", HTTP_GET, handleLogs);

  server.on("/api/search", HTTP_POST, handleSearch);
  server.on("/api/search/clear", HTTP_POST, handleClearSearch);
  server.on("/api/inventory/refresh", HTTP_POST, handleInventoryRefresh);

  server.on("/api/config/bambuddy", HTTP_PUT, handlePutBambuddy);
  server.on("/api/config/led", HTTP_PUT, handlePutLed);
  server.on("/api/config/wifi", HTTP_PUT, handlePutWifi);
  server.on("/api/wifi/scan", HTTP_POST, handleWifiScan);

  server.on("/api/ota", HTTP_POST, handleOtaPost, handleOtaUpload);
  server.on("/api/ota/check", HTTP_GET, handleOtaCheck);
  server.on("/api/ota/github", HTTP_POST, handleOtaGithub);
  server.on("/api/system/reboot", HTTP_POST, handleReboot);
  server.on("/api/system/reset", HTTP_POST, handleReset);

  server.onNotFound(handleNotFound);
}

}  // namespace

bool webOtaActive() { return s_otaUp.active; }

void setupWebServer() {
  setupRoutes();
  server.begin();
  LOG_I("Webserver gestartet (Web-Build %s)", WEB_BUILD_ID);
}

void webLoop() {
  server.handleClient();

  bool ap = (WiFi.getMode() & WIFI_AP) && WiFi.softAPIP() != IPAddress(0, 0, 0, 0);
  if (ap) {
    IPAddress ip = WiFi.softAPIP();
    if (!s_dnsStarted || s_dnsIp != ip) {
      if (s_dnsStarted) s_dns.stop();
      s_dns.start(53, "*", ip);
      s_dnsIp = ip;
      s_dnsStarted = true;
    }
    s_dns.processNextRequest();
  } else if (s_dnsStarted) {
    s_dns.stop();
    s_dnsStarted = false;
  }

  if (s_rebootAt != 0 && (int32_t) (millis() - s_rebootAt) >= 0) {
    s_rebootAt = 0;
    delay(60);
    ESP.restart();
  }
}
