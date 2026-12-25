#include "BuddyUi.h"

#include <Arduino.h>
#include <WiFi.h>
#include <lvgl.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include <string>
#include <vector>

#include "../BuddyLeds.h"
#include "../Inventory.h"
#include "../Settings.h"
#include "version.h"

namespace {

// ---- Theme -----------------------------------------------------------------
constexpr uint32_t C_BG      = 0x0F1312;
constexpr uint32_t C_BAR     = 0x151B19;
constexpr uint32_t C_PANEL   = 0x181F1D;
constexpr uint32_t C_PANEL2  = 0x202927;
constexpr uint32_t C_LINE    = 0x2D3835;
constexpr uint32_t C_TEXT    = 0xF2F5F4;
constexpr uint32_t C_MUTED   = 0x98A8A4;
constexpr uint32_t C_MUTED2  = 0x6D7C78;
constexpr uint32_t C_ACCENT  = 0x2BD1A7;
constexpr uint32_t C_ACC_DK  = 0x143B31;
constexpr uint32_t C_AMBER   = 0xF2B33D;
constexpr uint32_t C_RED     = 0xFF6B7A;

constexpr int SCR_W = 800;
constexpr int SCR_H = 480;
constexpr int HDR_H = 46;
constexpr int CONTENT_H = 388;
constexpr int NAV_Y = 434;
constexpr int NAV_H = 46;

constexpr int LEFT_X = 12;
constexpr int LEFT_W = 540;
constexpr int GRID_Y = 92;
constexpr int GRID_H = 246;
constexpr int RIGHT_X = 564;
constexpr int RIGHT_W = 224;

inline lv_color_t col(uint32_t rgb) { return lv_color_hex(rgb); }

// ---- Widget state ----------------------------------------------------------
lv_obj_t *s_pages[3] = {nullptr, nullptr, nullptr};
lv_obj_t *s_navLabels[3] = {nullptr, nullptr, nullptr};
lv_obj_t *s_navIndicators[3] = {nullptr, nullptr, nullptr};
lv_obj_t *s_hdrDot = nullptr;
lv_obj_t *s_hdrNet = nullptr;
lv_obj_t *s_hdrSum = nullptr;
lv_obj_t *s_modal = nullptr;
lv_obj_t *s_searchTa = nullptr;
lv_obj_t *s_modalHint = nullptr;
lv_obj_t *s_keyboard = nullptr;

int s_activeTab = 0;
uint32_t s_dataVersion = 1;
uint32_t s_pageVersion[3] = {0, 0, 0};
bool s_pageDirty[3] = {true, true, true};
uint32_t s_lastSig = 0;
uint32_t s_lastTickMs = 0;
uint32_t s_lastPollMs = 0;
uint32_t s_lastStatusTickMs = 0;
bool s_modalOpen = false;
char s_selectedShelf[32] = "";

// ---- Forward declarations --------------------------------------------------
void rebuildPage(int tab);
void showTab(int tab);
void modalOpen();
void modalClose();
void refreshModalHint(const InventorySnapshot &snap);
void pollState();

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

void setDots(lv_obj_t *label) {
  lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
}

void setWrap(lv_obj_t *label) {
  lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
}

lv_obj_t *makeDot(lv_obj_t *parent, int x, int y, int size, uint32_t rgb) {
  lv_obj_t *d = makeBox(parent, x, y, size, size, rgb, size / 2, 0, rgb);
  return d;
}

lv_obj_t *makeButton(lv_obj_t *parent, const char *text, int x, int y, int w, int h,
                     bool accent, lv_event_cb_t cb, void *user, int fontPx = 14) {
  lv_obj_t *btn = makeBox(parent, x, y, w, h, accent ? C_ACC_DK : C_PANEL2, 10, 1,
                          accent ? C_ACCENT : C_LINE);
  lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_bg_color(btn, col(accent ? 0x1B4D40 : 0x2A3532), LV_STATE_PRESSED);
  lv_obj_set_style_border_color(btn, col(accent ? C_ACCENT : C_LINE), LV_STATE_PRESSED);
  lv_obj_t *lbl = lv_label_create(btn);
  lv_label_set_text(lbl, text);
  const lv_font_t *font = &lv_font_montserrat_14;
  if (fontPx <= 12) font = &lv_font_montserrat_12;
  else if (fontPx >= 16) font = &lv_font_montserrat_16;
  lv_obj_set_style_text_font(lbl, font, 0);
  lv_obj_set_style_text_color(lbl, col(accent ? C_ACCENT : C_TEXT), 0);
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
  mix((uint32_t) settings.rows);
  mix((uint32_t) settings.cols);
  mix((uint32_t) settings.pixels_per_spool);
  mix((uint32_t) settings.brightness);
  for (const char *p = settings.highlight_color; *p; p++) mix((uint8_t) *p);
  mix(settings.pulse ? 1 : 0);
  mix(settings.status_led_enabled ? 1 : 0);
  mix((uint32_t) settings.status_led_pin);
  for (int i = 0; i < BUDDYSEARCH_MAX_SHELVES; i++) {
    const ShelfConfig &sh = settings.shelves[i];
    mix(sh.enabled ? 1 : 0);
    mix((uint32_t) sh.led_pin);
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

void modalCloseCb(lv_event_t *e) {
  (void) e;
  modalClose();
}

void modalClearCb(lv_event_t *e) {
  (void) e;
  if (s_searchTa) lv_textarea_set_text(s_searchTa, "");
  inventorySetSearch("");
  refreshModalHint(inventorySnapshot());
}

void searchTaCb(lv_event_t *e) {
  lv_event_code_t code = lv_event_get_code(e);
  if (code == LV_EVENT_VALUE_CHANGED) {
    const char *txt = s_searchTa ? lv_textarea_get_text(s_searchTa) : "";
    inventorySetSearch(txt ? txt : "");
    refreshModalHint(inventorySnapshot());
  } else if (code == LV_EVENT_READY || code == LV_EVENT_CANCEL) {
    modalClose();
  }
}

// ---- Header ----------------------------------------------------------------
void updateHeader(const InventorySnapshot &snap) {
  if (!s_hdrDot || !s_hdrNet || !s_hdrSum) return;
  bool sta = WiFi.status() == WL_CONNECTED;
  bool apMode = (WiFi.getMode() & WIFI_AP) && WiFi.softAPIP() != IPAddress(0, 0, 0, 0);

  uint32_t dotColor = C_ACCENT;
  char net[96] = "";
  if (!sta) {
    if (apMode) {
      dotColor = C_AMBER;
      snprintf(net, sizeof(net), "Hotspot %s", WiFi.softAPIP().toString().c_str());
    } else {
      dotColor = C_RED;
      strlcpy(net, "Kein Netzwerk", sizeof(net));
    }
  } else if (!snap.configured) {
    dotColor = C_AMBER;
    strlcpy(net, "Bambuddy nicht konfiguriert", sizeof(net));
  } else if (snap.loading) {
    dotColor = C_AMBER;
    strlcpy(net, "Lade Bambuddy-Bestand...", sizeof(net));
  } else if (!snap.error.empty()) {
    dotColor = C_RED;
    strlcpy(net, "Bambuddy nicht erreichbar", sizeof(net));
  } else {
    dotColor = C_ACCENT;
    snprintf(net, sizeof(net), "WLAN %s", WiFi.localIP().toString().c_str());
  }
  lv_obj_set_style_bg_color(s_hdrDot, col(dotColor), 0);
  lv_label_set_text(s_hdrNet, net);
  lv_obj_set_style_text_color(s_hdrNet, col(dotColor == C_ACCENT ? C_TEXT : dotColor), 0);

  char sum[96];
  int placed = 0;
  for (const auto &sp : snap.spools) {
    if (sp.placed) placed++;
  }
  if (snap.loading && !snap.loaded) {
    strlcpy(sum, "Lade Bestand...", sizeof(sum));
  } else if (!snap.loaded) {
    strlcpy(sum, "Kein Bestand", sizeof(sum));
  } else {
    snprintf(sum, sizeof(sum), "%u Spulen | %d im Regal", (unsigned) snap.spools.size(),
             placed);
  }
  lv_label_set_text(s_hdrSum, sum);
}

// ---- Search page -----------------------------------------------------------
struct CellSummary {
  const SpoolItem *first = nullptr;
  int count = 0;
  bool matched = false;
};

void buildSearchPage() {
  lv_obj_t *page = s_pages[0];
  lv_obj_clean(page);
  InventorySnapshot snap = inventorySnapshot();
  resolveSelectedShelf();
  const ShelfConfig *sel = findEnabledShelf(s_selectedShelf);
  uint32_t highlight = buddyParseHexColor(settings.highlight_color, 0x00E676);

  // Search row
  lv_obj_t *searchBox = makeBox(page, LEFT_X, 8, 400, 44, C_PANEL, 12, 1, C_LINE);
  lv_obj_add_flag(searchBox, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(searchBox, openSearchCb, LV_EVENT_CLICKED, nullptr);
  char searchTxt[144];
  if (snap.query.empty()) {
    snprintf(searchTxt, sizeof(searchTxt), "Spule suchen...");
  } else {
    snprintf(searchTxt, sizeof(searchTxt), "Suche: %s", snap.query.c_str());
  }
  lv_obj_t *searchLbl = addLabel(searchBox, searchTxt, 14, 12, 372, &lv_font_montserrat_16,
                                 snap.query.empty() ? C_MUTED : C_TEXT);
  setDots(searchLbl);
  makeButton(page, "Laden", 418, 8, 62, 44, false, refreshClickCb, nullptr, 14);
  makeButton(page, "Leeren", 486, 8, 66, 44, false, clearClickCb, nullptr, 14);

  // Shelf tabs
  int shelfCount = 0;
  for (int i = 0; i < BUDDYSEARCH_MAX_SHELVES; i++) {
    if (settings.shelves[i].enabled) shelfCount++;
  }
  if (shelfCount > 0) {
    lv_obj_t *tabs = makeBase(page, LEFT_X, 58, LEFT_W, 28);
    lv_obj_set_flex_flow(tabs, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(tabs, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(tabs, 6, 0);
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
      if (snap.search_active) snprintf(label, sizeof(label), "%s  %d", sh.name, hits);
      else strlcpy(label, sh.name, sizeof(label));
      bool active = sel && strcasecmp(sh.name, sel->name) == 0;
      lv_obj_t *tab = makeButton(tabs, label, 0, 0, 100, 28, active, shelfTabCb,
                                 (void*) (intptr_t) (i + 1), 12);
      lv_obj_set_flex_grow(tab, 1);
      lv_obj_set_height(tab, 28);
    }
  }

  // Grid
  int rows = settings.rows > 0 ? settings.rows : 1;
  int cols = settings.cols > 0 ? settings.cols : 1;
  if (rows > 12) rows = 12;
  if (cols > 12) cols = 12;
  int pps = settings.pixels_per_spool > 0 ? settings.pixels_per_spool : 1;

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
      if (isMatched(snap, sp.id)) cs.matched = true;
    }
  }

  int gap = (rows > 6 || cols > 8) ? 3 : 6;
  int cellW = (LEFT_W - gap * (cols - 1)) / cols;
  int cellH = (GRID_H - gap * (rows - 1)) / rows;
  if (cellW < 6) cellW = 6;
  if (cellH < 6) cellH = 6;
  bool full = (cellW >= 78 && cellH >= 52);

  lv_obj_t *grid = makeBase(page, LEFT_X, GRID_Y, LEFT_W, GRID_H);
  for (int r = 1; r <= rows; r++) {
    for (int c = 1; c <= cols; c++) {
      const CellSummary &cs = cells[(r - 1) * cols + (c - 1)];
      bool occupied = cs.first != nullptr;
      int x = (c - 1) * (cellW + gap);
      int y = (r - 1) * (cellH + gap);
      uint32_t bg = cs.matched ? 0x14312A : (occupied ? C_PANEL2 : 0x131817);
      uint32_t border = cs.matched ? highlight : (occupied ? 0x35413E : 0x232C2A);
      int borderW = cs.matched ? 2 : 1;
      lv_obj_t *cell = makeBox(grid, x, y, cellW, cellH, bg, full ? 8 : 4, borderW, border);

      if (full) {
        char coord[24];
        snprintf(coord, sizeof(coord), "R%d C%d", r, c);
        lv_obj_t *cl = addLabel(cell, coord, 6, 3, cellW - 12, &lv_font_montserrat_12, C_MUTED);
        setDots(cl);
        if (occupied) {
          char idTxt[32];
          if (cs.count > 1) snprintf(idTxt, sizeof(idTxt), "#%d +%d", cs.first->id, cs.count - 1);
          else snprintf(idTxt, sizeof(idTxt), "#%d", cs.first->id);
          lv_obj_t *il = addLabel(cell, idTxt, 6, 3, cellW - 12, &lv_font_montserrat_12,
                                  cs.matched ? highlight : C_MUTED, LV_TEXT_ALIGN_RIGHT);
          setDots(il);
          makeDot(cell, 6, 22, 10, parseHex6(cs.first->color_hex));
          std::string title = spoolTitle(*cs.first);
          lv_obj_t *tl = addLabel(cell, title.c_str(), 21, 18, cellW - 27, &lv_font_montserrat_14,
                                  C_TEXT);
          setDots(tl);
          lv_obj_t *sl = addLabel(cell, spoolSub(*cs.first).c_str(), 6, 37, cellW - 12,
                                  &lv_font_montserrat_12, C_MUTED);
          setDots(sl);
        } else {
          lv_obj_t *el = addLabel(cell, "leer", 0, cellH / 2 - 8, cellW, &lv_font_montserrat_12,
                                  C_MUTED2, LV_TEXT_ALIGN_CENTER);
          (void) el;
        }
      } else if (occupied) {
        makeDot(cell, 4, cellH / 2 - 3, 6, parseHex6(cs.first->color_hex));
        char idTxt[24];
        snprintf(idTxt, sizeof(idTxt), "#%d", cs.first->id);
        lv_obj_t *il = addLabel(cell, idTxt, 12, cellH / 2 - 7, cellW - 15,
                                &lv_font_montserrat_12, cs.matched ? highlight : C_TEXT);
        setDots(il);
      }
    }
  }

  // Strip preview
  lv_obj_t *strip = makeBox(page, LEFT_X, 344, LEFT_W, 38, C_PANEL, 12, 1, C_LINE);
  char slabel[128];
  int cellsTotal = rows * cols;
  snprintf(slabel, sizeof(slabel), "LED-Streifen %s | GPIO %d | %d LEDs",
           sel ? sel->name : "-", sel ? sel->led_pin : -1, cellsTotal * pps);
  addLabel(strip, slabel, 10, 3, LEFT_W - 20, &lv_font_montserrat_12, C_MUTED);
  lv_obj_t *ledRow = makeBase(strip, 10, 20, LEFT_W - 20, 14);
  lv_obj_set_flex_flow(ledRow, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(ledRow, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(ledRow, cellsTotal > 30 ? 1 : 2, 0);
  bool drawDots = (cellsTotal <= 32 && pps <= 4);
  int dotSz = cellsTotal > 24 ? 3 : 5;
  for (int r = 1; r <= rows; r++) {
    for (int k = 1; k <= cols; k++) {
      int c = (r % 2 == 1) ? k : (cols - k + 1);
      bool on = cells[(r - 1) * cols + (c - 1)].matched;
      lv_obj_t *ledCell = lv_obj_create(ledRow);
      lv_obj_set_height(ledCell, 12);
      lv_obj_set_flex_grow(ledCell, 1);
      lv_obj_set_style_bg_color(ledCell, col(on ? (drawDots ? 0x1A4036 : highlight) : 0x242D2B), 0);
      lv_obj_set_style_bg_opa(ledCell, LV_OPA_COVER, 0);
      lv_obj_set_style_border_width(ledCell, 0, 0);
      lv_obj_set_style_radius(ledCell, 4, 0);
      lv_obj_set_style_pad_all(ledCell, 0, 0);
      lv_obj_remove_flag(ledCell, LV_OBJ_FLAG_SCROLLABLE);
      lv_obj_remove_flag(ledCell, LV_OBJ_FLAG_CLICKABLE);
      if (on && drawDots) {
        lv_obj_set_flex_flow(ledCell, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(ledCell, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(ledCell, 1, 0);
        for (int p = 0; p < pps; p++) {
          makeDot(ledCell, 0, 0, dotSz, highlight);
        }
      }
    }
  }

  // Results panel
  lv_obj_t *panel = makeBox(page, RIGHT_X, 8, RIGHT_W, 374, C_PANEL, 14, 1, C_LINE);
  addLabel(panel, "TREFFER", 14, 12, 196, &lv_font_montserrat_12, C_ACCENT);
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
  lv_obj_t *rtl = addLabel(panel, rTitle, 14, 28, 196, &lv_font_montserrat_16, C_TEXT);
  setDots(rtl);
  char rSub[128];
  if (snap.search_active) {
    snprintf(rSub, sizeof(rSub), "Suchbegriff: \"%s\"", snap.query.c_str());
  } else {
    strlcpy(rSub, "Suche starten und Treffer markieren.", sizeof(rSub));
  }
  lv_obj_t *rsl = addLabel(panel, rSub, 14, 50, 196, &lv_font_montserrat_12, C_MUTED);
  setDots(rsl);
  makeBox(panel, 14, 70, 196, 1, C_LINE, 0, 0, C_LINE);

  lv_obj_t *list = lv_obj_create(panel);
  lv_obj_set_pos(list, 8, 78);
  lv_obj_set_size(list, 208, 288);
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
    lv_obj_t *empty = makeBase(list, 0, 0, 200, 250);
    lv_obj_set_width(empty, lv_pct(100));
    lv_obj_set_height(empty, 250);
    const char *msg = !snap.search_active
                          ? "Noch keine Suche aktiv.\n\nSuche nach Material,\nMarke, Farbe, #ID oder Ort."
                          : "Keine Spule gefunden.\n\nVersuche einen anderen\nBegriff.";
    lv_obj_t *el = addLabel(empty, msg, 8, 48, 192, &lv_font_montserrat_14, C_MUTED,
                            LV_TEXT_ALIGN_CENTER);
    setWrap(el);
  } else {
    for (const SpoolItem *sp : hits) {
      lv_obj_t *card = lv_obj_create(list);
      lv_obj_set_width(card, lv_pct(100));
      lv_obj_set_height(card, 58);
      lv_obj_set_style_bg_color(card, col(C_PANEL2), 0);
      lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
      lv_obj_set_style_border_width(card, 1, 0);
      lv_obj_set_style_border_color(card, col(sp->placed ? 0x2F5A4E : C_LINE), 0);
      lv_obj_set_style_radius(card, 10, 0);
      lv_obj_set_style_pad_all(card, 0, 0);
      lv_obj_set_style_shadow_width(card, 0, 0);
      lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);
      makeDot(card, 8, 10, 12, parseHex6(sp->color_hex));
      char tline[112];
      snprintf(tline, sizeof(tline), "#%d  %s", sp->id, spoolTitle(*sp).c_str());
      lv_obj_t *tl = addLabel(card, tline, 26, 6, 174, &lv_font_montserrat_14, C_TEXT);
      setDots(tl);
      lv_obj_t *sl = addLabel(card, spoolSub(*sp).c_str(), 26, 22, 174, &lv_font_montserrat_12,
                              C_MUTED);
      setDots(sl);
      char loc[96];
      if (sp->placed) {
        snprintf(loc, sizeof(loc), "%s  R%d/C%d", sp->shelf.c_str(), sp->row, sp->col);
      } else {
        strlcpy(loc, "Kein Platz im Regal", sizeof(loc));
      }
      lv_obj_t *ll = addLabel(card, loc, 26, 38, 174, &lv_font_montserrat_12,
                              sp->placed ? 0x8FE3C7 : C_MUTED2);
      setDots(ll);
    }
  }
}

// ---- Status page -----------------------------------------------------------
void addInfoRow(lv_obj_t *parent, int y, const char *label, const char *value,
                uint32_t valueColor = C_TEXT) {
  addLabel(parent, label, 16, y + 2, 118, &lv_font_montserrat_12, C_MUTED);
  lv_obj_t *v = addLabel(parent, value, 136, y, 232, &lv_font_montserrat_14, valueColor);
  setDots(v);
}

void buildStatusPage() {
  lv_obj_t *page = s_pages[1];
  lv_obj_clean(page);
  InventorySnapshot snap = inventorySnapshot();
  bool sta = WiFi.status() == WL_CONNECTED;
  bool apMode = (WiFi.getMode() & WIFI_AP) && WiFi.softAPIP() != IPAddress(0, 0, 0, 0);

  const char *bState = "Noch nicht geladen";
  uint32_t bColor = C_MUTED;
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

  lv_obj_t *left = makeBox(page, 12, 10, 380, 368, C_PANEL, 14, 1, C_LINE);
  addLabel(left, "BAMBUDDY & BESTAND", 16, 14, 330, &lv_font_montserrat_12, C_ACCENT);
  addLabel(left, "Status", 16, 30, 330, &lv_font_montserrat_24, C_TEXT);
  int y = 68;
  const int step = 28;
  addInfoRow(left, y, "Bambuddy", bState, bColor);
  y += step;
  if (!snap.error.empty()) addInfoRow(left, y, "Fehler", snap.error.c_str(), C_RED);
  else addInfoRow(left, y, "Bambuddy-URL", settings.bambuddy_url[0] ? settings.bambuddy_url : "-", C_MUTED);
  y += step;
  char buf[160];
  int placed = 0;
  for (const auto &sp : snap.spools) if (sp.placed) placed++;
  if (snap.loaded) snprintf(buf, sizeof(buf), "%u Spulen | %d im Schrank",
                            (unsigned) snap.spools.size(), placed);
  else if (snap.loading) strlcpy(buf, "wird geladen...", sizeof(buf));
  else strlcpy(buf, "-", sizeof(buf));
  addInfoRow(left, y, "Bestand", buf);
  y += step;
  addInfoRow(left, y, "Aktualisiert", formatAge(snap).c_str(), C_MUTED);
  y += step;
  if (snap.search_active) {
    snprintf(buf, sizeof(buf), "\"%s\" - %u Treffer", snap.query.c_str(),
             (unsigned) snap.matched_ids.size());
  } else {
    strlcpy(buf, "inaktiv", sizeof(buf));
  }
  addInfoRow(left, y, "Suche", buf, snap.search_active ? C_ACCENT : C_MUTED);
  y += step;
  if (sta) strlcpy(buf, WiFi.localIP().toString().c_str(), sizeof(buf));
  else if (apMode) snprintf(buf, sizeof(buf), "%s (Hotspot)", WiFi.softAPIP().toString().c_str());
  else strlcpy(buf, "-", sizeof(buf));
  addInfoRow(left, y, "IP-Adresse", buf);
  y += step;
  snprintf(buf, sizeof(buf), "%s.local", settings.hostname);
  addInfoRow(left, y, "Hostname", buf);
  y += step;
  addInfoRow(left, y, "Laufzeit", formatUptime().c_str(), C_MUTED);

  makeButton(left, "Bestand aktualisieren", 16, 318, 348, 36, true, refreshClickCb, nullptr, 14);

  lv_obj_t *right = makeBox(page, 404, 10, 384, 368, C_PANEL, 14, 1, C_LINE);
  addLabel(right, "LED-BAND", 16, 14, 340, &lv_font_montserrat_12, C_ACCENT);
  addLabel(right, "Markierung", 16, 30, 340, &lv_font_montserrat_24, C_TEXT);
  y = 68;
  snprintf(buf, sizeof(buf), "%u %%", (unsigned) settings.brightness);
  addInfoRow(right, y, "Helligkeit", buf);
  y += step;
  addInfoRow(right, y, "Farbe", settings.highlight_color, buddyParseHexColor(settings.highlight_color, 0x00E676));
  y += step;
  addInfoRow(right, y, "Puls", settings.pulse ? "an" : "aus", settings.pulse ? C_ACCENT : C_MUTED);
  y += step;
  if (settings.status_led_enabled) snprintf(buf, sizeof(buf), "an (GPIO %d) - extern", settings.status_led_pin);
  else snprintf(buf, sizeof(buf), "aus (GPIO %d)", settings.status_led_pin);
  addInfoRow(right, y, "Status-LED", buf, settings.status_led_enabled ? C_ACCENT : C_MUTED);

  makeBox(right, 16, 188, 352, 1, C_LINE, 0, 0, C_LINE);
  addLabel(right, "REGALE", 16, 196, 340, &lv_font_montserrat_12, C_ACCENT);
  int ry = 216;
  for (int i = 0; i < BUDDYSEARCH_MAX_SHELVES; i++) {
    const ShelfConfig &sh = settings.shelves[i];
    if (!sh.enabled) continue;
    int hits = 0;
    if (snap.search_active) {
      for (const auto &sp : snap.spools) {
        if (sp.placed && sameName(sp.shelf, sh.name) && isMatched(snap, sp.id)) hits++;
      }
    }
    makeDot(right, 16, ry + 5, 8, buddyParseHexColor(settings.highlight_color, 0x00E676));
    lv_obj_t *nl = addLabel(right, sh.name, 30, ry, 112, &lv_font_montserrat_14, C_TEXT);
    setDots(nl);
    if (snap.search_active) {
      snprintf(buf, sizeof(buf), "GPIO %d | %d LEDs | %d Treffer", sh.led_pin,
               buddyLedsPerShelf(), hits);
    } else {
      snprintf(buf, sizeof(buf), "GPIO %d | %d LEDs", sh.led_pin, buddyLedsPerShelf());
    }
    lv_obj_t *il = addLabel(right, buf, 140, ry + 2, 228, &lv_font_montserrat_12,
                            hits > 0 && snap.search_active ? C_ACCENT : C_MUTED,
                            LV_TEXT_ALIGN_RIGHT);
    setDots(il);
    ry += 28;
  }
  snprintf(buf, sizeof(buf), "Konfiguration ueber Weboberflaeche:\nhttp://%s.local", settings.hostname);
  lv_obj_t *hint = addLabel(right, buf, 16, 326, 352, &lv_font_montserrat_12, C_MUTED2);
  setWrap(hint);
}

// ---- Network page ----------------------------------------------------------
void buildNetworkPage() {
  lv_obj_t *page = s_pages[2];
  lv_obj_clean(page);
  InventorySnapshot snap = inventorySnapshot();
  bool sta = WiFi.status() == WL_CONNECTED;
  bool apMode = (WiFi.getMode() & WIFI_AP) && WiFi.softAPIP() != IPAddress(0, 0, 0, 0);
  char buf[192];

  lv_obj_t *left = makeBox(page, 12, 10, 380, 368, C_PANEL, 14, 1, C_LINE);
  addLabel(left, "NETZWERK", 16, 14, 330, &lv_font_montserrat_12, C_ACCENT);
  addLabel(left, "Verbindung", 16, 30, 330, &lv_font_montserrat_24, C_TEXT);
  int y = 68;
  const int step = 28;
  const char *mode = (sta && apMode) ? "WLAN + Hotspot" : sta ? "WLAN verbunden" : apMode ? "Hotspot-Modus" : "offline";
  addInfoRow(left, y, "Modus", mode, sta ? C_ACCENT : (apMode ? C_AMBER : C_RED));
  y += step;
  addInfoRow(left, y, "WLAN-SSID", sta ? WiFi.SSID().c_str() : (settings.wifi_ssid[0] ? settings.wifi_ssid : "-"));
  y += step;
  addInfoRow(left, y, "IP-Adresse", sta ? WiFi.localIP().toString().c_str() : "-");
  y += step;
  if (sta) snprintf(buf, sizeof(buf), "%d dBm", (int) WiFi.RSSI());
  else strlcpy(buf, "-", sizeof(buf));
  addInfoRow(left, y, "Signal", buf);
  y += step;
  snprintf(buf, sizeof(buf), "%s.local", settings.hostname);
  addInfoRow(left, y, "Hostname", buf);
  y += step;
  snprintf(buf, sizeof(buf), "http://%s.local/", settings.hostname);
  addInfoRow(left, y, "Web-UI", buf, C_ACCENT);
  y += step;
  addInfoRow(left, y, "Bambuddy", snap.configured ? settings.bambuddy_url : "nicht konfiguriert",
             snap.configured ? C_TEXT : C_AMBER);
  y += step;
  if (snap.loaded) snprintf(buf, sizeof(buf), "%u Spulen", (unsigned) snap.spools.size());
  else strlcpy(buf, "-", sizeof(buf));
  addInfoRow(left, y, "Bestand", buf);
  lv_obj_t *lhint = addLabel(left, "WLAN, Bambuddy, Regale und LEDs werden in der Weboberflaeche unter Einstellungen konfiguriert.",
                             16, 306, 348, &lv_font_montserrat_12, C_MUTED2);
  setWrap(lhint);

  lv_obj_t *right = makeBox(page, 404, 10, 384, 368, C_PANEL, 14, 1, C_LINE);
  addLabel(right, "HOTSPOT & WEB", 16, 14, 340, &lv_font_montserrat_12, C_ACCENT);
  addLabel(right, "Zugang", 16, 30, 340, &lv_font_montserrat_24, C_TEXT);
  y = 68;
  addInfoRow(right, y, "Hotspot-Name", settings.ap_ssid, apMode ? C_ACCENT : C_MUTED);
  y += step;
  snprintf(buf, sizeof(buf), "%s.local", settings.hostname);
  addInfoRow(right, y, "mDNS", buf);
  y += step;
  addInfoRow(right, y, "Hotspot-IP", apMode ? WiFi.softAPIP().toString().c_str() : "-",
             apMode ? C_ACCENT : C_MUTED);
  y += step;
  addInfoRow(right, y, "Hotspot-Status", apMode ? "aktiv" : "inaktiv", apMode ? C_ACCENT : C_MUTED);
  y += step;
  if (apMode) snprintf(buf, sizeof(buf), "%d verbunden", (int) WiFi.softAPgetStationNum());
  else strlcpy(buf, "-", sizeof(buf));
  addInfoRow(right, y, "Clients", buf);
  y += step;
  addInfoRow(right, y, "Hotspot-Passwort", apMode ? settings.ap_password : "-", C_MUTED);
  y += step;
  addInfoRow(right, y, "Web-UI", "Port 80 (HTTP)", C_MUTED);

  if (apMode) {
    snprintf(buf, sizeof(buf),
             "Mit dem Hotspot verbinden und http://%s im Browser oeffnen. Dort WLAN, Bambuddy und LED-Band einrichten.",
             WiFi.softAPIP().toString().c_str());
  } else {
    snprintf(buf, sizeof(buf),
             "Weboberflaeche im Heimnetz unter http://%s.local oder http://%s erreichbar.",
             settings.hostname, sta ? WiFi.localIP().toString().c_str() : "IP");
  }
  lv_obj_t *rhint = addLabel(right, buf, 16, 312, 352, &lv_font_montserrat_12, C_MUTED2);
  setWrap(rhint);
}

// ---- Page management -------------------------------------------------------
void rebuildPage(int tab) {
  if (tab < 0 || tab > 2) return;
  s_pageDirty[tab] = false;
  s_pageVersion[tab] = s_dataVersion;
  if (tab == 0) buildSearchPage();
  else if (tab == 1) buildStatusPage();
  else buildNetworkPage();
}

void showTab(int tab) {
  if (tab < 0 || tab > 2) return;
  s_activeTab = tab;
  for (int i = 0; i < 3; i++) {
    if (!s_pages[i]) continue;
    if (i == tab) lv_obj_remove_flag(s_pages[i], LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(s_pages[i], LV_OBJ_FLAG_HIDDEN);
    if (s_navLabels[i]) {
      lv_obj_set_style_text_color(s_navLabels[i], col(i == tab ? C_ACCENT : C_MUTED), 0);
    }
    if (s_navIndicators[i]) {
      if (i == tab) lv_obj_remove_flag(s_navIndicators[i], LV_OBJ_FLAG_HIDDEN);
      else lv_obj_add_flag(s_navIndicators[i], LV_OBJ_FLAG_HIDDEN);
    }
  }
  if (s_pageDirty[tab] || s_pageVersion[tab] != s_dataVersion) rebuildPage(tab);
  s_lastStatusTickMs = millis();
}

// ---- Modal / search input --------------------------------------------------
void modalOpen() {
  if (!s_modal || !s_searchTa) return;
  InventorySnapshot snap = inventorySnapshot();
  lv_textarea_set_text(s_searchTa, snap.query.c_str());
  s_modalOpen = true;
  lv_obj_remove_flag(s_modal, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(s_modal);
  if (s_keyboard) {
    lv_keyboard_set_mode(s_keyboard, LV_KEYBOARD_MODE_TEXT_LOWER);
    lv_keyboard_set_textarea(s_keyboard, s_searchTa);
  }
  lv_obj_add_state(s_searchTa, LV_STATE_FOCUSED);
  refreshModalHint(snap);
}

void modalClose() {
  if (!s_modal) return;
  s_modalOpen = false;
  lv_obj_add_flag(s_modal, LV_OBJ_FLAG_HIDDEN);
  if (s_keyboard) lv_keyboard_set_textarea(s_keyboard, nullptr);
  if (s_searchTa) lv_obj_remove_state(s_searchTa, LV_STATE_FOCUSED);
}

void refreshModalHint(const InventorySnapshot &snap) {
  if (!s_modalHint) return;
  char buf[160];
  if (snap.query.empty()) {
    strlcpy(buf, "Tippe einen Suchbegriff - Treffer leuchten am LED-Band und im Schrankraster.",
            sizeof(buf));
    lv_obj_set_style_text_color(s_modalHint, col(C_MUTED), 0);
  } else {
    int placed = 0;
    for (const auto &sp : snap.spools) {
      if (sp.placed && isMatched(snap, sp.id)) placed++;
    }
    snprintf(buf, sizeof(buf), "%u Treffer | %d im Schrank markiert - mehrere Begriffe kombinieren mit Leerzeichen",
             (unsigned) snap.matched_ids.size(), placed);
    lv_obj_set_style_text_color(s_modalHint,
                                col(snap.matched_ids.empty() ? C_AMBER : C_ACCENT), 0);
  }
  lv_label_set_text(s_modalHint, buf);
}

// ---- State polling ---------------------------------------------------------
void pollState() {
  InventorySnapshot snap = inventorySnapshot();

  uint32_t h = 2166136261u;
  auto mix = [&](uint32_t v) {
    h ^= v;
    h *= 16777619u;
  };
  auto mixStr = [&](const std::string &s) {
    for (unsigned char c : s) mix(c);
    mix(0x1E);
  };
  mix(hashSettings());
  mix(snap.generation);
  mix(snap.search_generation);
  mix(snap.loading ? 1 : 0);
  mix(snap.loaded ? 1 : 0);
  mix(snap.configured ? 1 : 0);
  mix(snap.search_active ? 1 : 0);
  mix((uint32_t) snap.spools.size());
  mix((uint32_t) snap.matched_ids.size());
  mixStr(snap.error);
  mixStr(snap.query);

  bool sta = WiFi.status() == WL_CONNECTED;
  bool apMode = (WiFi.getMode() & WIFI_AP) && WiFi.softAPIP() != IPAddress(0, 0, 0, 0);
  mix(sta ? 1 : 0);
  mix(apMode ? 1 : 0);
  mix(WiFi.getMode());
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
  updateHeader(snap);
  if (s_modalOpen) refreshModalHint(snap);
}

}  // namespace

// ---- Public API ------------------------------------------------------------
void uiBegin() {
  lv_obj_t *scr = lv_scr_act();
  lv_obj_clean(scr);
  lv_obj_set_style_bg_color(scr, col(C_BG), 0);
  lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(scr, 0, 0);
  lv_obj_set_style_pad_all(scr, 0, 0);

  // Header
  lv_obj_t *hdr = makeBox(scr, 0, 0, SCR_W, HDR_H, C_BAR, 0, 0, C_LINE);
  makeBox(hdr, 0, HDR_H - 1, SCR_W, 1, C_LINE, 0, 0, C_LINE);
  addLabel(hdr, "BambuTagger", 16, 10, 140, &lv_font_montserrat_20, C_TEXT);
  addLabel(hdr, "BUDDYSEARCH", 148, 16, 140, &lv_font_montserrat_12, C_ACCENT);
  s_hdrDot = makeDot(hdr, 334, 19, 8, C_ACCENT);
  s_hdrNet = addLabel(hdr, "", 348, 15, 246, &lv_font_montserrat_12, C_MUTED);
  setDots(s_hdrNet);
  s_hdrSum = addLabel(hdr, "", 600, 15, 184, &lv_font_montserrat_12, C_MUTED,
                      LV_TEXT_ALIGN_RIGHT);
  setDots(s_hdrSum);

  // Content pages
  lv_obj_t *content = makeBase(scr, 0, HDR_H, SCR_W, CONTENT_H);
  for (int i = 0; i < 3; i++) {
    s_pages[i] = makeBase(content, 0, 0, SCR_W, CONTENT_H);
    lv_obj_add_flag(s_pages[i], LV_OBJ_FLAG_HIDDEN);
  }

  // Bottom navigation
  lv_obj_t *nav = makeBox(scr, 0, NAV_Y, SCR_W, NAV_H, C_BAR, 0, 0, C_LINE);
  makeBox(nav, 0, 0, SCR_W, 1, C_LINE, 0, 0, C_LINE);
  const char *titles[3] = {"Suche", "Status", "Netzwerk"};
  const int btnW[3] = {266, 267, 267};
  int bx = 0;
  for (int i = 0; i < 3; i++) {
    lv_obj_t *btn = makeBox(nav, bx, 1, btnW[i], NAV_H - 1, C_BAR, 0, 0, C_LINE);
    lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(btn, navClickCb, LV_EVENT_CLICKED, (void*) (intptr_t) (i + 1));
    s_navIndicators[i] = makeBox(btn, (btnW[i] - 36) / 2, 0, 36, 3, C_ACCENT, 1, 0, C_ACCENT);
    lv_obj_add_flag(s_navIndicators[i], LV_OBJ_FLAG_HIDDEN);
    s_navLabels[i] = lv_label_create(btn);
    lv_label_set_text(s_navLabels[i], titles[i]);
    lv_obj_set_style_text_font(s_navLabels[i], &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_navLabels[i], col(C_MUTED), 0);
    lv_obj_center(s_navLabels[i]);
    bx += btnW[i];
  }

  // Search modal (full-screen overlay, created last so it sits on top)
  s_modal = makeBox(scr, 0, 0, SCR_W, SCR_H, C_BG, 0, 0, C_BG);
  lv_obj_t *mbar = makeBox(s_modal, 0, 0, SCR_W, HDR_H, C_BAR, 0, 0, C_LINE);
  makeBox(mbar, 0, HDR_H - 1, SCR_W, 1, C_LINE, 0, 0, C_LINE);
  addLabel(mbar, "SPULENSUCHE", 16, 15, 400, &lv_font_montserrat_14, C_ACCENT);
  makeButton(s_modal, "Fertig", 700, 7, 84, 32, true, modalCloseCb, nullptr, 14);

  s_searchTa = lv_textarea_create(s_modal);
  lv_obj_set_pos(s_searchTa, 16, 58);
  lv_obj_set_size(s_searchTa, 656, 48);
  lv_textarea_set_one_line(s_searchTa, true);
  lv_textarea_set_max_length(s_searchTa, 64);
  lv_textarea_set_placeholder_text(s_searchTa, "Material, Marke, Farbe, #ID oder Ort...");
  lv_obj_set_style_bg_color(s_searchTa, col(C_PANEL), 0);
  lv_obj_set_style_bg_opa(s_searchTa, LV_OPA_COVER, 0);
  lv_obj_set_style_text_font(s_searchTa, &lv_font_montserrat_16, 0);
  lv_obj_set_style_text_color(s_searchTa, col(C_TEXT), 0);
  lv_obj_set_style_text_color(s_searchTa, col(C_MUTED), LV_PART_TEXTAREA_PLACEHOLDER);
  lv_obj_set_style_radius(s_searchTa, 12, 0);
  lv_obj_set_style_border_width(s_searchTa, 1, 0);
  lv_obj_set_style_border_color(s_searchTa, col(C_LINE), 0);
  lv_obj_set_style_border_color(s_searchTa, col(C_ACCENT), LV_STATE_FOCUSED);
  lv_obj_set_style_pad_hor(s_searchTa, 12, 0);
  lv_obj_set_style_pad_ver(s_searchTa, 8, 0);
  lv_obj_add_event_cb(s_searchTa, searchTaCb, LV_EVENT_ALL, nullptr);

  makeButton(s_modal, "Leeren", 684, 58, 100, 48, false, modalClearCb, nullptr, 14);
  s_modalHint = addLabel(s_modal, "", 16, 114, 768, &lv_font_montserrat_12, C_MUTED);
  setDots(s_modalHint);
  addLabel(s_modal, "Mehrere Begriffe werden kombiniert (UND), z. B. PLA Sunlu oder Row 4 Col 1.",
           16, 146, 768, &lv_font_montserrat_12, C_MUTED2);

  s_keyboard = lv_keyboard_create(s_modal);
  lv_obj_set_pos(s_keyboard, 0, 226);
  lv_obj_set_size(s_keyboard, SCR_W, SCR_H - 226);
  lv_keyboard_set_mode(s_keyboard, LV_KEYBOARD_MODE_TEXT_LOWER);
  lv_keyboard_set_textarea(s_keyboard, s_searchTa);
  lv_obj_set_style_bg_color(s_keyboard, col(C_PANEL), 0);
  lv_obj_set_style_bg_opa(s_keyboard, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(s_keyboard, 0, 0);
  lv_obj_set_style_radius(s_keyboard, 0, 0);
  lv_obj_set_style_pad_all(s_keyboard, 4, 0);
  lv_obj_set_style_pad_row(s_keyboard, 4, 0);
  lv_obj_add_flag(s_modal, LV_OBJ_FLAG_HIDDEN);

  s_activeTab = 0;
  s_modalOpen = false;
  s_selectedShelf[0] = '\0';
  s_dataVersion = 1;
  s_lastSig = 0;
  s_pageDirty[0] = s_pageDirty[1] = s_pageDirty[2] = true;
  s_pageVersion[0] = s_pageVersion[1] = s_pageVersion[2] = 0;
  s_lastTickMs = millis();
  s_lastPollMs = 0;
  s_lastStatusTickMs = millis();

  pollState();
  showTab(0);
}

void uiLoop() {
  uint32_t now = millis();
  lv_tick_inc(now - s_lastTickMs);
  s_lastTickMs = now;

  if (s_lastPollMs == 0 || (uint32_t) (now - s_lastPollMs) >= 120) {
    s_lastPollMs = now;
    pollState();
    if (s_activeTab != 0 && (uint32_t) (now - s_lastStatusTickMs) >= 5000) {
      s_lastStatusTickMs = now;
      s_dataVersion++;  // refresh uptime, age and RSSI on status/network pages
    }
  }

  if (s_pageDirty[s_activeTab] || s_pageVersion[s_activeTab] != s_dataVersion) {
    rebuildPage(s_activeTab);
  }

  lv_timer_handler();
  delay(5);
}
