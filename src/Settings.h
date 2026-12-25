#pragma once

#include <Arduino.h>
#include <stdint.h>

#define BUDDYSEARCH_DEFAULT_LED_PIN 16
#define BUDDYSEARCH_DEFAULT_ROWS 4
#define BUDDYSEARCH_DEFAULT_COLS 5
#define BUDDYSEARCH_DEFAULT_PIXELS 2
#define BUDDYSEARCH_MAX_LEDS 300

struct BuddySettings {
  // Network
  char wifi_ssid[33] = "";
  char wifi_password[65] = "";
  char hostname[32] = "bambutagger-buddysearch";
  bool ap_always_on = false;
  char ap_ssid[33] = "BambuTagger-BuddySearch";
  char ap_password[65] = "987654321";

  // Bambuddy backend + cabinet layout
  char bambuddy_url[160] = "";
  char bambuddy_api_key[160] = "";
  char shelf_name[32] = "Billy-01";
  int rows = BUDDYSEARCH_DEFAULT_ROWS;
  int cols = BUDDYSEARCH_DEFAULT_COLS;
  int pixels_per_spool = BUDDYSEARCH_DEFAULT_PIXELS;

  // LED strip
  int led_pin = BUDDYSEARCH_DEFAULT_LED_PIN;
  uint8_t brightness = 75;             // 0..100 %
  char highlight_color[8] = "#00E676";
  bool pulse = true;
};

extern BuddySettings settings;

void settingsStorageInit();
void settingsLoad();
void settingsSave();
void settingsReset();

int buddyLedCount();
uint32_t buddyParseHexColor(const char *hex, uint32_t fallback = 0x00E676);
