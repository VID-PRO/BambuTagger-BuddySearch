#include "Settings.h"

#include <ArduinoJson.h>
#include <LittleFS.h>
#include <string.h>

BuddySettings settings;

namespace {

bool s_fsReady = false;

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

void sanitizeSettings() {
  if (strlen(settings.hostname) < 3) copyField(settings.hostname, sizeof(settings.hostname), "bambutagger-buddysearch");
  for (char *p = settings.hostname; *p; p++) {
    if (*p >= 'A' && *p <= 'Z') *p = (char)(*p - 'A' + 'a');
  }
  if (strlen(settings.ap_ssid) < 8) copyField(settings.ap_ssid, sizeof(settings.ap_ssid), "BambuTagger-BuddySearch");
  if (strlen(settings.ap_password) < 8) copyField(settings.ap_password, sizeof(settings.ap_password), "987654321");
  if (strlen(settings.shelf_name) == 0) copyField(settings.shelf_name, sizeof(settings.shelf_name), "Billy-01");
  settings.rows = clampInt(settings.rows, 1, 12);
  settings.cols = clampInt(settings.cols, 1, 12);
  settings.pixels_per_spool = clampInt(settings.pixels_per_spool, 1, 8);
  if (settings.rows * settings.cols * settings.pixels_per_spool > BUDDYSEARCH_MAX_LEDS) {
    // Keep the default layout if a saved geometry exceeds the strip budget.
    settings.rows = BUDDYSEARCH_DEFAULT_ROWS;
    settings.cols = BUDDYSEARCH_DEFAULT_COLS;
    settings.pixels_per_spool = BUDDYSEARCH_DEFAULT_PIXELS;
  }
  settings.led_pin = clampInt(settings.led_pin, 0, 48);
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
  sanitizeSettings();
  DynamicJsonDocument doc(3072);
  doc["wifi_ssid"] = settings.wifi_ssid;
  doc["wifi_password"] = settings.wifi_password;
  doc["hostname"] = settings.hostname;
  doc["ap_always_on"] = settings.ap_always_on;
  doc["ap_ssid"] = settings.ap_ssid;
  doc["ap_password"] = settings.ap_password;
  doc["bambuddy_url"] = settings.bambuddy_url;
  doc["bambuddy_api_key"] = settings.bambuddy_api_key;
  doc["shelf_name"] = settings.shelf_name;
  doc["rows"] = settings.rows;
  doc["cols"] = settings.cols;
  doc["pixels_per_spool"] = settings.pixels_per_spool;
  doc["led_pin"] = settings.led_pin;
  doc["brightness"] = settings.brightness;
  doc["highlight_color"] = settings.highlight_color;
  doc["pulse"] = settings.pulse;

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
  if (!s_fsReady) return;
  if (!LittleFS.exists("/settings.json")) {
    settingsSave();
    return;
  }
  File f = LittleFS.open("/settings.json", "r");
  if (!f) return;
  DynamicJsonDocument doc(3072);
  DeserializationError err = deserializeJson(doc, f);
  f.close();
  if (err) {
    Serial.printf("[W] Settings parse failed: %s\n", err.c_str());
    settingsSave();
    return;
  }

  copyField(settings.wifi_ssid, sizeof(settings.wifi_ssid), doc["wifi_ssid"] | "");
  copyField(settings.wifi_password, sizeof(settings.wifi_password), doc["wifi_password"] | "");
  copyField(settings.hostname, sizeof(settings.hostname), doc["hostname"] | "bambutagger-buddysearch");
  settings.ap_always_on = doc["ap_always_on"] | false;
  copyField(settings.ap_ssid, sizeof(settings.ap_ssid), doc["ap_ssid"] | "BambuTagger-BuddySearch");
  copyField(settings.ap_password, sizeof(settings.ap_password), doc["ap_password"] | "987654321");
  copyField(settings.bambuddy_url, sizeof(settings.bambuddy_url), doc["bambuddy_url"] | "");
  copyField(settings.bambuddy_api_key, sizeof(settings.bambuddy_api_key), doc["bambuddy_api_key"] | "");
  copyField(settings.shelf_name, sizeof(settings.shelf_name), doc["shelf_name"] | "Billy-01");
  settings.rows = doc["rows"] | BUDDYSEARCH_DEFAULT_ROWS;
  settings.cols = doc["cols"] | BUDDYSEARCH_DEFAULT_COLS;
  settings.pixels_per_spool = doc["pixels_per_spool"] | BUDDYSEARCH_DEFAULT_PIXELS;
  settings.led_pin = doc["led_pin"] | BUDDYSEARCH_DEFAULT_LED_PIN;
  settings.brightness = (uint8_t) (int) (doc["brightness"] | 75);
  copyField(settings.highlight_color, sizeof(settings.highlight_color), doc["highlight_color"] | "#00E676");
  settings.pulse = doc["pulse"] | true;
  sanitizeSettings();
}

void settingsReset() {
  if (s_fsReady && LittleFS.exists("/settings.json")) LittleFS.remove("/settings.json");
  settings = BuddySettings();
  settingsSave();
}

int buddyLedCount() {
  return settings.rows * settings.cols * settings.pixels_per_spool;
}

uint32_t buddyParseHexColor(const char *hex, uint32_t fallback) {
  if (!hex) return fallback;
  if (hex[0] == '#') hex++;
  if (strlen(hex) < 6) return fallback;
  uint32_t value = 0;
  for (int i = 0; i < 6; i++) {
    char c = hex[i];
    uint8_t nibble;
    if (c >= '0' && c <= '9') nibble = (uint8_t)(c - '0');
    else if (c >= 'a' && c <= 'f') nibble = (uint8_t)(c - 'a' + 10);
    else if (c >= 'A' && c <= 'F') nibble = (uint8_t)(c - 'A' + 10);
    else return fallback;
    value = (value << 4) | nibble;
  }
  return value;
}
