#include <Arduino.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <WiFi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#ifndef BUDDYSEARCH_HEADLESS
#include <hal/gdma_ll.h>
#include <soc/gdma_channel.h>
#endif

#include "BuddyLeds.h"
#include "Inventory.h"
#include "NetworkManager.h"
#include "Settings.h"
#include "config.h"
#ifndef BUDDYSEARCH_HEADLESS
#include "display/display_driver.h"
#include "display/touch_calibration.h"
#endif
#include "logbuf.h"
#include "ui/BuddyUi.h"
#include "version.h"
#include "web_assets.h"
#include "web_server.h"

#ifdef BUDDYSEARCH_HEADLESS
#define BUDDYSEARCH_DEVICE_LABEL "ESP32-S3 N16R8 Headless"
#else
#define BUDDYSEARCH_DEVICE_LABEL "Sunton ESP32-8048S043"
#endif

#ifndef BUDDYSEARCH_HEADLESS
// Global LCD instance (extern in display_driver.h).
LGFX lcd;
bool g_displayReady = false;
int g_backlightBlankCount = 0;
#endif

namespace {

TaskHandle_t s_ledTask = nullptr;
TaskHandle_t s_inventoryTask = nullptr;

#ifndef BUDDYSEARCH_HEADLESS
// Boost the RGB panel GDMA channel so the continuous display scanout keeps
// priority over WiFi traffic (same fix as BambuTagger-Console). The helpers
// are static inline functions from hal/gdma_ll.h (already included above).
void boostRgbDmaPriority() {
  for (int ch = 0; ch < SOC_GDMA_PAIRS_PER_GROUP; ch++) {
    if (GDMA.channel[ch].out.peri_sel.sel == SOC_GDMA_TRIG_PERIPH_LCD0) {
      gdma_ll_tx_set_priority(&GDMA, ch, 0xF);
      gdma_ll_tx_set_weight(&GDMA, ch, 0xF);
      LOG_I("LCD RGB DMA Kanal %d priorisiert", ch);
      return;
    }
  }
  LOG_W("LCD RGB DMA Kanal nicht gefunden");
}
#endif

// The Sunton board previously ran BambuTagger-Console, which stored its WiFi
// credentials in NVS namespace "bambu_mon". On the first BuddySearch boot we
// inherit them once so the device stays reachable without re-entering WiFi.
void migrateConsoleWifi() {
  if (strlen(settings.wifi_ssid) > 0) return;
  Preferences prefs;
  if (!prefs.begin("bambu_mon", true)) return;
  String ssid = prefs.getString("wifi_ssid", "");
  String pass = prefs.getString("wifi_pass", "");
  prefs.end();
  if (ssid.length() == 0 || ssid.length() > 32) return;
  strlcpy(settings.wifi_ssid, ssid.c_str(), sizeof(settings.wifi_ssid));
  strlcpy(settings.wifi_password, pass.c_str(), sizeof(settings.wifi_password));
  settingsSave();
  LOG_I("WLAN von BambuTagger-Console uebernommen: %s", settings.wifi_ssid);
}

void inventoryTask(void *param) {
  (void) param;
  bool initialDone = false;
  for (;;) {
    bool requested = inventoryConsumeRefreshRequest();
    if (!networkStaConnected()) {
      vTaskDelay(pdMS_TO_TICKS(250));
      continue;
    }
    if (!inventoryConfigured()) {
      if (!initialDone || requested) {
        inventoryFetch();  // sets the "not configured" status locally
        initialDone = true;
      }
      vTaskDelay(pdMS_TO_TICKS(250));
      continue;
    }
    // Update inventory once after boot/WiFi connect; afterwards only on
    // explicit request (web/display refresh button, config changes).
    if (!initialDone || requested) {
      initialDone = true;
      inventoryFetch();
    }
    vTaskDelay(pdMS_TO_TICKS(250));
  }
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(200);
  logInit();
  LOG_I("%s %s (web %s) - %s", BUDDYSEARCH_NAME, BUDDYSEARCH_VERSION, WEB_BUILD_ID,
        BUDDYSEARCH_DEVICE_LABEL);
  Serial.printf("\n=== %s %s (%s) ===\n", BUDDYSEARCH_NAME, BUDDYSEARCH_VERSION,
                BUDDYSEARCH_DEVICE_LABEL);

  settingsStorageInit();
  settingsLoad();
  migrateConsoleWifi();

#ifndef BUDDYSEARCH_HEADLESS
  // Display driver + LVGL + GT911 touch (shares Console's touch calibration).
  display_init();
  g_displayReady = true;
  boostRgbDmaPriority();
  touch_cal_load();
  if (!touch_cal_has()) {
    LOG_W("Keine Touch-Kalibrierung gefunden - Kalibrier-Assistent startet");
    touch_cal_run(lcd);
    lcd.fillScreen(TFT_BLACK);
  }
  uiBegin();
#else
  LOG_I("Headless-Modus: kein Display/Touch, Bedienung ueber Web-UI");
#endif

  LOG_I("Konfiguration: %d Regal(e) aktiv", buddyEnabledShelves());
  for (int i = 0; i < BUDDYSEARCH_MAX_SHELVES; i++) {
    const ShelfConfig &sh = settings.shelves[i];
    if (sh.enabled) {
      LOG_I("Regal %s: %dx%dx%d = %d LEDs an GPIO %d", sh.name, sh.rows, sh.cols,
            sh.pixels_per_spool, buddyLedsPerShelf(sh), sh.led_pin);
    }
  }

  inventoryBegin();
  buddyLedsBegin();
  xTaskCreatePinnedToCore(buddyLedsTask, "buddy_leds", 8192, nullptr, 2, &s_ledTask, 0);
  xTaskCreatePinnedToCore(inventoryTask, "inventory", 12288, nullptr, 1, &s_inventoryTask, 0);

  networkBegin();
  setupWebServer();
}

void loop() {
  webLoop();
  networkLoop();
#ifndef BUDDYSEARCH_HEADLESS
  uiLoop();
#endif
  delay(2);
}
