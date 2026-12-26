#pragma once

#include <Arduino.h>
#include <stdint.h>
#include <string.h>

#define BUDDYSEARCH_DEFAULT_ROWS 4
#define BUDDYSEARCH_DEFAULT_COLS 5
#define BUDDYSEARCH_DEFAULT_PIXELS 2
#define BUDDYSEARCH_MAX_SHELVES 4
#define BUDDYSEARCH_MAX_LEDS 300
#define BUDDYSEARCH_LOCATION_FORMAT_LEN 64
#define BUDDYSEARCH_DEFAULT_LOCATION_FORMAT "{shelf} Row {row} Col {col}"

#ifdef BUDDYSEARCH_HEADLESS
// ESP32-S3 N16R8 headless module: four LED strips on the free header GPIOs
// 10, 11, 12, 13 (GPIO48 is the onboard status WS2812B, not a shelf strip).
#define BUDDYSEARCH_DEFAULT_LED_PIN 10
#define BUDDYSEARCH_SHELF_PIN_DFLT_0 10
#define BUDDYSEARCH_SHELF_PIN_DFLT_1 11
#define BUDDYSEARCH_SHELF_PIN_DFLT_2 12
#define BUDDYSEARCH_SHELF_PIN_DFLT_3 13
#else
#define BUDDYSEARCH_DEFAULT_LED_PIN 17
// Sunton ESP32-8048S043: display/touch/PSRAM/USB occupy almost every GPIO.
// These pins stay usable for WS2812B strips (GPIO 10-13 share the microSD slot,
// which BuddySearch does not use; GPIO 17/18 are on headers P3/P4).
#define BUDDYSEARCH_SHELF_PIN_DFLT_0 17
#define BUDDYSEARCH_SHELF_PIN_DFLT_1 18
#define BUDDYSEARCH_SHELF_PIN_DFLT_2 11
#define BUDDYSEARCH_SHELF_PIN_DFLT_3 12
#endif

struct ShelfConfig {
  char name[32];
  int led_pin;
  bool enabled;
  int rows;
  int cols;
  int pixels_per_spool;

  ShelfConfig(const char *n = "", int p = BUDDYSEARCH_DEFAULT_LED_PIN, bool e = false,
              int r = BUDDYSEARCH_DEFAULT_ROWS, int c = BUDDYSEARCH_DEFAULT_COLS,
              int pps = BUDDYSEARCH_DEFAULT_PIXELS)
      : led_pin(p), enabled(e), rows(r), cols(c), pixels_per_spool(pps) {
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
const int *buddyAllowedLedPins(size_t &count);
bool buddyLocationFormatValid(const char *fmt);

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
  // Template for Bambuddy storage_location strings. Placeholders:
  // {shelf}, {row}, {col}; literals/spacing/order are freely configurable.
  char location_format[BUDDYSEARCH_LOCATION_FORMAT_LEN] = BUDDYSEARCH_DEFAULT_LOCATION_FORMAT;

  // Up to 4 shelves, one WS2812B GPIO and one raster geometry per shelf.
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
  bool spool_color = false;            // use each spool's own filament colour
};

extern BuddySettings settings;

void settingsStorageInit();
void settingsLoad();
void settingsSave();
void settingsReset();

int buddyLedsPerShelf(const ShelfConfig &sh);
int buddyEnabledShelves();
// Returns the enabled shelf index matching name (case-insensitive), or -1.
int buddyFindShelfByName(const char *name);
uint32_t buddyParseHexColor(const char *hex, uint32_t fallback = 0x00E676);
