#include "BuddyLeds.h"

#include <Adafruit_NeoPixel.h>
#include <WiFi.h>
#include <math.h>
#include <strings.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "Inventory.h"
#include "Settings.h"
#include "logbuf.h"
#include "web_server.h"

namespace {

struct ShelfStrip {
  Adafruit_NeoPixel *strip = nullptr;
  int pin = -1;
  int count = 0;
};

ShelfStrip s_shelfStrips[BUDDYSEARCH_MAX_SHELVES];

// Optional onboard WS2812B status indicator (used by the ESP32-S3-N16R8
// headless build; GPIO48 is the onboard RGB LED on an ESP32-S3-DevKitC-1).
#if defined(BUDDYSEARCH_STATUS_LED_PIN) && (BUDDYSEARCH_STATUS_LED_PIN >= 0)
#ifndef BUDDYSEARCH_STATUS_LED_BRIGHTNESS
#define BUDDYSEARCH_STATUS_LED_BRIGHTNESS 20
#endif

Adafruit_NeoPixel s_statusLed(1, BUDDYSEARCH_STATUS_LED_PIN, NEO_GRB + NEO_KHZ800);
bool s_statusLedBegun = false;
uint32_t s_statusLedLastPacked = 0xFFFFFFFFUL;
uint32_t s_statusLedLastMs = 0;

void statusLedShow(uint8_t r, uint8_t g, uint8_t b) {
  uint32_t packed = ((uint32_t) r << 16) | ((uint32_t) g << 8) | b;
  if (packed == s_statusLedLastPacked) return;
  s_statusLedLastPacked = packed;
  const uint8_t pct = BUDDYSEARCH_STATUS_LED_BRIGHTNESS;
  uint8_t sr = (uint8_t) ((uint16_t) r * pct / 100);
  uint8_t sg = (uint8_t) ((uint16_t) g * pct / 100);
  uint8_t sb = (uint8_t) ((uint16_t) b * pct / 100);
  s_statusLed.setPixelColor(0, s_statusLed.Color(sr, sg, sb));
  s_statusLed.show();
}

// Status colors mirror the Gateway conventions:
//   white fast blink  OTA update running
//   blue breathing    hotspot / setup mode (no home WiFi configured)
//   amber slow blink  home WiFi configured, connecting
//   cyan solid        WiFi up, Bambuddy not configured (or inventory pending)
//   blue fast blink   inventory loading from Bambuddy
//   violet slow blink Bambuddy unreachable / inventory error
//   green solid       everything ready
void statusLedLoop(const InventorySnapshot &snap) {
  if (!s_statusLedBegun) return;
  uint32_t now = millis();
  if ((uint32_t) (now - s_statusLedLastMs) < 20) return;
  s_statusLedLastMs = now;

  bool sta = WiFi.status() == WL_CONNECTED;
  bool configured = settings.wifi_ssid[0] != '\0';
  if (webOtaActive()) {
    bool on = ((now / 150UL) % 2UL) == 0;
    statusLedShow(on ? 255 : 0, on ? 255 : 0, on ? 255 : 0);
  } else if (!configured) {
    uint32_t cycle = now % 3000UL;
    uint32_t tri = cycle < 1500UL ? cycle : 3000UL - cycle;
    uint8_t lvl = (uint8_t) (60UL + (195UL * tri) / 1500UL);
    statusLedShow(0, (uint8_t) ((uint32_t) lvl * 110 / 255), lvl);
  } else if (!sta) {
    bool on = ((now / 500UL) % 2UL) == 0;
    statusLedShow(on ? 255 : 0, on ? 150 : 0, 0);
  } else if (!inventoryConfigured()) {
    statusLedShow(0, 210, 210);
  } else if (snap.loading) {
    bool on = ((now / 120UL) % 2UL) == 0;
    statusLedShow(0, on ? 110 : 0, on ? 255 : 0);
  } else if (!snap.error.empty()) {
    bool on = ((now / 500UL) % 2UL) == 0;
    statusLedShow(on ? 170 : 0, on ? 60 : 0, on ? 255 : 0);
  } else if (!snap.loaded) {
    statusLedShow(0, 210, 210);
  } else {
    statusLedShow(0, 230, 70);
  }
}
#else
inline void statusLedLoop(const InventorySnapshot &) {}
#endif

void ensureShelfStrips() {
  for (int i = 0; i < BUDDYSEARCH_MAX_SHELVES; i++) {
    const ShelfConfig &sh = settings.shelves[i];
    int count = buddyLedsPerShelf(sh);
    if (count < 1) count = 1;
    if (count > BUDDYSEARCH_MAX_LEDS) count = BUDDYSEARCH_MAX_LEDS;
    ShelfStrip &slot = s_shelfStrips[i];
    const bool want = sh.enabled && sh.led_pin >= 0;

    if (slot.strip && (!want || slot.pin != sh.led_pin || slot.count != count)) {
      slot.strip->clear();
      slot.strip->show();
      delete slot.strip;
      slot.strip = nullptr;
      slot.pin = -1;
      slot.count = 0;
    }
    if (want && !slot.strip) {
      slot.strip = new Adafruit_NeoPixel((uint16_t) count, sh.led_pin, NEO_GRB + NEO_KHZ800);
      if (slot.strip) {
        slot.strip->begin();
        slot.strip->setBrightness((uint8_t) lroundf(settings.brightness * 2.55f));
        slot.strip->clear();
        slot.strip->show();
        slot.pin = sh.led_pin;
        slot.count = count;
        LOG_I("LED-Streifen Regal %s: %dx%dx%d = %d LEDs an GPIO %d", sh.name, sh.rows,
              sh.cols, sh.pixels_per_spool, count, sh.led_pin);
      }
    }
  }
}

void setPulseColor(Adafruit_NeoPixel *strip, int index, uint32_t rgb, float pulse) {
  if (!strip || index < 0 || index >= strip->numPixels()) return;
  uint8_t r = (rgb >> 16) & 0xFF;
  uint8_t g = (rgb >> 8) & 0xFF;
  uint8_t b = rgb & 0xFF;
  strip->setPixelColor(index, (uint8_t) lroundf(r * pulse), (uint8_t) lroundf(g * pulse),
                       (uint8_t) lroundf(b * pulse));
}

}  // namespace

void buddyLedsBegin() {
#if defined(BUDDYSEARCH_STATUS_LED_PIN) && (BUDDYSEARCH_STATUS_LED_PIN >= 0)
  s_statusLed.begin();
  s_statusLed.clear();
  s_statusLed.show();
  s_statusLedLastPacked = 0x000000UL;
  s_statusLedBegun = true;
  statusLedShow(255, 120, 0);  // orange during boot/startup
#endif
  ensureShelfStrips();
}

void buddyLedsTask(void *param) {
  (void) param;
  for (;;) {
    ensureShelfStrips();

    InventorySnapshot snap = inventorySnapshot();
    statusLedLoop(snap);
    const uint32_t highlight = buddyParseHexColor(settings.highlight_color, 0x00E676);

    float pulse = 1.0f;
    if (settings.pulse) {
      float phase = (float) (millis() % 1600) / 1600.0f;
      pulse = 0.28f + 0.72f * (0.5f - 0.5f * cosf(phase * 2.0f * (float) M_PI));
    }

    for (int i = 0; i < BUDDYSEARCH_MAX_SHELVES; i++) {
      ShelfStrip &slot = s_shelfStrips[i];
      if (!slot.strip) continue;
      const ShelfConfig &sh = settings.shelves[i];
      slot.strip->setBrightness((uint8_t) lroundf(settings.brightness * 2.55f));
      slot.strip->clear();

      if (snap.search_active && !snap.matched_ids.empty()) {
        for (int id : snap.matched_ids) {
          for (const auto &sp : snap.spools) {
            if (sp.id != id || !sp.placed) continue;
            if (strcasecmp(sp.shelf.c_str(), sh.name) != 0) continue;
            int first = cellFirstLed(sp.row, sp.col, sh.rows, sh.cols, sh.pixels_per_spool);
            if (first < 0) continue;
            uint32_t color = highlight;
            if (settings.spool_color && sp.color_hex.size() >= 6) {
              color = buddyParseHexColor(sp.color_hex.c_str(), highlight);
            }
            for (int k = 0; k < sh.pixels_per_spool; k++) {
              setPulseColor(slot.strip, first + k, color, pulse);
            }
            break;
          }
        }
      }
      slot.strip->show();
    }

    vTaskDelay(pdMS_TO_TICKS(25));
  }
}
