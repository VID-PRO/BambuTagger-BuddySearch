#pragma once

// Local touch UI for the Sunton ESP32-8048S043 (LVGL 9, 800x480).
// Styled after BambuTagger-SpoolBuddy (header/status strip/bottom nav).
// On the headless N16R8 build no LVGL/UI source is linked; the same API is
// provided as inline no-ops so shared code compiles unchanged.
#ifdef BUDDYSEARCH_HEADLESS
inline void uiBegin() {}
inline void uiLoop() {}
inline void uiOtaBegin(const char *msg) { (void) msg; }
inline void uiOtaProgress(int percent, const char *msg) {
  (void) percent;
  (void) msg;
}
inline void uiOtaEnd() {}
inline void uiApplySettingsNow() {}
#else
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
#endif
