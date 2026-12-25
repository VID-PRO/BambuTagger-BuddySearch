#include "BuddyLeds.h"

#include <Adafruit_NeoPixel.h>
#include <math.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "Inventory.h"
#include "Settings.h"
#include "logbuf.h"

namespace {

Adafruit_NeoPixel *s_strip = nullptr;
int s_stripPin = -1;
int s_stripCount = 0;

void ensureStrip() {
  int pin = settings.led_pin;
  int count = buddyLedCount();
  if (count < 1) count = 1;
  if (count > BUDDYSEARCH_MAX_LEDS) count = BUDDYSEARCH_MAX_LEDS;
  if (s_strip && pin == s_stripPin && count == s_stripCount) return;
  if (s_strip) {
    s_strip->clear();
    s_strip->show();
    delete s_strip;
    s_strip = nullptr;
  }
  s_strip = new Adafruit_NeoPixel((uint16_t) count, pin, NEO_GRB + NEO_KHZ800);
  if (s_strip) {
    s_strip->begin();
    s_strip->setBrightness((uint8_t) lroundf(settings.brightness * 2.55f));
    s_strip->clear();
    s_strip->show();
    s_stripPin = pin;
    s_stripCount = count;
    LOG_I("LED-Streifen: %d LEDs an GPIO %d (%d Reihen x %d Spalten x %d Pixel)", count, pin,
          settings.rows, settings.cols, settings.pixels_per_spool);
  }
}

}  // namespace

void buddyLedsBegin() {
  ensureStrip();
}

void buddyLedsTask(void *param) {
  (void) param;
  for (;;) {
    ensureStrip();
    if (s_strip) {
      s_strip->setBrightness((uint8_t) lroundf(settings.brightness * 2.55f));
      InventorySnapshot snap = inventorySnapshot();
      uint32_t highlight = buddyParseHexColor(settings.highlight_color, 0x00E676);
      uint8_t r = (highlight >> 16) & 0xFF;
      uint8_t g = (highlight >> 8) & 0xFF;
      uint8_t b = highlight & 0xFF;

      float pulse = 1.0f;
      if (settings.pulse) {
        float phase = (float) (millis() % 1600) / 1600.0f;
        pulse = 0.28f + 0.72f * (0.5f - 0.5f * cosf(phase * 2.0f * (float) M_PI));
      }

      s_strip->clear();
      if (snap.search_active && !snap.matched_ids.empty()) {
        for (int id : snap.matched_ids) {
          for (const auto &sp : snap.spools) {
            if (sp.id != id || !sp.placed) continue;
            int first = cellFirstLed(sp.row, sp.col, settings.rows, settings.cols,
                                     settings.pixels_per_spool);
            if (first < 0) continue;
            for (int k = 0; k < settings.pixels_per_spool; k++) {
              int idx = first + k;
              if (idx < 0 || idx >= s_stripCount) continue;
              s_strip->setPixelColor(idx, (uint8_t) lroundf(r * pulse), (uint8_t) lroundf(g * pulse),
                                     (uint8_t) lroundf(b * pulse));
            }
            break;
          }
        }
      }
      s_strip->show();
    }
    vTaskDelay(pdMS_TO_TICKS(25));
  }
}
