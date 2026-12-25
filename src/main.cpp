#include <Arduino.h>
#include <LittleFS.h>
#include <WiFi.h>

#include "BuddyLeds.h"
#include "Inventory.h"
#include "NetworkManager.h"
#include "Settings.h"
#include "logbuf.h"
#include "version.h"
#include "web_assets.h"
#include "web_server.h"

namespace {

constexpr uint32_t INVENTORY_REFRESH_MS = 30000;
TaskHandle_t s_ledTask = nullptr;

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(200);
  logInit();
  LOG_I("%s %s (web %s)", BUDDYSEARCH_NAME, BUDDYSEARCH_VERSION, WEB_BUILD_ID);
  Serial.printf("\n=== %s %s ===\n", BUDDYSEARCH_NAME, BUDDYSEARCH_VERSION);

  settingsStorageInit();
  settingsLoad();
  LOG_I("Konfiguration: Regal %s, %dx%d, %d Pixel/Spule, GPIO %d", settings.shelf_name, settings.rows,
        settings.cols, settings.pixels_per_spool, settings.led_pin);

  inventoryBegin();
  buddyLedsBegin();
  xTaskCreatePinnedToCore(buddyLedsTask, "buddy_leds", 8192, nullptr, 1, &s_ledTask, 1);

  networkBegin();
  setupWebServer();
}

void loop() {
  webLoop();
  networkLoop();

  static uint32_t lastFetch = 0;
  if (networkStaConnected() && inventoryConfigured() &&
      (lastFetch == 0 || (uint32_t)(millis() - lastFetch) >= INVENTORY_REFRESH_MS)) {
    lastFetch = millis();
    inventoryFetch();
  }
  yield();
}
