#include "Settings.h"

#include <ArduinoJson.h>
#include <LittleFS.h>
#include <ctype.h>
#include <string.h>

BuddySettings settings;

namespace {

bool s_fsReady = false;
const int s_allowedPins[] = {10, 11, 12, 13, 17, 18};

void copyField(char *dst, size_t dstLen, const char *value) {
  if (!dst || dstLen == 0) return;
  if (!value) value = "";
  strlcpy(dst, value, dstLen);
}

int clampInt(int v, int lo, int hi) {
  if (v < lo) return lo;
  if (v > hi) return hi;
  return v;
}

bool namesEqual(const char *a, const char *b) {
  if (!a || !b) return false;
  while (*a && *b) {
    if (tolower((unsigned char) *a) != tolower((unsigned char) *b)) return false;
    a++;
    b++;
  }
  return *a == '\0' && *b == '\0';
}

void sanitizeSettings() {
  if (strlen(settings.hostname) < 3) copyField(settings.hostname, sizeof(settings.hostname), "bambutagger-buddysearch");
  for (char *p = settings.hostname; *p; p++) {
    if (*p >= 'A' && *p <= 'Z') *p = (char)(*p - 'A' + 'a');
  }
  if (strlen(settings.ap_ssid) < 8) copyField(settings.ap_ssid, sizeof(settings.ap_ssid), "BambuTagger-BuddySearch");
  if (strlen(settings.ap_password) < 8) copyField(settings.ap_password, sizeof(settings.ap_password), "987654321");

  const int defaults[BUDDYSEARCH_MAX_SHELVES] = {
      BUDDYSEARCH_SHELF_PIN_DFLT_0, BUDDYSEARCH_SHELF_PIN_DFLT_1,
      BUDDYSEARCH_SHELF_PIN_DFLT_2, BUDDYSEARCH_SHELF_PIN_DFLT_3,
  };
  bool anyEnabled = false;
  for (int i = 0; i < BUDDYSEARCH_MAX_SHELVES; i++) {
    ShelfConfig &sh = settings.shelves[i];
    if (!buddyPinAllowedForLed(sh.led_pin)) sh.led_pin = defaults[i];
    sh.rows = clampInt(sh.rows, 1, 12);
    sh.cols = clampInt(sh.cols, 1, 12);
    sh.pixels_per_spool = clampInt(sh.pixels_per_spool, 1, 8);
    if (sh.rows * sh.cols * sh.pixels_per_spool > BUDDYSEARCH_MAX_LEDS) {
      sh.rows = BUDDYSEARCH_DEFAULT_ROWS;
      sh.cols = BUDDYSEARCH_DEFAULT_COLS;
      sh.pixels_per_spool = BUDDYSEARCH_DEFAULT_PIXELS;
    }
    for (char *p = sh.name; *p; p++) {
      if (*p == '\r' || *p == '\n') *p = '\0';
    }
    // trim leading/trailing spaces
    char *start = sh.name;
    while (*start == ' ') start++;
    if (start != sh.name) memmove(sh.name, start, strlen(start) + 1);
    size_t len = strlen(sh.name);
    while (len > 0 && sh.name[len - 1] == ' ') sh.name[--len] = '\0';
    if (sh.enabled) {
      if (len == 0) copyField(sh.name, sizeof(sh.name), "Regal");
      anyEnabled = true;
    }
  }
  if (!anyEnabled) {
    settings.shelves[0].enabled = true;
    if (settings.shelves[0].name[0] == '\0') copyField(settings.shelves[0].name, sizeof(settings.shelves[0].name), "Billy-01");
  }

  // Keep LED pins valid and unique among enabled shelves.
  bool usedPins[49] = {false};
  for (int i = 0; i < BUDDYSEARCH_MAX_SHELVES; i++) {
    ShelfConfig &sh = settings.shelves[i];
    if (!buddyPinAllowedForLed(sh.led_pin)) sh.led_pin = defaults[i];
    if (!sh.enabled) continue;
    if (sh.led_pin >= 0 && sh.led_pin <= 48 && usedPins[sh.led_pin]) {
      int fallback = -1;
      for (int c : s_allowedPins) {
        if (!usedPins[c]) {
          fallback = c;
          break;
        }
      }
      if (fallback >= 0) sh.led_pin = fallback;
    }
    if (sh.led_pin >= 0 && sh.led_pin <= 48) usedPins[sh.led_pin] = true;
  }

  settings.brightness = (uint8_t) clampInt(settings.brightness, 0, 100);
  if (strlen(settings.highlight_color) != 7 || settings.highlight_color[0] != '#') {
    copyField(settings.highlight_color, sizeof(settings.highlight_color), "#00E676");
  }
  for (int i = 1; i < 7; i++) {
    char c = settings.highlight_color[i];
    if (c >= 'a' && c <= 'f') settings.highlight_color[i] = (char)(c - 'a' + 'A');
  }
  while (strlen(settings.bambuddy_url) > 1 && settings.bambuddy_url[strlen(settings.bambuddy_url) - 1] == '/') {
    settings.bambuddy_url[strlen(settings.bambuddy_url) - 1] = '\0';
  }
}

}  // namespace

void settingsStorageInit() {
  if (s_fsReady) return;
  s_fsReady = LittleFS.begin(true);
  if (!s_fsReady) {
    Serial.println("[W] LittleFS mount failed - settings will not persist");
  }
}

void settingsSave() {
  Serial.printf("[DBG] settingsSave() enter: enabled=%d%d%d%d B2=%dx%dx%d\n",
                settings.shelves[0].enabled, settings.shelves[1].enabled,
                settings.shelves[2].enabled, settings.shelves[3].enabled,
                settings.shelves[1].rows, settings.shelves[1].cols,
                settings.shelves[1].pixels_per_spool);
  sanitizeSettings();
  DynamicJsonDocument doc(4096);
  doc["wifi_ssid"] = settings.wifi_ssid;
  doc["wifi_password"] = settings.wifi_password;
  doc["hostname"] = settings.hostname;
  doc["ap_always_on"] = settings.ap_always_on;
  doc["ap_ssid"] = settings.ap_ssid;
  doc["ap_password"] = settings.ap_password;
  doc["bambuddy_url"] = settings.bambuddy_url;
  doc["bambuddy_api_key"] = settings.bambuddy_api_key;
  doc["brightness"] = settings.brightness;
  doc["highlight_color"] = settings.highlight_color;
  doc["pulse"] = settings.pulse;
  doc["spool_color"] = settings.spool_color;

  JsonArray shelves = doc.createNestedArray("shelves");
  for (int i = 0; i < BUDDYSEARCH_MAX_SHELVES; i++) {
    JsonObject s = shelves.createNestedObject();
    s["name"] = settings.shelves[i].name;
    s["pin"] = settings.shelves[i].led_pin;
    s["enabled"] = settings.shelves[i].enabled;
    s["rows"] = settings.shelves[i].rows;
    s["cols"] = settings.shelves[i].cols;
    s["pixels_per_spool"] = settings.shelves[i].pixels_per_spool;
  }

  if (!s_fsReady) return;
  File f = LittleFS.open("/settings.json", "w");
  if (!f) {
    Serial.println("[W] Failed to open /settings.json for writing");
    return;
  }
  serializeJson(doc, f);
  f.close();
}

void settingsLoad() {
  Serial.printf("[DBG] settingsLoad() enter, fsReady=%d\n", (int) s_fsReady);
  if (!s_fsReady) return;
  if (!LittleFS.exists("/settings.json")) {
    Serial.println("[DBG] settings.json missing -> save defaults");
    settingsSave();
    return;
  }
  File f = LittleFS.open("/settings.json", "r");
  if (!f) return;
  DynamicJsonDocument doc(4096);
  DeserializationError err = deserializeJson(doc, f);
  f.close();
  if (err) {
    Serial.printf("[W] Settings parse failed: %s\n", err.c_str());
    settingsSave();
    return;
  }

  Serial.printf("[DBG] defaults before load: enabled=%d%d%d%d\n", settings.shelves[0].enabled,
                settings.shelves[1].enabled, settings.shelves[2].enabled,
                settings.shelves[3].enabled);

  // DEBUG: dump loaded shelves before sanitizing/parsing into settings
  Serial.print("[DBG] shelves json: ");
  serializeJson(doc["shelves"], Serial);
  Serial.println();
  copyField(settings.wifi_ssid, sizeof(settings.wifi_ssid), doc["wifi_ssid"] | "");
  copyField(settings.wifi_password, sizeof(settings.wifi_password), doc["wifi_password"] | "");
  copyField(settings.hostname, sizeof(settings.hostname), doc["hostname"] | "bambutagger-buddysearch");
  settings.ap_always_on = doc["ap_always_on"] | false;
  copyField(settings.ap_ssid, sizeof(settings.ap_ssid), doc["ap_ssid"] | "BambuTagger-BuddySearch");
  copyField(settings.ap_password, sizeof(settings.ap_password), doc["ap_password"] | "987654321");
  copyField(settings.bambuddy_url, sizeof(settings.bambuddy_url), doc["bambuddy_url"] | "");
  copyField(settings.bambuddy_api_key, sizeof(settings.bambuddy_api_key), doc["bambuddy_api_key"] | "");
  // Legacy global geometry (or previously saved global keys) seeds shelves that
  // do not yet carry their own rows/cols/pixels_per_spool.
  const int legacyRows = doc["rows"] | BUDDYSEARCH_DEFAULT_ROWS;
  const int legacyCols = doc["cols"] | BUDDYSEARCH_DEFAULT_COLS;
  const int legacyPps = doc["pixels_per_spool"] | BUDDYSEARCH_DEFAULT_PIXELS;
  settings.brightness = (uint8_t) (int) (doc["brightness"] | 75);
  copyField(settings.highlight_color, sizeof(settings.highlight_color), doc["highlight_color"] | "#00E676");
  settings.pulse = doc["pulse"] | true;
  settings.spool_color = doc["spool_color"] | false;

  if (doc.containsKey("shelves") && doc["shelves"].is<JsonArray>()) {
    JsonArray arr = doc["shelves"];
    for (int i = 0; i < BUDDYSEARCH_MAX_SHELVES; i++) {
      ShelfConfig def;
      if (i == 0) copyField(def.name, sizeof(def.name), "Billy-01");
      else {
        char nm[16];
        snprintf(nm, sizeof(nm), "Billy-%02d", i + 1);
        copyField(def.name, sizeof(def.name), nm);
      }
      def.led_pin = settings.shelves[i].led_pin;
      def.enabled = i == 0;
      def.rows = legacyRows;
      def.cols = legacyCols;
      def.pixels_per_spool = legacyPps;
      if (i < (int) arr.size()) {
        JsonObject o = arr[i];
        if (o.containsKey("name")) copyField(def.name, sizeof(def.name), o["name"] | def.name);
        if (o.containsKey("pin")) def.led_pin = o["pin"] | def.led_pin;
        if (o.containsKey("enabled")) def.enabled = o["enabled"].as<bool>();
        if (o.containsKey("rows")) def.rows = o["rows"] | legacyRows;
        if (o.containsKey("cols")) def.cols = o["cols"] | legacyCols;
        if (o.containsKey("pixels_per_spool")) {
          def.pixels_per_spool = o["pixels_per_spool"] | legacyPps;
        }
      }
      settings.shelves[i] = def;
    }
  } else if (doc.containsKey("shelf_name") || doc.containsKey("led_pin")) {
    // Migration from the single-shelf settings format.
    copyField(settings.shelves[0].name, sizeof(settings.shelves[0].name), doc["shelf_name"] | "Billy-01");
    settings.shelves[0].led_pin = doc["led_pin"] | BUDDYSEARCH_DEFAULT_LED_PIN;
    settings.shelves[0].enabled = true;
    settings.shelves[0].rows = legacyRows;
    settings.shelves[0].cols = legacyCols;
    settings.shelves[0].pixels_per_spool = legacyPps;
    for (int i = 1; i < BUDDYSEARCH_MAX_SHELVES; i++) settings.shelves[i].enabled = false;
  }
  sanitizeSettings();
  Serial.printf("[DBG] loaded shelves: %d%d%d%d, B2=%dx%dx%d, spoolColor=%d\n",
                settings.shelves[0].enabled, settings.shelves[1].enabled,
                settings.shelves[2].enabled, settings.shelves[3].enabled,
                settings.shelves[1].rows, settings.shelves[1].cols,
                settings.shelves[1].pixels_per_spool, settings.spool_color);
}

void settingsReset() {
  if (s_fsReady && LittleFS.exists("/settings.json")) LittleFS.remove("/settings.json");
  settings = BuddySettings();
  settingsSave();
}

int buddyLedsPerShelf(const ShelfConfig &sh) {
  return sh.rows * sh.cols * sh.pixels_per_spool;
}

int buddyEnabledShelves() {
  int n = 0;
  for (int i = 0; i < BUDDYSEARCH_MAX_SHELVES; i++) {
    if (settings.shelves[i].enabled) n++;
  }
  return n;
}

int buddyFindShelfByName(const char *name) {
  if (!name || !name[0]) return -1;
  for (int i = 0; i < BUDDYSEARCH_MAX_SHELVES; i++) {
    if (!settings.shelves[i].enabled) continue;
    if (namesEqual(settings.shelves[i].name, name)) return i;
  }
  return -1;
}

bool buddyPinAllowedForLed(int pin) {
  // Display, touch, UART/USB and OPI-PSRAM pins are deliberately excluded.
  for (int c : s_allowedPins) {
    if (pin == c) return true;
  }
  return false;
}

int buddyDefaultShelfPin(int index) {
  switch (index & 3) {
    case 0: return BUDDYSEARCH_SHELF_PIN_DFLT_0;
    case 1: return BUDDYSEARCH_SHELF_PIN_DFLT_1;
    case 2: return BUDDYSEARCH_SHELF_PIN_DFLT_2;
    default: return BUDDYSEARCH_SHELF_PIN_DFLT_3;
  }
}

uint32_t buddyParseHexColor(const char *hex, uint32_t fallback) {
  if (!hex) return fallback;
  if (hex[0] == '#') hex++;
  if (strlen(hex) < 6) return fallback;
  uint32_t value = 0;
  for (int i = 0; i < 6; i++) {
    char c = hex[i];
    uint8_t nibble;
    if (c >= '0' && c <= '9') nibble = (uint8_t) (c - '0');
    else if (c >= 'a' && c <= 'f') nibble = (uint8_t) (c - 'a' + 10);
    else if (c >= 'A' && c <= 'F') nibble = (uint8_t) (c - 'A' + 10);
    else return fallback;
    value = (value << 4) | nibble;
  }
  return value;
}
