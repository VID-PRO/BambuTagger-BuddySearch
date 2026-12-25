#include "web_server.h"

#include <ArduinoJson.h>
#include <DNSServer.h>
#include <HTTPClient.h>
#include <LittleFS.h>
#include <Update.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <esp_system.h>
#include <stdio.h>
#include <string.h>

#include "BuddyLeds.h"
#include "Inventory.h"
#include "NetworkManager.h"
#include "Settings.h"
#include "logbuf.h"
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
    if (cfg.status_led_enabled && sh.led_pin == cfg.status_led_pin) {
      snprintf(error, errorLen, "GPIO %d wird bereits von der Status-LED verwendet.", sh.led_pin);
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
  l["rows"] = settings.rows;
  l["cols"] = settings.cols;
  l["pixelsPerSpool"] = settings.pixels_per_spool;
  l["count"] = buddyLedsPerShelf();
  l["statusLedEnabled"] = settings.status_led_enabled;
  l["statusLedPin"] = settings.status_led_pin;
  JsonArray shelves = l.createNestedArray("shelves");
  for (int i = 0; i < BUDDYSEARCH_MAX_SHELVES; i++) {
    JsonObject s = shelves.createNestedObject();
    s["name"] = settings.shelves[i].name;
    s["pin"] = settings.shelves[i].led_pin;
    s["enabled"] = settings.shelves[i].enabled;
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
  b["rows"] = cfg.rows;
  b["cols"] = cfg.cols;
  b["pixelsPerSpool"] = cfg.pixels_per_spool;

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
  DynamicJsonDocument body(1024);
  String err;
  if (!readJsonBody(body, err)) return sendError(400, err.c_str());
  if (!body.is<JsonObject>()) return sendError(400, "Ungültiger Request");
  String q = body["query"] | "";
  inventorySetSearch(q.c_str());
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
  bool reboot = false;

  if (body.containsKey("url")) {
    const char *url = body["url"] | "";
    if (strlen(url) >= sizeof(settings.bambuddy_url)) return sendError(400, "Bambuddy-URL ist zu lang.");
    if (strcmp(settings.bambuddy_url, url) != 0) {
      copyStr(settings.bambuddy_url, sizeof(settings.bambuddy_url), url);
      changed = true;
    }
  }
  if (body.containsKey("apiKey")) {
    const char *key = body["apiKey"] | "";
    if (key[0] != '\0') {
      if (strlen(key) >= sizeof(settings.bambuddy_api_key)) return sendError(400, "API-Key ist zu lang.");
      if (strcmp(settings.bambuddy_api_key, key) != 0) {
        copyStr(settings.bambuddy_api_key, sizeof(settings.bambuddy_api_key), key);
        changed = true;
      }
    }
  }
  if (body.containsKey("rows") || body.containsKey("cols") || body.containsKey("pixelsPerSpool")) {
    int rows = body.containsKey("rows") ? (int) body["rows"].as<int>() : settings.rows;
    int cols = body.containsKey("cols") ? (int) body["cols"].as<int>() : settings.cols;
    int pps = body.containsKey("pixelsPerSpool") ? (int) body["pixelsPerSpool"].as<int>() : settings.pixels_per_spool;
    if (rows < 1 || rows > 12 || cols < 1 || cols > 12 || pps < 1 || pps > 8) {
      return sendError(400, "Ungültige Schrank-Geometrie.");
    }
    if (rows * cols * pps > BUDDYSEARCH_MAX_LEDS) {
      return sendError(400, "Zu viele LEDs (maximal 300).");
    }
    if (rows != settings.rows || cols != settings.cols || pps != settings.pixels_per_spool) {
      settings.rows = rows;
      settings.cols = cols;
      settings.pixels_per_spool = pps;
      changed = true;
      reboot = true;
    }
  }

  if (changed) {
    settingsSave();
    LOG_I("Bambuddy-Konfiguration gespeichert (URL=%s, %dx%d, %d Pixel/Spule)", settings.bambuddy_url,
          settings.rows, settings.cols, settings.pixels_per_spool);
    if (reboot) scheduleReboot(1200);
    else inventoryRequestRefresh();
  }
  DynamicJsonDocument doc(6144);
  fillConfigResponse(doc, reboot);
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
  if (body.containsKey("statusLedEnabled")) {
    next.status_led_enabled = body["statusLedEnabled"].as<bool>();
  }
  if (body.containsKey("statusLedPin")) {
    int pin = body["statusLedPin"] | -1;
    if (!buddyPinAllowedForLed(pin)) {
      return sendError(400, "Status-LED: GPIO ist belegt. Erlaubt: 10, 11, 12, 13, 17, 18.");
    }
    next.status_led_pin = pin;
  }

  if (body.containsKey("shelves")) {
    if (!body["shelves"].is<JsonArray>()) return sendError(400, "shelves muss eine Liste sein.");
    JsonArray arr = body["shelves"].as<JsonArray>();
    if (arr.size() > BUDDYSEARCH_MAX_SHELVES) {
      char msg[64];
      snprintf(msg, sizeof(msg), "Es werden maximal %d Regale unterstützt.", BUDDYSEARCH_MAX_SHELVES);
      return sendError(400, msg);
    }
    for (size_t i = 0; i < arr.size(); i++) {
      if (!arr[i].is<JsonObject>()) return sendError(400, "Ungültiger Regaleintrag.");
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
    }
  }

  char validationError[96] = "";
  bool shelvesChanged = shelfConfigChanged(next, settings);
  if ((shelvesChanged || body.containsKey("statusLedEnabled") || body.containsKey("statusLedPin")) &&
      !validateShelves(next, validationError, sizeof(validationError))) {
    return sendError(400, validationError);
  }

  bool changed = next.brightness != settings.brightness || next.pulse != settings.pulse ||
                 strcasecmp(next.highlight_color, settings.highlight_color) != 0 ||
                 next.status_led_enabled != settings.status_led_enabled ||
                 next.status_led_pin != settings.status_led_pin || shelvesChanged;
  if (changed) {
    settings = next;
    settingsSave();
    LOG_I("LED-Konfiguration gespeichert (%d Regal(e), Helligkeit %u%%, Farbe %s, Puls %s, Status-LED %s an GPIO %d)",
          buddyEnabledShelves(), settings.brightness, settings.highlight_color, settings.pulse ? "an" : "aus",
          settings.status_led_enabled ? "an" : "aus", settings.status_led_pin);
    if (shelvesChanged) inventoryRequestRefresh();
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
  buddyLedsSetOtaActive(false);
  LOG_E("OTA fehlgeschlagen: %s", s_otaUp.error);
}

void handleOtaUpload() {
  HTTPUpload &up = server.upload();
  switch (up.status) {
    case UPLOAD_FILE_START: {
      memset(&s_otaUp, 0, sizeof(s_otaUp));
      s_otaUp.active = true;
      buddyLedsSetOtaActive(true);
      int contentLen = server.clientContentLength();
      s_otaUp.total = contentLen > 600 ? (size_t) contentLen - 400 : 0;
      if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
        failOta(Update.errorString());
        return;
      }
      LOG_I("OTA-Upload gestartet (%d Bytes)", contentLen);
      break;
    }
    case UPLOAD_FILE_WRITE: {
      if (!s_otaUp.active || s_otaUp.failed) return;
      size_t written = Update.write(up.buf, up.currentSize);
      if (written != up.currentSize) {
        Update.abort();
        failOta(Update.errorString());
        return;
      }
      s_otaUp.written += written;
      break;
    }
    case UPLOAD_FILE_END: {
      s_otaUp.completed = true;
      if (s_otaUp.failed) {
        Update.abort();
        s_otaUp.active = false;
        return;
      }
      if (s_otaUp.written == 0) {
        Update.abort();
        failOta("Die Firmware-Datei ist leer.");
        return;
      }
      if (!Update.end(true)) {
        failOta(Update.errorString());
        return;
      }
      s_otaUp.active = false;
      s_otaUp.ok = true;
      buddyLedsSetOtaActive(false);
      LOG_I("OTA-Abbild geschrieben (%u Bytes)", (unsigned) s_otaUp.written);
      break;
    }
    case UPLOAD_FILE_ABORTED: {
      s_otaUp.completed = true;
      Update.abort();
      buddyLedsSetOtaActive(false);
      if (!s_otaUp.failed) failOta("Upload wurde abgebrochen.");
      break;
    }
    default:
      break;
  }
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
  server.on("/api/system/reboot", HTTP_POST, handleReboot);
  server.on("/api/system/reset", HTTP_POST, handleReset);

  server.onNotFound(handleNotFound);
}

}  // namespace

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
