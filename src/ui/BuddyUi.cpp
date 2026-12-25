#include "BuddyUi.h"

#include <Arduino.h>
#include <WiFi.h>
#include <lvgl.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include <algorithm>
#include <string>
#include <vector>

#include "../BuddyLeds.h"
#include "../Inventory.h"
#include "../Settings.h"
#include "../display/display_driver.h"
#include "../logbuf.h"
#include "icon_search_help.h"
#include "logo_small.h"
#include "version.h"

namespace {

// ---- SpoolBuddy theme ------------------------------------------------------
constexpr uint32_t C_BG       = 0x1A1A1A;  // page background
constexpr uint32_t C_BAR      = 0x2D2D2D;  // header / cards / nav
constexpr uint32_t C_CARD     = 0x2D2D2D;
constexpr uint32_t C_CARD_IN  = 0x1A1A1A;
constexpr uint32_t C_BORDER   = 0x3D3D3D;
constexpr uint32_t C_TEXT     = 0xF5F5F5;
constexpr uint32_t C_MUTED    = 0xA0A0A0;
constexpr uint32_t C_DIM      = 0x808080;
constexpr uint32_t C_ACCENT   = 0x00C64D;
constexpr uint32_t C_ACCENT_D = 0x00AE42;
constexpr uint32_t C_ACCENT_BG = 0x143B21;
constexpr uint32_t C_ACCENT_BG2 = 0x1A4D2E;
constexpr uint32_t C_AMBER    = 0xE0A030;
constexpr uint32_t C_RED      = 0xFF8888;
constexpr uint32_t C_KEY      = 0x3A3A3A;
constexpr uint32_t C_KEY_DEL  = 0x4A2A2A;
constexpr uint32_t C_KEY_BRD  = 0x555555;

constexpr int SCR_W   = 800;
constexpr int SCR_H   = 480;
constexpr int HDR_H   = 40;
constexpr int GAP     = 6;
constexpr int CONT_Y  = HDR_H + GAP;           // 46
constexpr int CONT_H  = 348;                   // 480 - 40 - 26 - 48 - 3*6
constexpr int STAT_Y  = CONT_Y + CONT_H + GAP; // 400
constexpr int STAT_H  = 26;
constexpr int NAV_Y   = STAT_Y + STAT_H + GAP; // 432
constexpr int NAV_H   = 48;

constexpr int KEY_ROW_H = 26;
constexpr int KEY_GAP   = 3;
constexpr int KB_H      = 5 * KEY_ROW_H + 4 * KEY_GAP;  // 142
constexpr int SHEET_H   = 8 + 30 + 6 + 38 + 6 + KB_H + 8;  // 238

inline lv_color_t col(uint32_t rgb) { return lv_color_hex(rgb); }

// ---- Widget state ----------------------------------------------------------
lv_obj_t *s_pages[4] = {nullptr, nullptr, nullptr, nullptr};
lv_obj_t *s_navBtns[4] = {nullptr, nullptr, nullptr, nullptr};
lv_obj_t *s_navIcons[4] = {nullptr, nullptr, nullptr, nullptr};
bool s_navIconIsImage[4] = {false, false, false, false};
lv_obj_t *s_navLabels[4] = {nullptr, nullptr, nullptr, nullptr};
lv_obj_t *s_hdrTitle = nullptr;
lv_obj_t *s_hdrIcons[2] = {nullptr, nullptr};  // WLAN, Bambuddy
lv_obj_t *s_statusDot = nullptr;
lv_obj_t *s_statusLbl = nullptr;

lv_obj_t *s_modal = nullptr;
lv_obj_t *s_modalTitle = nullptr;
lv_obj_t *s_searchTa = nullptr;
lv_obj_t *s_modalHint = nullptr;
lv_obj_t *s_kbShiftBtn = nullptr;

lv_obj_t *s_wifiModal = nullptr;
lv_obj_t *s_wifiList = nullptr;

// Shared text-input modal modes: 0=search, 1=WiFi SSID, 2=WiFi password, 3=hostname
int s_inputMode = 0;
char s_wifiSsidDraft[33] = "";
char s_wifiPassDraft[65] = "";
char s_wifiHostDraft[32] = "";
char s_wifiMsg[128] = "";
uint32_t s_wifiMsgColor = C_MUTED;
bool s_wifiScanning = false;
uint32_t s_wifiScanStartMs = 0;
uint32_t s_uiRebootAt = 0;
char s_wifiScanNames[20][33];

lv_obj_t *s_otaOverlay = nullptr;
lv_obj_t *s_otaBar = nullptr;
lv_obj_t *s_otaMsg = nullptr;

char s_kbLetters[26][2];
lv_obj_t *s_kbLetterLbls[26];
bool s_kbShift = true;

int s_activeTab = 0;
uint32_t s_dataVersion = 1;
uint32_t s_pageVersion[4] = {0, 0, 0, 0};
bool s_pageDirty[4] = {true, true, true, true};
uint32_t s_lastSig = 0;
bool s_settingsDirty = false;
uint32_t s_lastSettingsHash = 0;
uint32_t s_lastTickMs = 0;
uint32_t s_lastPollMs = 0;
uint32_t s_lastStatusTickMs = 0;
bool s_modalOpen = false;
char s_selectedShelf[32] = "";
bool s_shelfManual = false;
uint32_t s_lastSearchGen = 0;
uint32_t s_lastInvGen = 0;

// ---- Forward declarations --------------------------------------------------
void rebuildPage(int tab);
void showTab(int tab);
void modalOpen();
void modalClose();
void refreshModalHint(const InventorySnapshot &snap);
void pollState();
void searchTaChanged();
void openInputModal(int mode);
bool openWifiScanModal(int n);
void setWifiMsg(const char *msg, uint32_t color);

// ---- Small helpers ---------------------------------------------------------
uint32_t parseHex6(const std::string &hex, uint32_t fallback = 0x808080) {
  if (hex.size() < 6) return fallback;
  uint32_t v = 0;
  for (int i = 0; i < 6; i++) {
    char ch = hex[i];
    int d;
    if (ch >= '0' && ch <= '9') d = ch - '0';
    else if (ch >= 'a' && ch <= 'f') d = ch - 'a' + 10;
    else if (ch >= 'A' && ch <= 'F') d = ch - 'A' + 10;
    else return fallback;
    v = (v << 4) | (uint32_t) d;
  }
  return v;
}

bool isMatched(const InventorySnapshot &snap, int id) {
  for (int mid : snap.matched_ids) {
    if (mid == id) return true;
  }
  return false;
}

bool sameName(const std::string &a, const char *b) {
  return b && strcasecmp(a.c_str(), b) == 0;
}

lv_obj_t *makeBase(lv_obj_t *parent, int x, int y, int w, int h) {
  lv_obj_t *o = lv_obj_create(parent);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, w, h);
  lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(o, 0, 0);
  lv_obj_set_style_radius(o, 0, 0);
  lv_obj_set_style_pad_all(o, 0, 0);
  lv_obj_set_style_shadow_width(o, 0, 0);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
  return o;
}

lv_obj_t *makeBox(lv_obj_t *parent, int x, int y, int w, int h, uint32_t bg, int radius,
                  int borderW, uint32_t border) {
  lv_obj_t *o = makeBase(parent, x, y, w, h);
  lv_obj_set_style_bg_color(o, col(bg), 0);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(o, borderW, 0);
  lv_obj_set_style_border_color(o, col(border), 0);
  lv_obj_set_style_border_opa(o, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(o, radius, 0);
  return o;
}

lv_obj_t *addLabel(lv_obj_t *parent, const char *text, int x, int y, int w,
                   const lv_font_t *font, uint32_t color,
                   lv_text_align_t align = LV_TEXT_ALIGN_LEFT) {
  lv_obj_t *l = lv_label_create(parent);
  lv_label_set_text(l, text && text[0] ? text : "");
  lv_obj_set_pos(l, x, y);
  if (w > 0) {
    lv_obj_set_width(l, w);
    lv_obj_set_style_text_align(l, align, 0);
  } else {
    lv_obj_set_width(l, LV_SIZE_CONTENT);
  }
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, col(color), 0);
  return l;
}

void setDots(lv_obj_t *label) { lv_label_set_long_mode(label, LV_LABEL_LONG_DOT); }
void setWrap(lv_obj_t *label) { lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP); }

lv_obj_t *makeDot(lv_obj_t *parent, int x, int y, int size, uint32_t rgb) {
  return makeBox(parent, x, y, size, size, rgb, size / 2, 0, rgb);
}

lv_obj_t *makeButton(lv_obj_t *parent, const char *text, int x, int y, int w, int h,
                     bool accent, lv_event_cb_t cb, void *user, int fontPx = 16) {
  lv_obj_t *btn = makeBox(parent, x, y, w, h, accent ? C_ACCENT_D : C_KEY, 6, 1,
                          accent ? C_ACCENT_D : C_KEY_BRD);
  lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_bg_color(btn, col(accent ? C_ACCENT : 0x4A4A4A), LV_STATE_PRESSED);
  lv_obj_t *lbl = lv_label_create(btn);
  lv_label_set_text(lbl, text);
  const lv_font_t *font = &lv_font_montserrat_16;
  if (fontPx <= 12) font = &lv_font_montserrat_12;
  else if (fontPx >= 20) font = &lv_font_montserrat_20;
  lv_obj_set_style_text_font(lbl, font, 0);
  lv_obj_set_style_text_color(lbl, col(C_TEXT), 0);
  lv_obj_center(lbl);
  if (cb) lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, user);
  return btn;
}

std::string spoolTitle(const SpoolItem &sp) {
  std::string t = sp.material;
  if (!sp.subtype.empty()) {
    if (!t.empty()) t += " ";
    t += sp.subtype;
  }
  if (t.empty()) t = "Spule #" + std::to_string(sp.id);
  return t;
}

std::string spoolSub(const SpoolItem &sp) {
  std::string s = sp.brand;
  if (!sp.color_name.empty()) {
    if (!s.empty()) s += " - ";
    s += sp.color_name;
  }
  if (s.empty()) s = "-";
  return s;
}

// ---- State helpers ---------------------------------------------------------
const ShelfConfig *findEnabledShelf(const char *name) {
  if (!name || !name[0]) return nullptr;
  for (int i = 0; i < BUDDYSEARCH_MAX_SHELVES; i++) {
    if (settings.shelves[i].enabled && strcasecmp(settings.shelves[i].name, name) == 0) {
      return &settings.shelves[i];
    }
  }
  return nullptr;
}

void resolveSelectedShelf() {
  if (findEnabledShelf(s_selectedShelf)) return;
  s_selectedShelf[0] = '\0';
  for (int i = 0; i < BUDDYSEARCH_MAX_SHELVES; i++) {
    if (settings.shelves[i].enabled) {
      strlcpy(s_selectedShelf, settings.shelves[i].name, sizeof(s_selectedShelf));
      return;
    }
  }
}

uint32_t hashSettings() {
  uint32_t h = 2166136261u;
  auto mix = [&](uint32_t v) {
    h ^= v;
    h *= 16777619u;
  };
  mix((uint32_t) settings.brightness);
  for (const char *p = settings.highlight_color; *p; p++) mix((uint8_t) *p);
  mix(settings.pulse ? 1 : 0);
  mix(settings.spool_color ? 1 : 0);
  for (int i = 0; i < BUDDYSEARCH_MAX_SHELVES; i++) {
    const ShelfConfig &sh = settings.shelves[i];
    mix(sh.enabled ? 1 : 0);
    mix((uint32_t) sh.led_pin);
    mix((uint32_t) sh.rows);
    mix((uint32_t) sh.cols);
    mix((uint32_t) sh.pixels_per_spool);
    for (const char *p = sh.name; *p; p++) mix((uint8_t) *p);
    mix(0x1F);
  }
  return h;
}

std::string formatUptime() {
  uint32_t sec = millis() / 1000UL;
  uint32_t h = sec / 3600UL;
  uint32_t m = (sec / 60UL) % 60UL;
  uint32_t s = sec % 60UL;
  char buf[32];
  snprintf(buf, sizeof(buf), "%luh %02lum %02lus", (unsigned long) h, (unsigned long) m,
           (unsigned long) s);
  return buf;
}

std::string formatAge(const InventorySnapshot &snap) {
  if (!snap.loaded || snap.updated_ms == 0) return "-";
  uint32_t ago = (millis() - snap.updated_ms) / 1000UL;
  char buf[32];
  if (ago < 90) snprintf(buf, sizeof(buf), "vor %lus", (unsigned long) ago);
  else snprintf(buf, sizeof(buf), "vor %lumin", (unsigned long) (ago / 60UL));
  return buf;
}

// ---- Event callbacks -------------------------------------------------------
void navClickCb(lv_event_t *e) {
  int tab = (int) (intptr_t) lv_event_get_user_data(e) - 1;
  showTab(tab);
}

void shelfTabCb(lv_event_t *e) {
  int idx = (int) (intptr_t) lv_event_get_user_data(e) - 1;
  if (idx < 0 || idx >= BUDDYSEARCH_MAX_SHELVES) return;
  if (!settings.shelves[idx].enabled) return;
  strlcpy(s_selectedShelf, settings.shelves[idx].name, sizeof(s_selectedShelf));
  s_shelfManual = true;
  s_pageDirty[0] = true;
}

void refreshClickCb(lv_event_t *e) {
  (void) e;
  inventoryRequestRefresh();
}

void clearClickCb(lv_event_t *e) {
  (void) e;
  inventorySetSearch("");
}

void openSearchCb(lv_event_t *e) {
  (void) e;
  modalOpen();
}

// ---- LED settings tab callbacks -------------------------------------------
static const char *const kLedPresets[8] = {
    "#00E676", "#00C64D", "#00D9FF", "#2979FF", "#B388FF", "#FFB300", "#FF4081", "#FFFFFF",
};

void ledBrightnessCb(lv_event_t *e) {
  lv_obj_t *slider = lv_event_get_target_obj(e);
  lv_obj_t *lbl = (lv_obj_t *) lv_event_get_user_data(e);
  int val = (int) lv_slider_get_value(slider);
  if (lbl) {
    char buf[16];
    snprintf(buf, sizeof(buf), "%d %%", val);
    lv_label_set_text(lbl, buf);
  }
  if (lv_event_get_code(e) == LV_EVENT_RELEASED && val != (int) settings.brightness) {
    settings.brightness = (uint8_t) val;
    settingsSave();
    LOG_I("Helligkeit auf %d %% gesetzt", val);
  }
}

void ledColorPresetCb(lv_event_t *e) {
  const char *hex = (const char *) lv_event_get_user_data(e);
  if (!hex) return;
  if (strcasecmp(settings.highlight_color, hex) != 0) {
    strlcpy(settings.highlight_color, hex, sizeof(settings.highlight_color));
    settingsSave();
    LOG_I("Markierungsfarbe auf %s gesetzt", settings.highlight_color);
  }
}

void ledToggleCb(lv_event_t *e) {
  int which = (int) (intptr_t) lv_event_get_user_data(e);
  if (which == 1) {
    settings.spool_color = !settings.spool_color;
    settingsSave();
    LOG_I("LED in Spulenfarbe: %s", settings.spool_color ? "an" : "aus");
  } else if (which == 2) {
    settings.pulse = !settings.pulse;
    settingsSave();
    LOG_I("Pulsieren: %s", settings.pulse ? "an" : "aus");
  }
}

lv_obj_t *makeToggleRow(lv_obj_t *parent, int y, const char *label, const char *sub, bool on,
                        lv_event_cb_t cb, void *user) {
  lv_obj_t *row = makeBox(parent, 12, y, 368, 46, C_CARD_IN, 8, 1, C_BORDER);
  lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(row, cb, LV_EVENT_CLICKED, user);
  lv_obj_t *l = addLabel(row, label, 12, 5, 290, &lv_font_montserrat_14, C_TEXT);
  lv_obj_remove_flag(l, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_t *s = addLabel(row, sub, 12, 22, 290, &lv_font_montserrat_12, C_MUTED);
  lv_obj_remove_flag(s, LV_OBJ_FLAG_CLICKABLE);
  makeBox(row, 314, 12, 42, 22, on ? C_ACCENT_D : C_BORDER, 11, 0, C_BORDER);
  makeBox(row, 314 + (on ? 20 : 3), 15, 16, 16, C_TEXT, 8, 0, C_TEXT);
  return row;
}

void modalCloseCb(lv_event_t *e) {
  (void) e;
  modalClose();
}

void modalClearCb(lv_event_t *e) {
  (void) e;
  if (s_searchTa) lv_textarea_set_text(s_searchTa, "");
  searchTaChanged();
}

// ---- On-screen keyboard (SpoolBuddy bottom-sheet style) --------------------
void searchTaChanged() {
  if (!s_searchTa) return;
  const char *txt = lv_textarea_get_text(s_searchTa);
  if (!txt) txt = "";
  if (s_inputMode == 0) {
    inventorySetSearch(txt);
    refreshModalHint(inventorySnapshot());
  } else if (s_inputMode == 1) {
    strlcpy(s_wifiSsidDraft, txt, sizeof(s_wifiSsidDraft));
  } else if (s_inputMode == 2) {
    strlcpy(s_wifiPassDraft, txt, sizeof(s_wifiPassDraft));
  } else if (s_inputMode == 3) {
    strlcpy(s_wifiHostDraft, txt, sizeof(s_wifiHostDraft));
  }
  lv_textarea_set_cursor_pos(s_searchTa, LV_TEXTAREA_CURSOR_LAST);
}

// ---- WiFi configuration callbacks -----------------------------------------
void fieldClickCb(lv_event_t *e) {
  int mode = (int) (intptr_t) lv_event_get_user_data(e);
  openInputModal(mode);
}

void setWifiMsg(const char *msg, uint32_t color) {
  strlcpy(s_wifiMsg, msg ? msg : "", sizeof(s_wifiMsg));
  s_wifiMsgColor = color;
  s_pageDirty[3] = true;
}

void trimCopyUi(char *dst, size_t dstLen, const char *src) {
  if (!dst || dstLen == 0) return;
  if (!src) src = "";
  while (*src == ' ' || *src == '\t') src++;
  size_t n = strlen(src);
  while (n > 0 && (src[n - 1] == ' ' || src[n - 1] == '\t')) n--;
  if (n >= dstLen) n = dstLen - 1;
  memcpy(dst, src, n);
  dst[n] = '\0';
}

void wifiSaveCb(lv_event_t *e) {
  (void) e;
  char ssid[33];
  char host[32];
  trimCopyUi(ssid, sizeof(ssid), s_wifiSsidDraft);
  trimCopyUi(host, sizeof(host), s_wifiHostDraft);
  for (char *p = host; *p; p++) {
    if (*p >= 'A' && *p <= 'Z') *p = (char) (*p - 'A' + 'a');
  }
  if (!ssid[0]) {
    setWifiMsg("Bitte einen WLAN-Namen eingeben.", C_RED);
    return;
  }
  if (strlen(host) < 3 || strlen(host) > 31 ||
      !((host[0] >= 'a' && host[0] <= 'z') || (host[0] >= 'A' && host[0] <= 'Z'))) {
    setWifiMsg("Hostname: 3-31 Zeichen, Beginn mit Buchstabe.", C_RED);
    return;
  }
  for (char *p = host; *p; p++) {
    char c = *p;
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-')) {
      setWifiMsg("Hostname: nur Buchstaben, Ziffern und Bindestrich.", C_RED);
      return;
    }
  }
  if (s_wifiPassDraft[0] != '\0') {
    size_t plen = strlen(s_wifiPassDraft);
    if (plen < 8) {
      setWifiMsg("WLAN-Passwort: mindestens 8 Zeichen (oder leer lassen).", C_RED);
      return;
    }
    if (plen >= sizeof(settings.wifi_password)) {
      setWifiMsg("WLAN-Passwort ist zu lang.", C_RED);
      return;
    }
    strlcpy(settings.wifi_password, s_wifiPassDraft, sizeof(settings.wifi_password));
  }
  strlcpy(settings.wifi_ssid, ssid, sizeof(settings.wifi_ssid));
  strlcpy(settings.hostname, host, sizeof(settings.hostname));
  settingsSave();
  LOG_I("WLAN ueber Display gespeichert: SSID=%s Host=%s Passwort=%s", settings.wifi_ssid,
        settings.hostname, s_wifiPassDraft[0] ? "neu" : "unveraendert");
  s_wifiPassDraft[0] = '\0';
  setWifiMsg("Gespeichert - Neustart...", C_ACCENT);
  s_uiRebootAt = millis() + 1800;
}

void wifiScanCb(lv_event_t *e) {
  (void) e;
  if (s_wifiScanning) return;
  WiFi.scanDelete();
  int r = WiFi.scanNetworks(true, true);
  if (r == WIFI_SCAN_FAILED) {
    setWifiMsg("WLAN-Suche konnte nicht gestartet werden.", C_RED);
    return;
  }
  s_wifiScanning = true;
  s_wifiScanStartMs = millis();
  setWifiMsg("Suche WLAN-Netze...", C_AMBER);
}

void wifiModalCloseCb(lv_event_t *e) {
  (void) e;
  if (s_wifiModal) lv_obj_add_flag(s_wifiModal, LV_OBJ_FLAG_HIDDEN);
  s_pageDirty[3] = true;
}

void wifiSelectCb(lv_event_t *e) {
  const char *ssid = (const char *) lv_event_get_user_data(e);
  if (ssid && ssid[0]) {
    strlcpy(s_wifiSsidDraft, ssid, sizeof(s_wifiSsidDraft));
    setWifiMsg("WLAN ausgewaehlt - Passwort eingeben", C_ACCENT);
  }
  if (s_wifiModal) lv_obj_add_flag(s_wifiModal, LV_OBJ_FLAG_HIDDEN);
  s_pageDirty[3] = true;
}

void kbCharCb(lv_event_t *e) {
  const char *s = (const char *) lv_event_get_user_data(e);
  if (s && s_searchTa) lv_textarea_add_text(s_searchTa, s);
  searchTaChanged();
}

void kbLetterCb(lv_event_t *e) {
  int idx = (int) (intptr_t) lv_event_get_user_data(e);
  if (idx >= 0 && idx < 26 && s_searchTa) {
    lv_textarea_add_char(s_searchTa, (uint32_t) (unsigned char) s_kbLetters[idx][0]);
  }
  searchTaChanged();
}

void kbBackCb(lv_event_t *e) {
  (void) e;
  if (s_searchTa) lv_textarea_delete_char(s_searchTa);
  searchTaChanged();
}

void kbClearCb(lv_event_t *e) {
  (void) e;
  if (s_searchTa) lv_textarea_set_text(s_searchTa, "");
  searchTaChanged();
}

void kbDoneCb(lv_event_t *e) {
  (void) e;
  modalClose();
}

void kbShiftCb(lv_event_t *e) {
  (void) e;
  s_kbShift = !s_kbShift;
  for (int i = 0; i < 26; i++) {
    s_kbLetters[i][0] = (char) ((s_kbShift ? 'A' : 'a') + i);
    s_kbLetters[i][1] = 0;
    if (s_kbLetterLbls[i]) lv_label_set_text(s_kbLetterLbls[i], s_kbLetters[i]);
  }
  if (s_kbShiftBtn) {
    lv_obj_set_style_bg_color(s_kbShiftBtn, col(s_kbShift ? C_ACCENT_D : C_KEY), 0);
  }
}

lv_obj_t *kbMakeKey(lv_obj_t *row, const char *text, lv_event_cb_t cb, void *user,
                    uint32_t bg, int grow = 1) {
  lv_obj_t *b = lv_button_create(row);
  lv_obj_set_height(b, KEY_ROW_H);
  lv_obj_set_flex_grow(b, grow);
  lv_obj_set_style_pad_all(b, 0, 0);
  lv_obj_set_style_radius(b, 5, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_shadow_opa(b, LV_OPA_TRANSP, 0);
  lv_obj_set_style_bg_color(b, col(bg), 0);
  lv_obj_set_style_bg_color(b, col(0x4C4C4C), LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(b, 1, 0);
  lv_obj_set_style_border_color(b, col(C_KEY_BRD), 0);
  lv_obj_set_style_border_opa(b, LV_OPA_COVER, 0);
  lv_obj_remove_flag(b, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t *l = lv_label_create(b);
  lv_label_set_text(l, text);
  lv_obj_set_style_text_font(l, &lv_font_montserrat_16, 0);
  lv_obj_set_style_text_color(l, col(C_TEXT), 0);
  lv_obj_center(l);
  lv_obj_remove_flag(l, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, user);
  return b;
}

lv_obj_t *kbMakeRow(lv_obj_t *parent) {
  lv_obj_t *row = lv_obj_create(parent);
  lv_obj_set_size(row, lv_pct(100), KEY_ROW_H);
  lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(row, 0, 0);
  lv_obj_set_style_pad_all(row, 0, 0);
  lv_obj_set_style_pad_column(row, KEY_GAP, 0);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  return row;
}

void buildKeyboard(lv_obj_t *parent) {
  for (int i = 0; i < 26; i++) {
    s_kbLetters[i][0] = (char) ('A' + i);
    s_kbLetters[i][1] = 0;
    s_kbLetterLbls[i] = nullptr;
  }
  s_kbShift = true;

  lv_obj_t *container = lv_obj_create(parent);
  lv_obj_set_pos(container, 8, 88);
  lv_obj_set_size(container, SCR_W - 16, KB_H);
  lv_obj_set_style_bg_opa(container, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(container, 0, 0);
  lv_obj_set_style_pad_all(container, 0, 0);
  lv_obj_set_style_pad_row(container, KEY_GAP, 0);
  lv_obj_remove_flag(container, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(container, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_flex_flow(container, LV_FLEX_FLOW_COLUMN);

  // Row 1: digits 1..0
  {
    lv_obj_t *row = kbMakeRow(container);
    static const char *const DIGITS[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0"};
    for (int i = 0; i < 10; i++) {
      kbMakeKey(row, DIGITS[i], kbCharCb, (void *) DIGITS[i], C_KEY);
    }
  }
  // Row 2: A..J
  {
    lv_obj_t *row = kbMakeRow(container);
    for (int i = 0; i < 10; i++) {
      lv_obj_t *b = kbMakeKey(row, "", kbLetterCb, (void *) (intptr_t) i, C_KEY);
      s_kbLetterLbls[i] = lv_obj_get_child(b, 0);
      lv_label_set_text(s_kbLetterLbls[i], s_kbLetters[i]);
    }
  }
  // Row 3: K..S + DEL
  {
    lv_obj_t *row = kbMakeRow(container);
    for (int i = 10; i < 19; i++) {
      lv_obj_t *b = kbMakeKey(row, "", kbLetterCb, (void *) (intptr_t) i, C_KEY);
      s_kbLetterLbls[i] = lv_obj_get_child(b, 0);
      lv_label_set_text(s_kbLetterLbls[i], s_kbLetters[i]);
    }
    kbMakeKey(row, "DEL", kbBackCb, nullptr, C_KEY_DEL);
  }
  // Row 4: T..Z + . - _
  {
    lv_obj_t *row = kbMakeRow(container);
    for (int i = 19; i < 26; i++) {
      lv_obj_t *b = kbMakeKey(row, "", kbLetterCb, (void *) (intptr_t) i, C_KEY);
      s_kbLetterLbls[i] = lv_obj_get_child(b, 0);
      lv_label_set_text(s_kbLetterLbls[i], s_kbLetters[i]);
    }
    static const char *const DOT = ".";
    static const char *const DASH = "-";
    static const char *const UNDER = "_";
    kbMakeKey(row, ".", kbCharCb, (void *) DOT, C_KEY);
    kbMakeKey(row, "-", kbCharCb, (void *) DASH, C_KEY);
    kbMakeKey(row, "_", kbCharCb, (void *) UNDER, C_KEY);
  }
  // Row 5: Shift, Clear, Space, Done
  {
    lv_obj_t *row = kbMakeRow(container);
    s_kbShiftBtn = kbMakeKey(row, "Shift", kbShiftCb, nullptr, C_ACCENT_D);
    kbMakeKey(row, "Clear", kbClearCb, nullptr, C_KEY);
    kbMakeKey(row, "Space", kbCharCb, (void *) " ", C_KEY, 2);
    kbMakeKey(row, "Done", kbDoneCb, nullptr, C_ACCENT_D);
  }
}

// ---- Header / status strip -------------------------------------------------
// Only touch LVGL widgets when the displayed value really changes. Calling
// lv_label_set_text()/style setters with identical values still invalidates
// widgets, causing constant RGB-panel redraws and visible flicker under load.
void updateChrome(const InventorySnapshot &snap) {
  bool sta = WiFi.status() == WL_CONNECTED;
  bool apMode = (WiFi.getMode() & WIFI_AP) && WiFi.softAPIP() != IPAddress(0, 0, 0, 0);

  static bool valid = false;
  static uint32_t lastWifiCol = 0;
  static uint32_t lastApiCol = 0;
  static uint32_t lastDotCol = 0;
  static uint32_t lastTextCol = 0;
  static char lastMsg[192] = "";

  uint32_t wifiCol = sta ? C_ACCENT : (apMode ? C_AMBER : C_DIM);
  uint32_t apiCol = C_DIM;
  if (sta) {
    if (!snap.configured) apiCol = C_DIM;
    else if (snap.loading) apiCol = C_AMBER;
    else if (!snap.error.empty()) apiCol = C_RED;
    else if (snap.loaded) apiCol = C_ACCENT;
  }
  if (!valid || wifiCol != lastWifiCol) {
    if (s_hdrIcons[0]) lv_obj_set_style_text_color(s_hdrIcons[0], col(wifiCol), 0);
    lastWifiCol = wifiCol;
  }
  if (!valid || apiCol != lastApiCol) {
    if (s_hdrIcons[1]) lv_obj_set_style_text_color(s_hdrIcons[1], col(apiCol), 0);
    lastApiCol = apiCol;
  }

  // Status strip (green LED + status text, mirrors SpoolBuddy)
  uint32_t sc = C_ACCENT;
  char msg[192];
  int placed = 0;
  for (const auto &sp : snap.spools) if (sp.placed) placed++;
  if (!sta) {
    sc = C_AMBER;
    if (apMode) strlcpy(msg, "Hotspot-Modus - WLAN einrichten ueber http://192.168.4.1", sizeof(msg));
    else strlcpy(msg, "Kein WLAN - bitte Netzwerk pruefen", sizeof(msg));
  } else if (!snap.configured) {
    sc = C_AMBER;
    strlcpy(msg, "Bambuddy nicht konfiguriert - bitte in der Weboberflaeche einrichten", sizeof(msg));
  } else if (snap.loading) {
    sc = C_AMBER;
    strlcpy(msg, "Lade Bambuddy-Bestand...", sizeof(msg));
  } else if (!snap.error.empty()) {
    sc = C_RED;
    snprintf(msg, sizeof(msg), "Bambuddy-Fehler: %s", snap.error.c_str());
  } else if (snap.search_active) {
    if (snap.matched_ids.empty()) {
      sc = C_AMBER;
      snprintf(msg, sizeof(msg), "Suche \"%s\": keine Treffer", snap.query.c_str());
    } else {
      sc = C_ACCENT;
      snprintf(msg, sizeof(msg), "Suche \"%s\": %u Treffer, %d im Schrank markiert",
               snap.query.c_str(), (unsigned) snap.matched_ids.size(), placed);
    }
  } else if (snap.loaded) {
    sc = C_ACCENT;
    snprintf(msg, sizeof(msg), "System bereit - %u Spulen, %d im Schrank",
             (unsigned) snap.spools.size(), placed);
  } else {
    sc = C_DIM;
    strlcpy(msg, "Bereit", sizeof(msg));
  }
  if (!valid || sc != lastDotCol) {
    if (s_statusDot) lv_obj_set_style_bg_color(s_statusDot, col(sc), 0);
    lastDotCol = sc;
  }
  if (!valid || sc != lastTextCol || strcmp(lastMsg, msg) != 0) {
    if (s_statusLbl) {
      if (strcmp(lastMsg, msg) != 0) lv_label_set_text(s_statusLbl, msg);
      if (sc != lastTextCol) lv_obj_set_style_text_color(s_statusLbl, col(sc), 0);
    }
    strlcpy(lastMsg, msg, sizeof(lastMsg));
    lastTextCol = sc;
  }
  valid = true;
}

// ---- Search page -----------------------------------------------------------
struct CellSummary {
  const SpoolItem *first = nullptr;
  int count = 0;
  bool matched = false;
  bool hasGlow = false;
  uint32_t glow = 0;
};

void buildSearchPage() {
  lv_obj_t *page = s_pages[0];
  lv_obj_clean(page);
  InventorySnapshot snap = inventorySnapshot();
  resolveSelectedShelf();
  const ShelfConfig *sel = findEnabledShelf(s_selectedShelf);

  // A new search/inventory generation always jumps to the shelf with the most
  // hits (manual tab selection is kept until the next search or refresh).
  if (snap.search_active && !s_shelfManual && sel) {
    const ShelfConfig *best = nullptr;
    int bestHits = 0;
    for (int i = 0; i < BUDDYSEARCH_MAX_SHELVES; i++) {
      const ShelfConfig &sh = settings.shelves[i];
      if (!sh.enabled) continue;
      int hits = 0;
      for (const auto &sp : snap.spools) {
        if (sp.placed && sameName(sp.shelf, sh.name) && isMatched(snap, sp.id)) hits++;
      }
      if (hits > bestHits) {
        bestHits = hits;
        best = &sh;
      }
    }
    if (best && bestHits > 0) {
      strlcpy(s_selectedShelf, best->name, sizeof(s_selectedShelf));
      sel = best;
    }
  }

  uint32_t highlight = buddyParseHexColor(settings.highlight_color, 0x00E676);

  // Search field (like SpoolBuddy Inventory)
  lv_obj_t *searchBox = makeBox(page, 8, 8, 484, 36, C_CARD, 8, 1, C_BORDER);
  lv_obj_add_flag(searchBox, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(searchBox, openSearchCb, LV_EVENT_CLICKED, nullptr);
  lv_obj_t *sIcon = lv_image_create(searchBox);
  lv_image_set_src(sIcon, &buddy_icon_search_help);
  lv_obj_set_pos(sIcon, 8, 3);
  lv_obj_remove_flag(sIcon, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_image_recolor(sIcon, col(C_MUTED), 0);
  lv_obj_set_style_image_recolor_opa(sIcon, LV_OPA_COVER, 0);
  lv_obj_t *searchLbl = addLabel(searchBox,
                                 snap.query.empty() ? "Spulen suchen..." : snap.query.c_str(),
                                 44, 8, 392, &lv_font_montserrat_16,
                                 snap.query.empty() ? C_DIM : C_TEXT);
  setDots(searchLbl);
  if (!snap.query.empty()) {
    lv_obj_t *clear = makeBase(searchBox, 448, 4, 28, 28);
    lv_obj_add_flag(clear, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(clear, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_event_cb(clear, clearClickCb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *cl = lv_label_create(clear);
    lv_label_set_text(cl, "x");
    lv_obj_set_style_text_font(cl, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(cl, col(C_MUTED), 0);
    lv_obj_center(cl);
  }
  // Refresh button
  lv_obj_t *refresh = makeBox(page, 498, 8, 38, 36, C_CARD, 8, 1, C_BORDER);
  lv_obj_add_flag(refresh, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(refresh, refreshClickCb, LV_EVENT_CLICKED, nullptr);
  lv_obj_t *rl = lv_label_create(refresh);
  lv_label_set_text(rl, LV_SYMBOL_REFRESH);
  lv_obj_set_style_text_font(rl, &lv_font_montserrat_16, 0);
  lv_obj_set_style_text_color(rl, col(C_TEXT), 0);
  lv_obj_center(rl);

  // Shelf filter pills (SpoolBuddy style)
  lv_obj_t *pills = makeBase(page, 8, 50, 536, 26);
  lv_obj_set_flex_flow(pills, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(pills, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(pills, 6, 0);
  for (int i = 0; i < BUDDYSEARCH_MAX_SHELVES; i++) {
    const ShelfConfig &sh = settings.shelves[i];
    if (!sh.enabled) continue;
    int hits = 0;
    if (snap.search_active) {
      for (const auto &sp : snap.spools) {
        if (sp.placed && sameName(sp.shelf, sh.name) && isMatched(snap, sp.id)) hits++;
      }
    }
    char label[96];
    if (snap.search_active) snprintf(label, sizeof(label), "%s (%d)", sh.name, hits);
    else strlcpy(label, sh.name, sizeof(label));
    bool active = sel && strcasecmp(sh.name, sel->name) == 0;
    lv_obj_t *pill = makeBox(pills, 0, 0, LV_SIZE_CONTENT, 26,
                            active ? C_ACCENT_BG : C_CARD, 13, 1,
                            active ? C_ACCENT : C_BORDER);
    lv_obj_add_flag(pill, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_pad_left(pill, 14, 0);
    lv_obj_set_style_pad_right(pill, 14, 0);
    lv_obj_set_flex_flow(pill, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(pill, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *pl = lv_label_create(pill);
    lv_label_set_text(pl, label);
    lv_obj_set_style_text_font(pl, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(pl, col(active ? C_ACCENT : C_MUTED), 0);
    lv_obj_add_event_cb(pill, shelfTabCb, LV_EVENT_CLICKED, (void*) (intptr_t) (i + 1));
  }

  // Cabinet grid (per-shelf raster, SpoolBuddy card grid)
  int rows = sel ? sel->rows : 1;
  int cols = sel ? sel->cols : 1;
  if (rows > 12) rows = 12;
  if (cols > 12) cols = 12;
  int pps = sel ? sel->pixels_per_spool : 1;
  if (pps > 8) pps = 8;

  static CellSummary cells[12 * 12];
  memset(cells, 0, sizeof(cells));
  if (sel) {
    for (const auto &sp : snap.spools) {
      if (!sp.placed) continue;
      if (strcasecmp(sp.shelf.c_str(), sel->name) != 0) continue;
      if (sp.row < 1 || sp.row > rows || sp.col < 1 || sp.col > cols) continue;
      CellSummary &cs = cells[(sp.row - 1) * cols + (sp.col - 1)];
      if (!cs.first) cs.first = &sp;
      cs.count++;
      if (isMatched(snap, sp.id)) {
        cs.matched = true;
        if (!cs.hasGlow) {
          cs.hasGlow = true;
          cs.glow = settings.spool_color ? parseHex6(sp.color_hex, highlight) : highlight;
        }
      }
    }
  }

  const int gridX = 8, gridY = 82, gridW = 536, gridH = 212;
  int gap = (rows <= 4 && cols <= 5) ? 4 : 2;
  int cellW = (gridW - gap * (cols - 1)) / cols;
  int cellH = (gridH - gap * (rows - 1)) / rows;
  if (cellW < 6) cellW = 6;
  if (cellH < 6) cellH = 6;
  bool full = (cellW >= 78 && cellH >= 46);

  lv_obj_t *grid = makeBase(page, gridX, gridY, gridW, gridH);
  for (int r = 1; r <= rows; r++) {
    for (int c = 1; c <= cols; c++) {
      const CellSummary &cs = cells[(r - 1) * cols + (c - 1)];
      bool occupied = cs.first != nullptr;
      uint32_t glow = cs.hasGlow ? cs.glow : highlight;
      int x = (c - 1) * (cellW + gap);
      int y = (r - 1) * (cellH + gap);
      uint32_t bg = cs.matched ? C_ACCENT_BG : (occupied ? C_CARD : 0x202020);
      uint32_t border = cs.matched ? glow : (occupied ? C_BORDER : 0x2A2A2A);
      int borderW = cs.matched ? 2 : 1;
      lv_obj_t *cell = makeBox(grid, x, y, cellW, cellH, bg, 6, borderW, border);

      if (full) {
        char coord[24];
        snprintf(coord, sizeof(coord), "R%d C%d", r, c);
        lv_obj_t *cl = addLabel(cell, coord, 6, 2, cellW - 12, &lv_font_montserrat_12,
                                cs.matched ? glow : C_DIM);
        setDots(cl);
        if (occupied) {
          char idTxt[32];
          if (cs.count > 1) snprintf(idTxt, sizeof(idTxt), "#%d +%d", cs.first->id, cs.count - 1);
          else snprintf(idTxt, sizeof(idTxt), "#%d", cs.first->id);
          lv_obj_t *il = addLabel(cell, idTxt, 6, 2, cellW - 12, &lv_font_montserrat_12,
                                  cs.matched ? glow : C_DIM, LV_TEXT_ALIGN_RIGHT);
          setDots(il);
          makeDot(cell, 6, 20, 8, parseHex6(cs.first->color_hex));
          lv_obj_t *tl = addLabel(cell, spoolTitle(*cs.first).c_str(), 18, 16, cellW - 24,
                                  &lv_font_montserrat_14, C_TEXT);
          setDots(tl);
          lv_obj_t *sl = addLabel(cell, spoolSub(*cs.first).c_str(), 6, 33, cellW - 12,
                                  &lv_font_montserrat_12, C_MUTED);
          setDots(sl);
        } else {
          addLabel(cell, "leer", 0, cellH / 2 - 7, cellW, &lv_font_montserrat_12, C_DIM,
                   LV_TEXT_ALIGN_CENTER);
        }
      } else if (occupied) {
        makeDot(cell, 4, cellH / 2 - 3, 6, parseHex6(cs.first->color_hex));
        char idTxt[24];
        snprintf(idTxt, sizeof(idTxt), "#%d", cs.first->id);
        lv_obj_t *il = addLabel(cell, idTxt, 12, cellH / 2 - 7, cellW - 15,
                                &lv_font_montserrat_12, cs.matched ? glow : C_TEXT);
        setDots(il);
      }
    }
  }

  // LED strip preview card
  lv_obj_t *strip = makeBox(page, 8, 300, 536, 40, C_CARD, 6, 0, C_CARD);
  char slabel[128];
  int cellsTotal = rows * cols;
  snprintf(slabel, sizeof(slabel), "LED-STRIP  %s  |  GPIO %d  |  %d LEDs",
           sel ? sel->name : "-", sel ? sel->led_pin : -1, cellsTotal * pps);
  addLabel(strip, slabel, 10, 4, gridW - 20, &lv_font_montserrat_12, C_MUTED);
  lv_obj_t *ledRow = makeBase(strip, 10, 21, gridW - 20, 12);
  lv_obj_set_flex_flow(ledRow, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(ledRow, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(ledRow, cellsTotal > 30 ? 1 : 2, 0);
  bool drawDots = (cellsTotal <= 32 && pps <= 4);
  int dotSz = cellsTotal > 24 ? 3 : 4;
  for (int r = 1; r <= rows; r++) {
    for (int k = 1; k <= cols; k++) {
      int c = (r % 2 == 1) ? k : (cols - k + 1);
      const CellSummary &ledCs = cells[(r - 1) * cols + (c - 1)];
      bool on = ledCs.matched;
      uint32_t ledGlow = ledCs.hasGlow ? ledCs.glow : highlight;
      lv_obj_t *ledCell = lv_obj_create(ledRow);
      lv_obj_set_height(ledCell, 12);
      lv_obj_set_flex_grow(ledCell, 1);
      lv_obj_set_style_bg_color(ledCell, col(on ? (drawDots ? C_ACCENT_BG : ledGlow) : 0x3A3A3A), 0);
      lv_obj_set_style_bg_opa(ledCell, LV_OPA_COVER, 0);
      lv_obj_set_style_border_width(ledCell, 0, 0);
      lv_obj_set_style_radius(ledCell, 3, 0);
      lv_obj_set_style_pad_all(ledCell, 0, 0);
      lv_obj_remove_flag(ledCell, LV_OBJ_FLAG_SCROLLABLE);
      lv_obj_remove_flag(ledCell, LV_OBJ_FLAG_CLICKABLE);
      if (on && drawDots) {
        lv_obj_set_flex_flow(ledCell, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(ledCell, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(ledCell, 1, 0);
        for (int p = 0; p < pps; p++) makeDot(ledCell, 0, 0, dotSz, ledGlow);
      }
    }
  }

  // Results column (cards on page background, like SpoolBuddy Inventory)
  const int resX = 552;
  const int resW = 240;
  addLabel(page, "TREFFER", resX + 4, 8, resW - 8, &lv_font_montserrat_12, C_ACCENT);
  std::vector<const SpoolItem *> hits;
  if (snap.search_active) {
    for (const auto &sp : snap.spools) {
      if (isMatched(snap, sp.id)) hits.push_back(&sp);
    }
  }
  char rTitle[64];
  if (snap.search_active) {
    snprintf(rTitle, sizeof(rTitle), "%u passende Spule%s", (unsigned) hits.size(),
             hits.size() == 1 ? "" : "n");
  } else {
    strlcpy(rTitle, "Suchergebnisse", sizeof(rTitle));
  }
  lv_obj_t *rtl = addLabel(page, rTitle, resX + 4, 25, resW - 8, &lv_font_montserrat_20, C_TEXT);
  setDots(rtl);
  char rSub[128];
  if (snap.search_active) snprintf(rSub, sizeof(rSub), "Suchbegriff: \"%s\"", snap.query.c_str());
  else strlcpy(rSub, "Suche starten und Treffer markieren", sizeof(rSub));
  lv_obj_t *rsl = addLabel(page, rSub, resX + 4, 50, resW - 8, &lv_font_montserrat_12, C_MUTED);
  setDots(rsl);
  makeBox(page, resX + 4, 70, resW - 8, 1, C_BORDER, 0, 0, C_BORDER);

  lv_obj_t *list = lv_obj_create(page);
  lv_obj_set_pos(list, resX, 78);
  lv_obj_set_size(list, resW, 262);
  lv_obj_set_style_bg_opa(list, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(list, 0, 0);
  lv_obj_set_style_radius(list, 0, 0);
  lv_obj_set_style_pad_all(list, 0, 0);
  lv_obj_set_style_pad_row(list, 6, 0);
  lv_obj_set_style_pad_bottom(list, 4, 0);
  lv_obj_set_style_shadow_width(list, 0, 0);
  lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_AUTO);
  lv_obj_set_scroll_dir(list, LV_DIR_VER);
  lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

  if (!snap.search_active || hits.empty()) {
    lv_obj_t *empty = makeBase(list, 0, 0, resW - 4, 240);
    lv_obj_set_width(empty, lv_pct(100));
    lv_obj_set_height(empty, 240);
    const char *msg = !snap.search_active
                          ? "Noch keine Suche aktiv.\n\nSuche nach Material,\nMarke, Farbe, #ID oder Ort."
                          : "Keine Spule gefunden.\n\nVersuche einen anderen\nBegriff.";
    lv_obj_t *el = addLabel(empty, msg, 8, 40, resW - 20, &lv_font_montserrat_16, C_DIM,
                            LV_TEXT_ALIGN_CENTER);
    setWrap(el);
  } else {
    for (const SpoolItem *sp : hits) {
      lv_obj_t *card = makeBox(list, 0, 0, resW, 58, C_CARD, 6, 0, C_CARD);
      lv_obj_set_width(card, lv_pct(100));
      lv_obj_set_height(card, 58);
      makeDot(card, 8, 10, 12, parseHex6(sp->color_hex));
      char tline[112];
      snprintf(tline, sizeof(tline), "#%d  %s", sp->id, spoolTitle(*sp).c_str());
      lv_obj_t *tl = addLabel(card, tline, 26, 6, resW - 34, &lv_font_montserrat_14, C_TEXT);
      setDots(tl);
      lv_obj_t *sl = addLabel(card, spoolSub(*sp).c_str(), 26, 22, resW - 34,
                              &lv_font_montserrat_12, C_MUTED);
      setDots(sl);
      char loc[96];
      if (sp->placed) snprintf(loc, sizeof(loc), "%s  R%d/C%d", sp->shelf.c_str(), sp->row, sp->col);
      else strlcpy(loc, "Kein Platz im Regal", sizeof(loc));
      lv_obj_t *ll = addLabel(card, loc, 26, 38, resW - 34, &lv_font_montserrat_12,
                              sp->placed ? C_ACCENT : C_DIM);
      setDots(ll);
    }
  }
}

// ---- Status page -----------------------------------------------------------
void addInfoRow(lv_obj_t *parent, int x, int y, int labelW, int valueW, const char *label,
                const char *value, uint32_t valueColor = C_TEXT) {
  addLabel(parent, label, x, y + 2, labelW, &lv_font_montserrat_12, C_MUTED);
  lv_obj_t *v = addLabel(parent, value, x + labelW, y, valueW, &lv_font_montserrat_14,
                         valueColor);
  setDots(v);
}

void buildStatusPage() {
  lv_obj_t *page = s_pages[1];
  lv_obj_clean(page);
  InventorySnapshot snap = inventorySnapshot();
  bool sta = WiFi.status() == WL_CONNECTED;
  bool apMode = (WiFi.getMode() & WIFI_AP) && WiFi.softAPIP() != IPAddress(0, 0, 0, 0);

  const char *bState = "Noch nicht geladen";
  uint32_t bColor = C_DIM;
  if (!snap.configured) {
    bState = "Nicht konfiguriert";
    bColor = C_AMBER;
  } else if (!sta) {
    bState = "Kein WLAN";
    bColor = C_AMBER;
  } else if (snap.loading) {
    bState = "Lade Bestand...";
    bColor = C_AMBER;
  } else if (!snap.error.empty()) {
    bState = "Fehler";
    bColor = C_RED;
  } else if (snap.loaded) {
    bState = "Verbunden";
    bColor = C_ACCENT;
  }

  // Left card
  lv_obj_t *left = makeBox(page, 8, 8, 384, 332, C_CARD, 6, 0, C_CARD);
  addLabel(left, "Status", 0, 5, 384, &lv_font_montserrat_20, C_ACCENT, LV_TEXT_ALIGN_CENTER);
  makeBox(left, 0, 33, 384, 1, C_BORDER, 0, 0, C_BORDER);
  int y = 42;
  const int step = 26;
  const int lx = 12, lblW = 112, valW = 244;
  addInfoRow(left, lx, y, lblW, valW, "Bambuddy", bState, bColor);
  y += step;
  if (!snap.error.empty()) addInfoRow(left, lx, y, lblW, valW, "Fehler", snap.error.c_str(), C_RED);
  else addInfoRow(left, lx, y, lblW, valW, "Bambuddy-URL",
                  settings.bambuddy_url[0] ? settings.bambuddy_url : "-", C_MUTED);
  y += step;
  char buf[192];
  int placed = 0;
  for (const auto &sp : snap.spools) if (sp.placed) placed++;
  if (snap.loaded) snprintf(buf, sizeof(buf), "%u Spulen | %d im Schrank",
                            (unsigned) snap.spools.size(), placed);
  else if (snap.loading) strlcpy(buf, "wird geladen...", sizeof(buf));
  else strlcpy(buf, "-", sizeof(buf));
  addInfoRow(left, lx, y, lblW, valW, "Bestand", buf);
  y += step;
  addInfoRow(left, lx, y, lblW, valW, "Aktualisiert", formatAge(snap).c_str(), C_MUTED);
  y += step;
  if (snap.search_active) {
    snprintf(buf, sizeof(buf), "\"%s\" - %u Treffer", snap.query.c_str(),
             (unsigned) snap.matched_ids.size());
  } else {
    strlcpy(buf, "inaktiv", sizeof(buf));
  }
  addInfoRow(left, lx, y, lblW, valW, "Suche", buf, snap.search_active ? C_ACCENT : C_MUTED);
  y += step;
  if (sta) strlcpy(buf, WiFi.localIP().toString().c_str(), sizeof(buf));
  else if (apMode) snprintf(buf, sizeof(buf), "%s (Hotspot)", WiFi.softAPIP().toString().c_str());
  else strlcpy(buf, "-", sizeof(buf));
  addInfoRow(left, lx, y, lblW, valW, "IP-Adresse", buf);
  y += step;
  snprintf(buf, sizeof(buf), "%s.local", settings.hostname);
  addInfoRow(left, lx, y, lblW, valW, "Hostname", buf);
  y += step;
  addInfoRow(left, lx, y, lblW, valW, "Laufzeit", formatUptime().c_str(), C_MUTED);
  makeButton(left, "Bestand aktualisieren", 12, 282, 360, 36, true, refreshClickCb, nullptr, 16);

  // Right card
  lv_obj_t *right = makeBox(page, 400, 8, 392, 332, C_CARD, 6, 0, C_CARD);
  addLabel(right, "LED & Regale", 0, 5, 392, &lv_font_montserrat_20, C_ACCENT, LV_TEXT_ALIGN_CENTER);
  makeBox(right, 0, 33, 392, 1, C_BORDER, 0, 0, C_BORDER);
  y = 42;
  const int rx = 12, rlblW = 112, rvalW = 256;
  snprintf(buf, sizeof(buf), "%u %%", (unsigned) settings.brightness);
  addInfoRow(right, rx, y, rlblW, rvalW, "Helligkeit", buf);
  y += step;
  addInfoRow(right, rx, y, rlblW, rvalW, "Farbe", settings.highlight_color,
             buddyParseHexColor(settings.highlight_color, 0x00E676));
  y += step;
  addInfoRow(right, rx, y, rlblW, rvalW, "Spulenfarbe", settings.spool_color ? "an" : "aus",
             settings.spool_color ? C_ACCENT : C_MUTED);
  y += step;
  addInfoRow(right, rx, y, rlblW, rvalW, "Puls", settings.pulse ? "an" : "aus",
             settings.pulse ? C_ACCENT : C_MUTED);

  makeBox(right, 12, 144, 368, 1, C_BORDER, 0, 0, C_BORDER);
  addLabel(right, "REGALE & RASTER", 12, 150, 368, &lv_font_montserrat_12, C_ACCENT);
  int ry = 170;
  for (int i = 0; i < BUDDYSEARCH_MAX_SHELVES; i++) {
    const ShelfConfig &sh = settings.shelves[i];
    if (!sh.enabled) continue;
    makeDot(right, 12, ry + 4, 8, buddyParseHexColor(settings.highlight_color, 0x00E676));
    lv_obj_t *nl = addLabel(right, sh.name, 26, ry, 110, &lv_font_montserrat_14, C_TEXT);
    setDots(nl);
    snprintf(buf, sizeof(buf), "GPIO %d | %dx%dx%d | %d LEDs", sh.led_pin, sh.rows, sh.cols,
             sh.pixels_per_spool, buddyLedsPerShelf(sh));
    lv_obj_t *il = addLabel(right, buf, 136, ry + 2, 244, &lv_font_montserrat_12, C_MUTED,
                            LV_TEXT_ALIGN_RIGHT);
    setDots(il);
    ry += 26;
  }
  snprintf(buf, sizeof(buf), "Konfiguration ueber Weboberflaeche:\nhttp://%s.local", settings.hostname);
  lv_obj_t *hint = addLabel(right, buf, 12, 276, 368, &lv_font_montserrat_12, C_DIM);
  setWrap(hint);
}

// ---- LED settings page -----------------------------------------------------
void buildLedPage() {
  lv_obj_t *page = s_pages[2];
  lv_obj_clean(page);
  uint32_t highlight = buddyParseHexColor(settings.highlight_color, 0x00E676);

  // Left card: brightness, highlight colour presets, spool-colour and pulse toggles
  lv_obj_t *left = makeBox(page, 8, 8, 392, 332, C_CARD, 6, 0, C_CARD);
  addLabel(left, "LED-Band", 0, 5, 392, &lv_font_montserrat_20, C_ACCENT, LV_TEXT_ALIGN_CENTER);
  makeBox(left, 0, 33, 392, 1, C_BORDER, 0, 0, C_BORDER);

  addLabel(left, "Helligkeit", 14, 42, 180, &lv_font_montserrat_14, C_TEXT);
  char bbuf[16];
  snprintf(bbuf, sizeof(bbuf), "%u %%", (unsigned) settings.brightness);
  lv_obj_t *brightLbl = addLabel(left, bbuf, 238, 42, 140, &lv_font_montserrat_14, C_ACCENT,
                                 LV_TEXT_ALIGN_RIGHT);
  lv_obj_t *slider = lv_slider_create(left);
  lv_obj_set_pos(slider, 14, 70);
  lv_obj_set_size(slider, 364, 16);
  lv_slider_set_range(slider, 0, 100);
  lv_slider_set_value(slider, settings.brightness, LV_ANIM_OFF);
  lv_obj_set_style_bg_color(slider, col(C_CARD_IN), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(slider, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_border_width(slider, 1, LV_PART_MAIN);
  lv_obj_set_style_border_color(slider, col(C_BORDER), LV_PART_MAIN);
  lv_obj_set_style_radius(slider, 8, LV_PART_MAIN);
  lv_obj_set_style_bg_color(slider, col(C_ACCENT), LV_PART_INDICATOR);
  lv_obj_set_style_bg_opa(slider, LV_OPA_COVER, LV_PART_INDICATOR);
  lv_obj_set_style_radius(slider, 8, LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(slider, col(C_TEXT), LV_PART_KNOB);
  lv_obj_set_style_bg_opa(slider, LV_OPA_COVER, LV_PART_KNOB);
  lv_obj_add_event_cb(slider, ledBrightnessCb, LV_EVENT_VALUE_CHANGED, brightLbl);
  lv_obj_add_event_cb(slider, ledBrightnessCb, LV_EVENT_RELEASED, brightLbl);

  addLabel(left, "Markierungsfarbe", 14, 99, 200, &lv_font_montserrat_14, C_TEXT);
  addLabel(left, settings.highlight_color, 230, 102, 148, &lv_font_montserrat_12, C_ACCENT,
           LV_TEXT_ALIGN_RIGHT);
  for (int i = 0; i < 8; i++) {
    int sc = i % 4;
    int sr = i / 4;
    const char *hex = kLedPresets[i];
    uint32_t rgb = buddyParseHexColor(hex, 0);
    bool sel = strcasecmp(settings.highlight_color, hex) == 0;
    int lum = (int) (((rgb >> 16) & 0xFF) + ((rgb >> 8) & 0xFF) + (rgb & 0xFF)) / 3;
    uint32_t brd = sel ? (lum > 190 ? 0x000000 : 0xFFFFFF) : C_BORDER;
    lv_obj_t *sw = makeBox(left, 14 + sc * 93, 124 + sr * 42, 87, 34, rgb, 6, sel ? 2 : 1, brd);
    lv_obj_add_flag(sw, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(sw, ledColorPresetCb, LV_EVENT_CLICKED, (void *) hex);
  }

  makeToggleRow(left, 212, "LED in Spulenfarbe", "Jede Spule leuchtet in ihrer eigenen Farbe",
                settings.spool_color, ledToggleCb, (void *) (intptr_t) 1);
  makeToggleRow(left, 266, "Pulsieren", "Gefundene Spulen atmen sanft", settings.pulse,
                ledToggleCb, (void *) (intptr_t) 2);

  // Right card: configured LED strips + active colour summary
  lv_obj_t *right = makeBox(page, 408, 8, 384, 332, C_CARD, 6, 0, C_CARD);
  addLabel(right, "LED-Streifen", 0, 5, 384, &lv_font_montserrat_20, C_ACCENT, LV_TEXT_ALIGN_CENTER);
  makeBox(right, 0, 33, 384, 1, C_BORDER, 0, 0, C_BORDER);
  addLabel(right, "REGALE", 12, 42, 360, &lv_font_montserrat_12, C_ACCENT);
  int y = 64;
  int totalLeds = 0;
  int activeShelves = 0;
  char buf[160];
  for (int i = 0; i < BUDDYSEARCH_MAX_SHELVES; i++) {
    const ShelfConfig &sh = settings.shelves[i];
    if (!sh.enabled) continue;
    activeShelves++;
    int leds = buddyLedsPerShelf(sh);
    totalLeds += leds;
    makeDot(right, 12, y + 4, 8, highlight);
    lv_obj_t *nl = addLabel(right, sh.name, 26, y, 110, &lv_font_montserrat_14, C_TEXT);
    setDots(nl);
    snprintf(buf, sizeof(buf), "GPIO %d | %dx%dx%d | %d LEDs", sh.led_pin, sh.rows, sh.cols,
             sh.pixels_per_spool, leds);
    lv_obj_t *il = addLabel(right, buf, 136, y + 2, 236, &lv_font_montserrat_12, C_MUTED,
                            LV_TEXT_ALIGN_RIGHT);
    setDots(il);
    y += 28;
  }
  makeBox(right, 12, 182, 360, 1, C_BORDER, 0, 0, C_BORDER);
  addLabel(right, "AKTIVE FARBE", 12, 190, 360, &lv_font_montserrat_12, C_ACCENT);
  makeDot(right, 12, 216, 34, highlight);
  addLabel(right, settings.spool_color ? "Spulenfarbe" : "Markierungsfarbe", 56, 212, 316,
           &lv_font_montserrat_16, C_TEXT);
  if (settings.spool_color) {
    strlcpy(buf, "Jede Spule in ihrer Filamentfarbe", sizeof(buf));
  } else {
    snprintf(buf, sizeof(buf), "Farbe %s", settings.highlight_color);
  }
  addLabel(right, buf, 56, 233, 316, &lv_font_montserrat_12, C_MUTED);
  snprintf(buf, sizeof(buf), "%d Regal(e) | %d LEDs | Puls %s", activeShelves, totalLeds,
           settings.pulse ? "an" : "aus");
  addLabel(right, buf, 12, 266, 360, &lv_font_montserrat_12, C_MUTED);
  addLabel(right, "Aenderungen werden sofort uebernommen und gespeichert.", 12, 294, 360,
           &lv_font_montserrat_12, C_DIM);
}

// ---- Network page ----------------------------------------------------------
lv_obj_t *makeTouchField(lv_obj_t *parent, int y, const char *label, const char *value,
                         uint32_t valueColor, int mode) {
  lv_obj_t *box = makeBox(parent, 12, y, 368, 44, C_CARD_IN, 8, 1, C_BORDER);
  lv_obj_add_flag(box, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(box, fieldClickCb, LV_EVENT_CLICKED, (void*) (intptr_t) mode);
  addLabel(box, label, 12, 4, 344, &lv_font_montserrat_12, C_MUTED);
  lv_obj_t *v = addLabel(box, value, 12, 20, 344, &lv_font_montserrat_16, valueColor);
  setDots(v);
  return box;
}

void buildNetworkPage() {
  lv_obj_t *page = s_pages[3];
  lv_obj_clean(page);
  InventorySnapshot snap = inventorySnapshot();
  bool sta = WiFi.status() == WL_CONNECTED;
  bool apMode = (WiFi.getMode() & WIFI_AP) && WiFi.softAPIP() != IPAddress(0, 0, 0, 0);
  char buf[224];

  // Left card: editable WLAN / hostname configuration on the touchscreen
  lv_obj_t *left = makeBox(page, 8, 8, 392, 332, C_CARD, 6, 0, C_CARD);
  addLabel(left, "WLAN einrichten", 0, 5, 392, &lv_font_montserrat_20, C_ACCENT,
           LV_TEXT_ALIGN_CENTER);
  makeBox(left, 0, 33, 392, 1, C_BORDER, 0, 0, C_BORDER);

  makeTouchField(left, 42, "WLAN-NAME", s_wifiSsidDraft[0] ? s_wifiSsidDraft : "(nicht gesetzt)",
                 s_wifiSsidDraft[0] ? C_TEXT : C_DIM, 1);
  if (s_wifiPassDraft[0]) {
    makeTouchField(left, 92, "WLAN-PASSWORT", "****** (wird geaendert)", C_ACCENT, 2);
  } else if (settings.wifi_password[0]) {
    makeTouchField(left, 92, "WLAN-PASSWORT", "gesetzt (leer lassen = behalten)", C_MUTED, 2);
  } else {
    makeTouchField(left, 92, "WLAN-PASSWORT", "(kein Passwort)", C_DIM, 2);
  }
  makeTouchField(left, 142, "HOSTNAME (mDNS)",
                 s_wifiHostDraft[0] ? s_wifiHostDraft : settings.hostname, C_TEXT, 3);

  makeButton(left, s_wifiScanning ? "Suche..." : "WLAN suchen", 12, 196, 176, 38, false,
             wifiScanCb, nullptr, 16);
  makeButton(left, "Speichern", 196, 196, 184, 38, true, wifiSaveCb, nullptr, 16);

  if (s_wifiMsg[0]) {
    lv_obj_t *msg = addLabel(left, s_wifiMsg, 12, 244, 368, &lv_font_montserrat_12,
                             s_wifiMsgColor);
    setWrap(msg);
  } else {
    lv_obj_t *msg = addLabel(left, "Aenderungen an WLAN oder Hostname erfordern einen Neustart.",
                             12, 244, 368, &lv_font_montserrat_12, C_DIM);
    setWrap(msg);
  }
  lv_obj_t *hint = addLabel(left,
                            "Tippe ein Feld zum Bearbeiten. Passwort leer lassen, um es zu behalten.",
                            12, 292, 368, &lv_font_montserrat_12, C_DIM);
  setWrap(hint);

  // Right card: current connection state
  lv_obj_t *right = makeBox(page, 400, 8, 392, 332, C_CARD, 6, 0, C_CARD);
  addLabel(right, "Verbindung", 0, 5, 392, &lv_font_montserrat_20, C_ACCENT, LV_TEXT_ALIGN_CENTER);
  makeBox(right, 0, 33, 392, 1, C_BORDER, 0, 0, C_BORDER);
  int y = 42;
  const int step = 26;
  const int rx = 12, rlblW = 132, rvalW = 236;
  const char *mode = (sta && apMode) ? "WLAN + Hotspot" : sta ? "WLAN verbunden" : apMode ? "Hotspot-Modus" : "offline";
  addInfoRow(right, rx, y, rlblW, rvalW, "Modus", mode, sta ? C_ACCENT : (apMode ? C_AMBER : C_RED));
  y += step;
  addInfoRow(right, rx, y, rlblW, rvalW, "WLAN-SSID",
             sta ? WiFi.SSID().c_str() : (settings.wifi_ssid[0] ? settings.wifi_ssid : "-"));
  y += step;
  addInfoRow(right, rx, y, rlblW, rvalW, "IP-Adresse", sta ? WiFi.localIP().toString().c_str() : "-");
  y += step;
  if (sta) snprintf(buf, sizeof(buf), "%d dBm", (int) WiFi.RSSI());
  else strlcpy(buf, "-", sizeof(buf));
  addInfoRow(right, rx, y, rlblW, rvalW, "Signal", buf);
  y += step;
  snprintf(buf, sizeof(buf), "http://%s.local/", settings.hostname);
  addInfoRow(right, rx, y, rlblW, rvalW, "Web-UI", buf, C_ACCENT);
  y += step;
  addInfoRow(right, rx, y, rlblW, rvalW, "Hotspot", apMode ? "aktiv" : "inaktiv",
             apMode ? C_ACCENT : C_MUTED);
  y += step;
  addInfoRow(right, rx, y, rlblW, rvalW, "Bambuddy",
             snap.configured ? settings.bambuddy_url : "nicht konfiguriert",
             snap.configured ? C_TEXT : C_AMBER);
  lv_obj_t *rhint = addLabel(right,
                             "Bambuddy, Regale, Raster und LEDs werden weiterhin in der Weboberflaeche unter Einstellungen konfiguriert.",
                             12, 238, 368, &lv_font_montserrat_12, C_DIM);
  setWrap(rhint);
}

// ---- Page management -------------------------------------------------------
void rebuildPage(int tab) {
  if (tab < 0 || tab > 3) return;
  s_pageDirty[tab] = false;
  s_pageVersion[tab] = s_dataVersion;
  if (tab == 0) buildSearchPage();
  else if (tab == 1) buildStatusPage();
  else if (tab == 2) buildLedPage();
  else buildNetworkPage();
}

void showTab(int tab) {
  if (tab < 0 || tab > 3) return;
  s_activeTab = tab;
  static const char *const titles[4] = {"Spulensuche", "Status", "LED", "Netzwerk"};
  if (s_hdrTitle) lv_label_set_text(s_hdrTitle, titles[tab]);
  for (int i = 0; i < 4; i++) {
    if (s_pages[i]) {
      if (i == tab) lv_obj_remove_flag(s_pages[i], LV_OBJ_FLAG_HIDDEN);
      else lv_obj_add_flag(s_pages[i], LV_OBJ_FLAG_HIDDEN);
    }
    if (s_navBtns[i]) {
      bool act = i == tab;
      lv_obj_set_style_bg_color(s_navBtns[i], col(act ? C_BG : C_BAR), 0);
      if (s_navIcons[i]) {
        if (s_navIconIsImage[i]) {
          lv_obj_set_style_image_recolor(s_navIcons[i], col(act ? C_ACCENT : C_DIM), 0);
          lv_obj_set_style_image_recolor_opa(s_navIcons[i], LV_OPA_COVER, 0);
        } else {
          lv_obj_set_style_text_color(s_navIcons[i], col(act ? C_ACCENT : C_DIM), 0);
        }
      }
      if (s_navLabels[i]) lv_obj_set_style_text_color(s_navLabels[i], col(act ? C_ACCENT : C_DIM), 0);
    }
  }
  if (s_pageDirty[tab] || s_pageVersion[tab] != s_dataVersion) rebuildPage(tab);
  s_lastStatusTickMs = millis();
}

// ---- Shared text modal / keyboard ------------------------------------------
void refreshModalHint(const InventorySnapshot &snap) {
  if (!s_modalHint || s_inputMode != 0) return;
  char buf[96];
  if (snap.query.empty()) {
    strlcpy(buf, "Tippe einen Suchbegriff", sizeof(buf));
    lv_obj_set_style_text_color(s_modalHint, col(C_DIM), 0);
  } else {
    int placed = 0;
    for (const auto &sp : snap.spools) {
      if (sp.placed && isMatched(snap, sp.id)) placed++;
    }
    snprintf(buf, sizeof(buf), "%u Treffer | %d im Schrank",
             (unsigned) snap.matched_ids.size(), placed);
    lv_obj_set_style_text_color(s_modalHint,
                                col(snap.matched_ids.empty() ? C_AMBER : C_ACCENT), 0);
  }
  lv_label_set_text(s_modalHint, buf);
}

void openInputModal(int mode) {
  if (!s_modal || !s_searchTa) return;
  s_inputMode = mode;
  InventorySnapshot snap = inventorySnapshot();
  const char *title = "Spulen suchen";
  const char *ph = "Material, Marke, Farbe, #ID oder Ort...";
  const char *hint = "";
  const char *initial = snap.query.c_str();
  int maxLen = 64;
  if (mode == 1) {
    title = "WLAN-Name";
    ph = "WLAN-Name (SSID)";
    hint = "2,4-GHz-WLAN-Name eingeben";
    initial = s_wifiSsidDraft;
    maxLen = 32;
  } else if (mode == 2) {
    title = "WLAN-Passwort";
    ph = "Neues Passwort (leer = behalten)";
    hint = "Leer lassen = bisheriges Passwort behalten";
    initial = s_wifiPassDraft;
    maxLen = 64;
  } else if (mode == 3) {
    title = "Hostname";
    ph = "bambutagger-buddysearch";
    hint = "3-31 Zeichen, Buchstaben/Ziffern/Bindestrich";
    initial = s_wifiHostDraft;
    maxLen = 31;
  }
  lv_textarea_set_password_mode(s_searchTa, mode == 2);
  lv_textarea_set_max_length(s_searchTa, (uint32_t) maxLen);
  lv_textarea_set_placeholder_text(s_searchTa, ph);
  lv_textarea_set_text(s_searchTa, initial ? initial : "");
  lv_textarea_set_cursor_pos(s_searchTa, LV_TEXTAREA_CURSOR_LAST);
  if (s_modalTitle) lv_label_set_text(s_modalTitle, title);
  if (s_modalHint && mode != 0) {
    lv_label_set_text(s_modalHint, hint);
    lv_obj_set_style_text_color(s_modalHint, col(C_DIM), 0);
  }
  s_modalOpen = true;
  lv_obj_remove_flag(s_modal, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(s_modal);
  lv_obj_add_state(s_searchTa, LV_STATE_FOCUSED);
  if (mode == 0) refreshModalHint(snap);
}

void modalOpen() { openInputModal(0); }

void modalClose() {
  if (!s_modal) return;
  bool wasWifiField = s_modalOpen && s_inputMode != 0;
  s_modalOpen = false;
  lv_obj_add_flag(s_modal, LV_OBJ_FLAG_HIDDEN);
  if (s_searchTa) lv_obj_remove_state(s_searchTa, LV_STATE_FOCUSED);
  s_inputMode = 0;
  if (wasWifiField) s_pageDirty[3] = true;
}

bool openWifiScanModal(int n) {
  if (!s_wifiModal || !s_wifiList) return false;
  struct NetEntry {
    char ssid[33];
    int rssi;
    uint8_t auth;
  };
  std::vector<NetEntry> nets;
  for (int i = 0; i < n; i++) {
    String ssid = WiFi.SSID(i);
    if (ssid.length() == 0 || ssid.length() > 32) continue;
    bool dup = false;
    for (const auto &e : nets) {
      if (ssid.equals(e.ssid)) {
        dup = true;
        break;
      }
    }
    if (dup) continue;
    NetEntry e{};
    strlcpy(e.ssid, ssid.c_str(), sizeof(e.ssid));
    e.rssi = WiFi.RSSI(i);
    e.auth = (uint8_t) WiFi.encryptionType(i);
    nets.push_back(e);
  }
  std::sort(nets.begin(), nets.end(),
            [](const NetEntry &a, const NetEntry &b) { return a.rssi > b.rssi; });
  if (nets.size() > 20) nets.resize(20);
  if (nets.empty()) {
    setWifiMsg("Keine WLAN-Netze gefunden.", C_AMBER);
    return false;
  }
  lv_obj_clean(s_wifiList);
  for (size_t i = 0; i < nets.size(); i++) {
    strlcpy(s_wifiScanNames[i], nets[i].ssid, sizeof(s_wifiScanNames[i]));
    lv_obj_t *row = makeBox(s_wifiList, 0, 0, 560, 44, C_CARD_IN, 6, 1, C_BORDER);
    lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(row, wifiSelectCb, LV_EVENT_CLICKED, (void *) s_wifiScanNames[i]);
    lv_obj_t *l = addLabel(row, nets[i].ssid, 10, 4, 520, &lv_font_montserrat_16, C_TEXT);
    setDots(l);
    lv_obj_remove_flag(l, LV_OBJ_FLAG_CLICKABLE);
    char sub[64];
    snprintf(sub, sizeof(sub), "%s | %d dBm",
             nets[i].auth == WIFI_AUTH_OPEN ? "offen" : "gesichert", nets[i].rssi);
    lv_obj_t *sl = addLabel(row, sub, 10, 25, 520, &lv_font_montserrat_12, C_MUTED);
    setDots(sl);
    lv_obj_remove_flag(sl, LV_OBJ_FLAG_CLICKABLE);
  }
  lv_obj_remove_flag(s_wifiModal, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(s_wifiModal);
  return true;
}

// ---- State polling ---------------------------------------------------------
void pollState() {
  InventorySnapshot snap = inventorySnapshot();
  if (snap.search_generation != s_lastSearchGen || snap.generation != s_lastInvGen) {
    s_lastSearchGen = snap.search_generation;
    s_lastInvGen = snap.generation;
    s_shelfManual = false;
  }

  uint32_t h = 2166136261u;
  auto mix = [&](uint32_t v) {
    h ^= v;
    h *= 16777619u;
  };
  auto mixStr = [&](const char *s) {
    if (!s) return;
    while (*s) mix((uint8_t) *s++);
    mix(0x1E);
  };
  uint32_t settingsHash = hashSettings();
  bool settingsChanged = s_lastSettingsHash != 0 && settingsHash != s_lastSettingsHash;
  s_lastSettingsHash = settingsHash;
  if (settingsChanged) s_settingsDirty = true;
  mix(settingsHash);
  mix(snap.generation);
  mix(snap.search_generation);
  mix(snap.loading ? 1 : 0);
  mix(snap.loaded ? 1 : 0);
  mix(snap.configured ? 1 : 0);
  mix(snap.search_active ? 1 : 0);
  mix((uint32_t) snap.spools.size());
  mix((uint32_t) snap.matched_ids.size());
  mixStr(snap.error.c_str());
  mixStr(snap.query.c_str());

  bool sta = WiFi.status() == WL_CONNECTED;
  bool apMode = (WiFi.getMode() & WIFI_AP) && WiFi.softAPIP() != IPAddress(0, 0, 0, 0);
  mix(sta ? 1 : 0);
  mix(apMode ? 1 : 0);
  mix((uint32_t) WiFi.getMode());
  if (sta) {
    mixStr(WiFi.localIP().toString().c_str());
    mixStr(WiFi.SSID().c_str());
  }
  if (apMode) {
    mixStr(WiFi.softAPIP().toString().c_str());
    mix((uint32_t) WiFi.softAPgetStationNum());
  }

  if (h != s_lastSig) {
    s_lastSig = h;
    s_dataVersion++;
  }
  updateChrome(snap);
  if (s_modalOpen) refreshModalHint(snap);
}

// ---- OTA overlay -----------------------------------------------------------
void uiRefreshNow() {
  uint32_t now = millis();
  if (now != s_lastTickMs) {
    lv_tick_inc(now - s_lastTickMs);
    s_lastTickMs = now;
  }
  lv_timer_handler();
  delay(5);
}

void buildOtaOverlay(lv_obj_t *scr) {
  s_otaOverlay = makeBox(scr, 0, 0, SCR_W, SCR_H, C_BG, 0, 0, C_BG);
  lv_obj_t *card = makeBox(s_otaOverlay, 100, 130, 600, 220, C_CARD, 12, 1, C_BORDER);
  addLabel(card, "FIRMWARE-UPDATE", 0, 18, 600, &lv_font_montserrat_12, C_ACCENT, LV_TEXT_ALIGN_CENTER);
  addLabel(card, "Update laeuft...", 0, 40, 600, &lv_font_montserrat_20, C_TEXT, LV_TEXT_ALIGN_CENTER);
  s_otaMsg = addLabel(card, "Bitte warten", 30, 88, 540, &lv_font_montserrat_16, C_MUTED,
                      LV_TEXT_ALIGN_CENTER);
  lv_obj_t *bar = lv_bar_create(card);
  lv_obj_set_pos(bar, 40, 132);
  lv_obj_set_size(bar, 520, 14);
  lv_bar_set_range(bar, 0, 100);
  lv_bar_set_value(bar, 0, LV_ANIM_OFF);
  lv_obj_set_style_bg_color(bar, col(C_BORDER), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_radius(bar, 7, LV_PART_MAIN);
  lv_obj_set_style_bg_color(bar, col(C_ACCENT), LV_PART_INDICATOR);
  lv_obj_set_style_radius(bar, 7, LV_PART_INDICATOR);
  s_otaBar = bar;
  addLabel(card, "Bitte das Geraet nicht vom Strom trennen.", 0, 168, 600,
           &lv_font_montserrat_12, C_DIM, LV_TEXT_ALIGN_CENTER);
  lv_obj_add_flag(s_otaOverlay, LV_OBJ_FLAG_HIDDEN);
}

}  // namespace

// ---- Public API ------------------------------------------------------------
void uiApplySettingsNow() {
  uint32_t now = millis();
  lv_tick_inc(now - s_lastTickMs);
  s_lastTickMs = now;
  pollState();
  if (s_pageDirty[s_activeTab] || s_pageVersion[s_activeTab] != s_dataVersion) {
    rebuildPage(s_activeTab);
  }
  lv_timer_handler();
  s_settingsDirty = false;
  delay(2);
}

void uiOtaBegin(const char *msg) {
  if (!s_otaOverlay) return;
  if (s_otaBar) lv_bar_set_value(s_otaBar, 0, LV_ANIM_OFF);
  if (s_otaMsg) lv_label_set_text(s_otaMsg, msg && msg[0] ? msg : "Bitte warten");
  lv_obj_remove_flag(s_otaOverlay, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(s_otaOverlay);
  uiRefreshNow();
}

void uiOtaProgress(int percent, const char *msg) {
  if (!s_otaOverlay) return;
  if (percent < 0) percent = 0;
  if (percent > 100) percent = 100;
  if (s_otaBar) lv_bar_set_value(s_otaBar, percent, LV_ANIM_OFF);
  if (s_otaMsg && msg) lv_label_set_text(s_otaMsg, msg);
  uiRefreshNow();
}

void uiOtaEnd() {
  if (!s_otaOverlay) return;
  lv_obj_add_flag(s_otaOverlay, LV_OBJ_FLAG_HIDDEN);
  uiRefreshNow();
}

void uiBegin() {
  lv_obj_t *scr = lv_scr_act();
  lv_obj_clean(scr);
  lv_obj_set_style_bg_color(scr, col(C_BG), 0);
  lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(scr, 0, 0);
  lv_obj_set_style_pad_all(scr, 0, 0);

  // Header (SpoolBuddy: brand logo left, title centred, status icons right)
  lv_obj_t *hdr = makeBox(scr, 0, 0, SCR_W, HDR_H, C_BAR, 0, 0, C_BAR);
  lv_obj_t *logo = lv_image_create(hdr);
  lv_image_set_src(logo, &buddy_logo_small);
  lv_obj_set_pos(logo, 8, 7);
  lv_obj_remove_flag(logo, LV_OBJ_FLAG_CLICKABLE);
  s_hdrTitle = addLabel(hdr, "Spulensuche", 150, 11, 520, &lv_font_montserrat_16, C_TEXT,
                        LV_TEXT_ALIGN_CENTER);
  const char *symbols[2] = {LV_SYMBOL_WIFI, LV_SYMBOL_DRIVE};
  for (int i = 0; i < 2; i++) {
    s_hdrIcons[i] = addLabel(hdr, symbols[i], 716 + i * 32, 7, 28, &lv_font_montserrat_24,
                             C_DIM, LV_TEXT_ALIGN_CENTER);
  }

  // Content pages
  lv_obj_t *content = makeBase(scr, 0, CONT_Y, SCR_W, CONT_H);
  for (int i = 0; i < 4; i++) {
    s_pages[i] = makeBase(content, 0, 0, SCR_W, CONT_H);
    lv_obj_add_flag(s_pages[i], LV_OBJ_FLAG_HIDDEN);
  }

  // Status strip (SpoolBuddy: LED + centered text)
  lv_obj_t *status = makeBox(scr, 0, STAT_Y, SCR_W, STAT_H, C_BAR, 0, 1, C_BORDER);
  s_statusDot = makeDot(status, 10, (STAT_H - 8) / 2, 8, C_ACCENT);
  s_statusLbl = addLabel(status, "", 26, 6, SCR_W - 52, &lv_font_montserrat_12, C_ACCENT,
                         LV_TEXT_ALIGN_CENTER);
  setDots(s_statusLbl);

  // Bottom navigation (SpoolBuddy: icon over label, active tab green on page bg)
  lv_obj_t *nav = makeBox(scr, 0, NAV_Y, SCR_W, NAV_H, C_BAR, 0, 0, C_BAR);
  const char *navTitles[4] = {"Suche", "Status", "LED", "Netzwerk"};
  const char *navIcons[4] = {nullptr, LV_SYMBOL_BARS, LV_SYMBOL_SETTINGS, LV_SYMBOL_WIFI};
  const int btnW[4] = {200, 200, 200, 200};
  int bx = 0;
  for (int i = 0; i < 4; i++) {
    lv_obj_t *btn = makeBox(nav, bx, 0, btnW[i], NAV_H, C_BAR, 0, 0, C_BAR);
    lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(btn, 1, 0);
    lv_obj_add_event_cb(btn, navClickCb, LV_EVENT_CLICKED, (void*) (intptr_t) (i + 1));
    s_navBtns[i] = btn;
    lv_obj_t *ic = nullptr;
    if (i == 0) {
      ic = lv_image_create(btn);
      lv_image_set_src(ic, &buddy_icon_search_help);
      lv_obj_remove_flag(ic, LV_OBJ_FLAG_CLICKABLE);
      lv_obj_set_style_image_recolor(ic, col(C_DIM), 0);
      lv_obj_set_style_image_recolor_opa(ic, LV_OPA_COVER, 0);
      s_navIconIsImage[i] = true;
    } else {
      ic = lv_label_create(btn);
      lv_label_set_text(ic, navIcons[i]);
      lv_obj_set_style_text_font(ic, &lv_font_montserrat_24, 0);
      lv_obj_set_style_text_color(ic, col(C_DIM), 0);
      s_navIconIsImage[i] = false;
    }
    s_navIcons[i] = ic;
    lv_obj_t *lb = lv_label_create(btn);
    lv_label_set_text(lb, navTitles[i]);
    lv_obj_set_style_text_font(lb, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(lb, col(C_DIM), 0);
    s_navLabels[i] = lb;
    bx += btnW[i];
  }

  // Search modal: SpoolBuddy-style dimmed backdrop + bottom keyboard sheet
  s_modal = makeBox(scr, 0, 0, SCR_W, SCR_H, 0x000000, 0, 0, 0x000000);
  lv_obj_set_style_bg_opa(s_modal, LV_OPA_50, 0);
  lv_obj_add_flag(s_modal, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(s_modal, modalCloseCb, LV_EVENT_CLICKED, nullptr);

  lv_obj_t *card = makeBox(s_modal, 0, SCR_H - SHEET_H, SCR_W, SHEET_H, C_CARD, 12, 2, C_BORDER);
  lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);  // swallow backdrop taps
  lv_obj_remove_flag(card, LV_OBJ_FLAG_EVENT_BUBBLE);
  s_modalTitle = addLabel(card, "Spulen suchen", 8, 13, 420, &lv_font_montserrat_16, C_ACCENT);
  s_modalHint = addLabel(card, "", 460, 16, 332, &lv_font_montserrat_12, C_DIM,
                         LV_TEXT_ALIGN_RIGHT);
  setDots(s_modalHint);

  s_searchTa = lv_textarea_create(card);
  lv_obj_set_pos(s_searchTa, 8, 44);
  lv_obj_set_size(s_searchTa, SCR_W - 16, 38);
  lv_textarea_set_one_line(s_searchTa, true);
  lv_textarea_set_max_length(s_searchTa, 64);
  lv_textarea_set_placeholder_text(s_searchTa, "Material, Marke, Farbe, #ID oder Ort...");
  lv_obj_set_style_text_font(s_searchTa, &lv_font_montserrat_16, 0);
  lv_obj_set_style_text_color(s_searchTa, col(C_TEXT), 0);
  lv_obj_set_style_text_color(s_searchTa, col(C_DIM), LV_PART_TEXTAREA_PLACEHOLDER);
  lv_obj_set_style_bg_color(s_searchTa, col(C_CARD_IN), 0);
  lv_obj_set_style_bg_opa(s_searchTa, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(s_searchTa, 2, 0);
  lv_obj_set_style_border_color(s_searchTa, col(C_BORDER), 0);
  lv_obj_set_style_border_color(s_searchTa, col(C_ACCENT), LV_STATE_FOCUSED);
  lv_obj_set_style_radius(s_searchTa, 6, 0);
  lv_obj_set_style_pad_left(s_searchTa, 10, 0);
  lv_obj_set_style_pad_right(s_searchTa, 10, 0);
  lv_obj_set_style_pad_top(s_searchTa, 7, 0);
  lv_obj_set_style_pad_bottom(s_searchTa, 7, 0);
  lv_obj_set_scrollbar_mode(s_searchTa, LV_SCROLLBAR_MODE_OFF);

  buildKeyboard(card);
  lv_obj_add_flag(s_modal, LV_OBJ_FLAG_HIDDEN);

  // WLAN scan result modal
  s_wifiModal = makeBox(scr, 0, 0, SCR_W, SCR_H, 0x000000, 0, 0, 0x000000);
  lv_obj_set_style_bg_opa(s_wifiModal, LV_OPA_50, 0);
  lv_obj_add_flag(s_wifiModal, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(s_wifiModal, wifiModalCloseCb, LV_EVENT_CLICKED, nullptr);
  lv_obj_t *wcard = makeBox(s_wifiModal, 100, 40, 600, 400, C_CARD, 12, 2, C_BORDER);
  lv_obj_add_flag(wcard, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(wcard, LV_OBJ_FLAG_EVENT_BUBBLE);
  addLabel(wcard, "WLAN auswaehlen", 16, 12, 400, &lv_font_montserrat_16, C_ACCENT);
  makeButton(wcard, "Schliessen", 488, 8, 100, 32, false, wifiModalCloseCb, nullptr, 12);
  s_wifiList = lv_obj_create(wcard);
  lv_obj_set_pos(s_wifiList, 12, 52);
  lv_obj_set_size(s_wifiList, 576, 336);
  lv_obj_set_style_bg_opa(s_wifiList, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(s_wifiList, 0, 0);
  lv_obj_set_style_radius(s_wifiList, 0, 0);
  lv_obj_set_style_pad_all(s_wifiList, 0, 0);
  lv_obj_set_style_pad_row(s_wifiList, 6, 0);
  lv_obj_set_style_pad_right(s_wifiList, 4, 0);
  lv_obj_set_style_shadow_width(s_wifiList, 0, 0);
  lv_obj_set_scrollbar_mode(s_wifiList, LV_SCROLLBAR_MODE_AUTO);
  lv_obj_set_scroll_dir(s_wifiList, LV_DIR_VER);
  lv_obj_set_flex_flow(s_wifiList, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(s_wifiList, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_add_flag(s_wifiModal, LV_OBJ_FLAG_HIDDEN);

  // OTA progress overlay (above everything)
  buildOtaOverlay(scr);

  s_activeTab = 0;
  s_modalOpen = false;
  s_inputMode = 0;
  s_selectedShelf[0] = '\0';
  s_shelfManual = false;
  s_lastSearchGen = 0;
  s_lastInvGen = 0;
  s_dataVersion = 1;
  s_lastSig = 0;
  s_settingsDirty = false;
  s_lastSettingsHash = hashSettings();
  s_pageDirty[0] = s_pageDirty[1] = s_pageDirty[2] = s_pageDirty[3] = true;
  s_pageVersion[0] = s_pageVersion[1] = s_pageVersion[2] = s_pageVersion[3] = 0;
  s_lastTickMs = millis();
  s_lastPollMs = 0;
  s_lastStatusTickMs = millis();
  strlcpy(s_wifiSsidDraft, settings.wifi_ssid, sizeof(s_wifiSsidDraft));
  s_wifiPassDraft[0] = '\0';
  strlcpy(s_wifiHostDraft, settings.hostname, sizeof(s_wifiHostDraft));
  s_wifiMsg[0] = '\0';
  s_wifiMsgColor = C_MUTED;
  s_wifiScanning = false;
  s_uiRebootAt = 0;

  pollState();
  showTab(0);
}

void uiLoop() {
  uint32_t now = millis();
  lv_tick_inc(now - s_lastTickMs);
  s_lastTickMs = now;

  if (s_wifiScanning) {
    int n = WiFi.scanComplete();
    if (n == WIFI_SCAN_FAILED) {
      s_wifiScanning = false;
      WiFi.scanDelete();
      setWifiMsg("WLAN-Suche fehlgeschlagen.", C_RED);
    } else if (n >= 0) {
      s_wifiScanning = false;
      bool opened = openWifiScanModal(n);
      WiFi.scanDelete();
      if (opened) {
        s_wifiMsg[0] = '\0';
        s_wifiMsgColor = C_MUTED;
        s_pageDirty[3] = true;
      }
    } else if ((uint32_t) (now - s_wifiScanStartMs) > 20000UL) {
      s_wifiScanning = false;
      WiFi.scanDelete();
      setWifiMsg("WLAN-Suche: Zeitueberschreitung.", C_RED);
    }
  }

  if (s_lastPollMs == 0 || (uint32_t) (now - s_lastPollMs) >= 120) {
    s_lastPollMs = now;
    pollState();
    if (s_activeTab != 0 && s_activeTab != 2 && (uint32_t) (now - s_lastStatusTickMs) >= 5000) {
      s_lastStatusTickMs = now;
      s_dataVersion++;  // refresh uptime, age and RSSI on status/network pages
    }
  }

  bool hiddenRender = false;
  if (s_pageDirty[s_activeTab] || s_pageVersion[s_activeTab] != s_dataVersion) {
    if (s_settingsDirty) {
      // A settings change requires rebuilding the page. LVGL flushes the new
      // page in strips; keep the backlight off until the full frame is in the
      // framebuffer so the scanout never shows a half-updated page.
      displayBacklightBlank();
      rebuildPage(s_activeTab);
      lv_timer_handler();
      s_settingsDirty = false;
      displayBacklightRestore();
      hiddenRender = true;
    } else {
      rebuildPage(s_activeTab);
    }
  }

  if (!hiddenRender) lv_timer_handler();
  if (s_uiRebootAt != 0 && (int32_t) (millis() - s_uiRebootAt) >= 0) {
    s_uiRebootAt = 0;
    delay(80);
    ESP.restart();
  }
  delay(5);
}
