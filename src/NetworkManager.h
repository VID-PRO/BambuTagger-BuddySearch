#pragma once

#include <Arduino.h>

// WiFi station + hotspot fallback + mDNS lifecycle for BuddySearch.
void networkBegin();
void networkLoop();
bool networkStaConnected();
void networkRestartSta();
void networkApplyHostname();
String networkScanJson();
