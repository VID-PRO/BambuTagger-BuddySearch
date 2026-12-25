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

namespace {

struct ShelfStrip {
  Adafruit_NeoPixel *strip = nullptr;
  int pin = -1;
  int count = 0;
};

ShelfStrip s_shelfStrips[BUDDYSEARCH_MAX_SHELVES];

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
  ensureShelfStrips();
}

void buddyLedsTask(void *param) {
  (void) param;
  for (;;) {
    ensureShelfStrips();

    InventorySnapshot snap = inventorySnapshot();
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
