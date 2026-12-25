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
Adafruit_NeoPixel *s_statusStrip = nullptr;
int s_statusPin = -1;
volatile bool s_otaActive = false;

void ensureShelfStrips() {
  int perShelf = buddyLedsPerShelf();
  if (perShelf < 1) perShelf = 1;
  if (perShelf > BUDDYSEARCH_MAX_LEDS) perShelf = BUDDYSEARCH_MAX_LEDS;

  for (int i = 0; i < BUDDYSEARCH_MAX_SHELVES; i++) {
    const ShelfConfig &sh = settings.shelves[i];
    ShelfStrip &slot = s_shelfStrips[i];
    const bool want = sh.enabled && sh.led_pin >= 0;
    if (slot.strip && (!want || slot.pin != sh.led_pin || slot.count != perShelf)) {
      slot.strip->clear();
      slot.strip->show();
      delete slot.strip;
      slot.strip = nullptr;
      slot.pin = -1;
      slot.count = 0;
    }
    if (want && !slot.strip) {
      slot.strip = new Adafruit_NeoPixel((uint16_t) perShelf, sh.led_pin, NEO_GRB + NEO_KHZ800);
      if (slot.strip) {
        slot.strip->begin();
        slot.strip->setBrightness((uint8_t) lroundf(settings.brightness * 2.55f));
        slot.strip->clear();
        slot.strip->show();
        slot.pin = sh.led_pin;
        slot.count = perShelf;
        LOG_I("LED-Streifen Regal %s: %d LEDs an GPIO %d", sh.name, perShelf, sh.led_pin);
      }
    }
  }
}

void ensureStatusStrip() {
  const bool want = settings.status_led_enabled;
  const int pin = settings.status_led_pin;
  if (s_statusStrip && (!want || pin != s_statusPin)) {
    s_statusStrip->clear();
    s_statusStrip->show();
    delete s_statusStrip;
    s_statusStrip = nullptr;
    s_statusPin = -1;
  }
  if (want && !s_statusStrip) {
    s_statusStrip = new Adafruit_NeoPixel(1, pin, NEO_GRB + NEO_KHZ800);
    if (s_statusStrip) {
      s_statusStrip->begin();
      s_statusStrip->setBrightness(48);  // ~19 % - visible but not glaring
      s_statusStrip->clear();
      s_statusStrip->show();
      s_statusPin = pin;
      LOG_I("Externe Status-LED an GPIO %d", pin);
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

void updateStatusStrip(const InventorySnapshot &snap) {
  if (!s_statusStrip) return;
  const bool sta = WiFi.status() == WL_CONNECTED;
  uint32_t rgb = 0x00C64D;
  float level = 1.0f;

  if (s_otaActive) {
    // OTA upload running: fast white blink.
    rgb = 0xFFFFFF;
    level = ((millis() / 140) % 2) ? 1.0f : 0.08f;
  } else if (!sta) {
    // Setup hotspot: slow amber breathing.
    rgb = 0xFFA000;
    float phase = (float) (millis() % 2400) / 2400.0f;
    level = 0.15f + 0.75f * (0.5f - 0.5f * cosf(phase * 2.0f * (float) M_PI));
  } else if (snap.loading) {
    // Fetching inventory: fast blue breathing.
    rgb = 0x2196F3;
    float phase = (float) (millis() % 700) / 700.0f;
    level = 0.25f + 0.75f * (0.5f - 0.5f * cosf(phase * 2.0f * (float) M_PI));
  } else if (!snap.configured || !snap.error.empty()) {
    // Not configured or Bambuddy unreachable: amber/red double-blink.
    rgb = !snap.configured ? 0xFFB300 : 0xFF3322;
    level = ((millis() / 280) % 2) ? 1.0f : 0.12f;
  } else if (snap.search_active) {
    if (snap.matched_ids.empty()) {
      // Search active, nothing found: red pulse.
      rgb = 0xFF3322;
      float phase = (float) (millis() % 900) / 900.0f;
      level = 0.3f + 0.7f * (0.5f - 0.5f * cosf(phase * 2.0f * (float) M_PI));
    } else {
      // Search found spools: highlight colour fast pulse.
      rgb = buddyParseHexColor(settings.highlight_color, 0x00E676);
      float phase = (float) (millis() % 650) / 650.0f;
      level = 0.35f + 0.65f * (0.5f - 0.5f * cosf(phase * 2.0f * (float) M_PI));
    }
  } else {
    // Connected, inventory loaded, idle: gentle green breathing.
    rgb = 0x00C64D;
    float phase = (float) (millis() % 3200) / 3200.0f;
    level = 0.08f + 0.32f * (0.5f - 0.5f * cosf(phase * 2.0f * (float) M_PI));
  }

  setPulseColor(s_statusStrip, 0, rgb, level);
  s_statusStrip->show();
}

}  // namespace

void buddyLedsSetOtaActive(bool active) { s_otaActive = active; }

void buddyLedsBegin() {
  ensureShelfStrips();
  ensureStatusStrip();
}

void buddyLedsTask(void *param) {
  (void) param;
  for (;;) {
    ensureShelfStrips();
    ensureStatusStrip();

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
      slot.strip->setBrightness((uint8_t) lroundf(settings.brightness * 2.55f));
      slot.strip->clear();

      if (snap.search_active && !snap.matched_ids.empty()) {
        const ShelfConfig &sh = settings.shelves[i];
        for (int id : snap.matched_ids) {
          for (const auto &sp : snap.spools) {
            if (sp.id != id || !sp.placed) continue;
            if (strcasecmp(sp.shelf.c_str(), sh.name) != 0) continue;
            int first = cellFirstLed(sp.row, sp.col, settings.rows, settings.cols,
                                     settings.pixels_per_spool);
            if (first < 0) continue;
            for (int k = 0; k < settings.pixels_per_spool; k++) {
              setPulseColor(slot.strip, first + k, highlight, pulse);
            }
            break;
          }
        }
      }
      slot.strip->show();
    }

    updateStatusStrip(snap);
    vTaskDelay(pdMS_TO_TICKS(25));
  }
}
