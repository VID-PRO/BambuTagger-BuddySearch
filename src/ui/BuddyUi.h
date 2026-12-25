#pragma once

// Local touch UI for the Sunton ESP32-8048S043 (LVGL 9, 800x480).
// Styled after BambuTagger-SpoolBuddy (header/status strip/bottom nav).
void uiBegin();
void uiLoop();

// OTA progress overlay shown on the display while firmware is transferred.
void uiOtaBegin(const char *msg);
void uiOtaProgress(int percent, const char *msg);
void uiOtaEnd();

// Synchronously polls state, rebuilds the active page and flushes LVGL. Used
// by the web handler while the backlight is blanked so settings changes are
// fully rendered before the screen becomes visible again.
void uiApplySettingsNow();
