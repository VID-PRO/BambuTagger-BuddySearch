#include "NetworkManager.h"

#include <ArduinoJson.h>
#include <ESPmDNS.h>
#include <WiFi.h>
#include <esp_netif.h>
#include <string.h>

#include "Settings.h"
#include "logbuf.h"

namespace {

constexpr uint32_t WIFI_RETRY_MS = 15000;
bool s_apActive = false;
bool s_mdnsStarted = false;
bool s_apStoppedForSta = false;
uint32_t s_lastStaAttempt = 0;

void startHotspot() {
  if (strlen(settings.ap_password) >= 8) WiFi.softAP(settings.ap_ssid, settings.ap_password);
  else WiFi.softAP(settings.ap_ssid);
  s_apActive = true;
  LOG_I("Hotspot aktiv: %s @ %s", settings.ap_ssid, WiFi.softAPIP().toString().c_str());
}

void stopHotspot() {
  WiFi.softAPdisconnect(true);
  s_apActive = false;
}

void startMdns() {
  if (s_mdnsStarted) return;
  if (MDNS.begin(settings.hostname)) {
    MDNS.addService("http", "tcp", 80);
    s_mdnsStarted = true;
    LOG_I("mDNS gestartet: http://%s.local", settings.hostname);
  } else {
    LOG_W("mDNS konnte nicht gestartet werden");
  }
}

}  // namespace

void networkApplyHostname() {
  if (strlen(settings.hostname) == 0) return;
  WiFi.setHostname(settings.hostname);
  esp_netif_t *sta = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
  if (sta) esp_netif_set_hostname(sta, settings.hostname);
}

void networkBegin() {
  WiFi.persistent(false);
  WiFi.setAutoReconnect(false);
  WiFi.setSleep(false);
  networkApplyHostname();

  // Always bring up the configuration hotspot first. Once the station link is
  // up it is turned off again unless the user wants it permanently active.
  WiFi.mode(WIFI_AP_STA);
  startHotspot();

  if (strlen(settings.wifi_ssid) > 0) {
    WiFi.begin(settings.wifi_ssid, settings.wifi_password);
    s_lastStaAttempt = millis();
    s_apStoppedForSta = false;
    LOG_I("WLAN: verbinde mit %s", settings.wifi_ssid);
  } else {
    LOG_I("Kein Heim-WLAN konfiguriert - Hotspot-Modus aktiv");
  }
}

void networkRestartSta() {
  if (strlen(settings.wifi_ssid) == 0) return;
  if (!s_apActive) {
    WiFi.mode(WIFI_AP_STA);
    startHotspot();
  }
  WiFi.disconnect(false, false);
  WiFi.begin(settings.wifi_ssid, settings.wifi_password);
  s_lastStaAttempt = millis();
  s_apStoppedForSta = false;
  LOG_I("WLAN: neuer Verbindungsversuch zu %s", settings.wifi_ssid);
}

void networkLoop() {
  const bool sta = WiFi.status() == WL_CONNECTED;
  if (sta) {
    if (!settings.ap_always_on && s_apActive && !s_apStoppedForSta) {
      // Drop the setup AP once the station link is established, then start
      // mDNS on the final station interface.
      stopHotspot();
      WiFi.mode(WIFI_STA);
      s_apStoppedForSta = true;
      LOG_I("Hotspot aus - verbunden mit %s (%s)", settings.wifi_ssid, WiFi.localIP().toString().c_str());
    }
    if (!s_mdnsStarted) startMdns();
    return;
  }

  if (s_mdnsStarted) {
    MDNS.end();
    s_mdnsStarted = false;
  }
  if (s_apStoppedForSta) {
    // Station link lost: restore the setup hotspot as fallback.
    WiFi.mode(WIFI_AP_STA);
    startHotspot();
    s_apStoppedForSta = false;
  }
  if (strlen(settings.wifi_ssid) > 0 && s_lastStaAttempt != 0 &&
      (uint32_t)(millis() - s_lastStaAttempt) >= WIFI_RETRY_MS) {
    WiFi.disconnect(false, false);
    WiFi.begin(settings.wifi_ssid, settings.wifi_password);
    s_lastStaAttempt = millis();
    LOG_W("WLAN: Wiederverbindung zu %s", settings.wifi_ssid);
  }
}

bool networkStaConnected() { return WiFi.status() == WL_CONNECTED; }

String networkScanJson() {
  int n = WiFi.scanNetworks(false, true);
  DynamicJsonDocument doc(4096);
  JsonArray arr = doc.createNestedArray("networks");
  for (int i = 0; i < n; i++) {
    JsonObject o = arr.createNestedObject();
    o["ssid"] = WiFi.SSID(i);
    o["rssi"] = WiFi.RSSI(i);
    o["auth"] = (int) WiFi.encryptionType(i);
    o["channel"] = WiFi.channel(i);
  }
  WiFi.scanDelete();
  String out;
  serializeJson(doc, out);
  return out;
}
