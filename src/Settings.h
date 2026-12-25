#pragma once

#include <Arduino.h>
#include <stdint.h>
#include <string.h>

#define BUDDYSEARCH_DEFAULT_LED_PIN 17
#define BUDDYSEARCH_DEFAULT_ROWS 4
#define BUDDYSEARCH_DEFAULT_COLS 5
#define BUDDYSEARCH_DEFAULT_PIXELS 2
#define BUDDYSEARCH_MAX_SHELVES 4
#define BUDDYSEARCH_MAX_LEDS 300

// Sunton ESP32-8048S043: display/touch/PSRAM/USB occupy almost every GPIO.
// These pins stay usable for WS2812B strips (GPIO 10-13 share the microSD slot,
// which BuddySearch does not use; GPIO 17/18 are on headers P3/P4).
#define BUDDYSEARCH_SHELF_PIN_DFLT_0 17
#define BUDDYSEARCH_SHELF_PIN_DFLT_1 18
#define BUDDYSEARCH_SHELF_PIN_DFLT_2 11
#define BUDDYSEARCH_SHELF_PIN_DFLT_3 12
#define BUDDYSEARCH_STATUS_LED_PIN_DFLT 13
#define BUDDYSEARCH_STATUS_LED_DFLT false

struct ShelfConfig {
  char name[32];
  int led_pin;
  bool enabled;

  ShelfConfig(const char *n = "", int p = BUDDYSEARCH_DEFAULT_LED_PIN, bool e = false)
      : led_pin(p), enabled(e) {
    if (n) {
      strncpy(name, n, sizeof(name) - 1);
      name[sizeof(name) - 1] = '\0';
    } else {
      name[0] = '\0';
    }
  }
};

// Helpers implemented in Settings.cpp.
bool buddyPinAllowedForLed(int pin);
int buddyDefaultShelfPin(int index);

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
  int rows = BUDDYSEARCH_DEFAULT_ROWS;
  int cols = BUDDYSEARCH_DEFAULT_COLS;
  int pixels_per_spool = BUDDYSEARCH_DEFAULT_PIXELS;

  // Up to 4 shelves, one WS2812B GPIO per shelf.
  ShelfConfig shelves[BUDDYSEARCH_MAX_SHELVES] = {
      {"Billy-01", BUDDYSEARCH_SHELF_PIN_DFLT_0, true},
      {"Billy-02", BUDDYSEARCH_SHELF_PIN_DFLT_1, false},
      {"Billy-03", BUDDYSEARCH_SHELF_PIN_DFLT_2, false},
      {"Billy-04", BUDDYSEARCH_SHELF_PIN_DFLT_3, false},
  };

  // LED strip appearance (shared by all shelves)
  uint8_t brightness = 75;             // 0..100 %
  char highlight_color[8] = "#00E676";
  bool pulse = true;

  // Optional external WS2812B status LED (no onboard RGB LED on the Sunton board).
  bool status_led_enabled = BUDDYSEARCH_STATUS_LED_DFLT;
  int status_led_pin = BUDDYSEARCH_STATUS_LED_PIN_DFLT;
};

extern BuddySettings settings;

void settingsStorageInit();
void settingsLoad();
void settingsSave();
void settingsReset();

int buddyLedsPerShelf();
int buddyEnabledShelves();
// Returns the enabled shelf index matching name (case-insensitive), or -1.
int buddyFindShelfByName(const char *name);
uint32_t buddyParseHexColor(const char *hex, uint32_t fallback = 0x00E676);
