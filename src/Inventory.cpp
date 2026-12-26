#include "Inventory.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <ctype.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <stdio.h>
#include <string.h>

#include "Settings.h"
#include "logbuf.h"

namespace {

SemaphoreHandle_t s_mutex = nullptr;
SemaphoreHandle_t s_fetchMutex = nullptr;
volatile bool s_refreshRequested = false;
std::vector<SpoolItem> s_spools;
bool s_loaded = false;
bool s_loading = false;
std::string s_error;
uint32_t s_generation = 0;
uint32_t s_updated_ms = 0;
std::string s_query;
bool s_explicit_search = false;
std::vector<int> s_explicit_ids;
uint32_t s_search_generation = 0;
std::vector<int> s_matched;

std::string trim(const std::string &s) {
  size_t a = 0, b = s.size();
  while (a < b && (isspace((unsigned char) s[a]))) a++;
  while (b > a && (isspace((unsigned char) s[b - 1]))) b--;
  return s.substr(a, b - a);
}

std::string lower(std::string s) {
  for (char &c : s) c = (char) tolower((unsigned char) c);
  return s;
}

void parseLocationInto(SpoolItem &sp) {
  sp.shelf.clear();
  sp.row = 0;
  sp.col = 0;
  sp.placed = false;
  std::string shelf;
  int row = 0, col = 0;
  if (!parseSpoolLocation(sp.location, shelf, row, col)) return;
  int shelfIdx = buddyFindShelfByName(shelf.c_str());
  if (shelfIdx < 0) return;
  const ShelfConfig &sh = settings.shelves[shelfIdx];
  if (row < 1 || row > sh.rows || col < 1 || col > sh.cols) return;
  sp.shelf = sh.name;
  sp.row = row;
  sp.col = col;
  sp.placed = true;
}

std::vector<std::string> splitTokens(const std::string &query) {
  std::vector<std::string> out;
  std::string cur;
  for (char c : lower(query)) {
    if (isspace((unsigned char) c)) {
      if (!cur.empty()) {
        out.push_back(cur);
        cur.clear();
      }
    } else {
      cur += c;
    }
  }
  if (!cur.empty()) out.push_back(cur);
  return out;
}

std::string spoolHaystack(const SpoolItem &sp) {
  std::string h;
  h.reserve(160);
  h += "#" + std::to_string(sp.id) + " ";
  h += std::to_string(sp.id) + " ";
  h += sp.material + " " + sp.subtype + " " + sp.brand + " " + sp.color_name + " " +
       sp.color_hex + " " + sp.location + " " + sp.shelf + " ";
  if (sp.placed) {
    h += "row " + std::to_string(sp.row) + " col " + std::to_string(sp.col) + " ";
  }
  return lower(h);
}

std::vector<int> computeMatches(const std::vector<SpoolItem> &spools, const std::string &query) {
  std::vector<int> ids;
  std::string q = trim(query);
  if (q.empty()) return ids;

  auto parseSmallInt = [](const std::string &s, int &out) -> bool {
    if (s.empty() || s.size() > 3) return false;
    int v = 0;
    for (char c : s) {
      if (!isdigit((unsigned char) c)) return false;
      v = v * 10 + (c - '0');
    }
    if (v <= 0) return false;
    out = v;
    return true;
  };

  // Extract "Row N" / "Col M" position filters so that a query such as
  // "Billy-01 Row 4 Col 1" does not match every spool just because "1"
  // appears in the shelf name "Billy-01".
  std::vector<std::string> tokens = splitTokens(q);
  std::vector<std::string> general;
  int reqRow = 0, reqCol = 0;
  for (size_t i = 0; i < tokens.size(); i++) {
    const std::string &t = tokens[i];
    int n = 0;
    if (t == "row" || t == "zeile") {
      if (i + 1 < tokens.size() && parseSmallInt(tokens[i + 1], n)) {
        reqRow = n;
        i++;
      } else {
        general.push_back(t);
      }
      continue;
    }
    if (t == "col" || t == "column" || t == "spalte") {
      if (i + 1 < tokens.size() && parseSmallInt(tokens[i + 1], n)) {
        reqCol = n;
        i++;
      } else {
        general.push_back(t);
      }
      continue;
    }
    if (t.size() > 3 && t.compare(0, 3, "row") == 0 && parseSmallInt(t.substr(3), n)) {
      reqRow = n;
      continue;
    }
    if (t.size() > 3 && t.compare(0, 3, "col") == 0 && parseSmallInt(t.substr(3), n)) {
      reqCol = n;
      continue;
    }
    general.push_back(t);
  }

  for (const auto &sp : spools) {
    if (reqRow > 0 && (!sp.placed || sp.row != reqRow)) continue;
    if (reqCol > 0 && (!sp.placed || sp.col != reqCol)) continue;
    std::string hay = spoolHaystack(sp);
    bool all = true;
    for (const auto &tok : general) {
      if (hay.find(tok) == std::string::npos) {
        all = false;
        break;
      }
    }
    if (all) ids.push_back(sp.id);
  }
  return ids;
}

// Explicit ID list pushed by SpoolBuddy: only spools that exist in the loaded
// inventory AND are placed on this device's configured shelves count as local
// matches. Spools on other BuddySearch cabinets are ignored here.
std::vector<int> computeExplicitMatches(const std::vector<SpoolItem> &spools,
                                        const std::vector<int> &ids) {
  std::vector<int> out;
  for (int id : ids) {
    if (id <= 0) continue;
    bool dup = false;
    for (int mid : out) {
      if (mid == id) {
        dup = true;
        break;
      }
    }
    if (dup) continue;
    for (const auto &sp : spools) {
      if (sp.id != id) continue;
      if (sp.placed) out.push_back(id);
      break;
    }
  }
  return out;
}

// Recompute s_matched for the active search mode. Must be called with s_mutex
// held. Explicit SpoolBuddy searches persist across inventory refreshes and
// layout changes instead of being replaced by a text match on s_query.
void recomputeMatchesLocked() {
  if (s_explicit_search) {
    s_matched = computeExplicitMatches(s_spools, s_explicit_ids);
  } else {
    s_matched = computeMatches(s_spools, s_query);
  }
}

}  // namespace

namespace {

enum LocationTokenType : uint8_t { LOC_LIT, LOC_SHELF, LOC_ROW, LOC_COL };

struct LocationToken {
  LocationTokenType type;
  std::string lit;
};

// Compiles "{shelf} Row {row} Col {col}" (or any custom order/literals) into
// tokens. Requires {shelf}, {row} and {col} exactly once each.
bool compileLocationFormat(const char *fmt, std::vector<LocationToken> &out) {
  out.clear();
  if (!fmt || !fmt[0]) return false;
  std::string lit;
  int shelf = 0, row = 0, col = 0;
  for (size_t i = 0; fmt[i];) {
    char c = fmt[i];
    if (c == '{') {
      size_t end = i + 1;
      while (fmt[end] && fmt[end] != '}') end++;
      if (!fmt[end]) return false;
      size_t tl = end - i - 1;
      const char *t = fmt + i + 1;
      LocationTokenType type;
      if (tl == 5 && strncmp(t, "shelf", 5) == 0) {
        type = LOC_SHELF;
        shelf++;
      } else if (tl == 3 && strncmp(t, "row", 3) == 0) {
        type = LOC_ROW;
        row++;
      } else if (tl == 3 && strncmp(t, "col", 3) == 0) {
        type = LOC_COL;
        col++;
      } else {
        return false;
      }
      if (!lit.empty()) {
        out.push_back({LOC_LIT, lit});
        lit.clear();
      }
      out.push_back({type, ""});
      i = end + 1;
    } else if (c == '}') {
      return false;
    } else {
      lit += c;
      i++;
    }
  }
  if (!lit.empty()) out.push_back({LOC_LIT, lit});
  return shelf == 1 && row == 1 && col == 1;
}

// Literals match case-insensitively; whitespace in the template matches zero
// or more whitespace characters in the location string. Keeps the default
// tolerant of "Row4", "row 4" and extra spaces.
bool matchLocationLiteral(const std::string &lit, const std::string &in, size_t &pos) {
  size_t p = pos;
  for (size_t i = 0; i < lit.size();) {
    unsigned char c = (unsigned char) lit[i];
    if (isspace(c)) {
      while (i < lit.size() && isspace((unsigned char) lit[i])) i++;
      while (p < in.size() && isspace((unsigned char) in[p])) p++;
    } else {
      if (p >= in.size() || tolower((unsigned char) in[p]) != tolower(c)) return false;
      p++;
      i++;
    }
  }
  pos = p;
  return true;
}

bool matchLocationTokens(const std::vector<LocationToken> &tokens, size_t ti,
                         const std::string &in, size_t pos, std::string &shelf, int &row,
                         int &col) {
  if (ti >= tokens.size()) {
    while (pos < in.size() && isspace((unsigned char) in[pos])) pos++;
    return pos == in.size();
  }
  const LocationToken &tok = tokens[ti];
  if (tok.type == LOC_LIT) {
    size_t p = pos;
    if (!matchLocationLiteral(tok.lit, in, p)) return false;
    return matchLocationTokens(tokens, ti + 1, in, p, shelf, row, col);
  }
  if (tok.type == LOC_SHELF) {
    size_t start = pos;
    while (start < in.size() && isspace((unsigned char) in[start])) start++;
    for (size_t end = start + 1; end <= in.size(); end++) {
      std::string cand = trim(in.substr(start, end - start));
      if (cand.empty()) continue;
      std::string s = shelf;
      int r = row, c = col;
      if (matchLocationTokens(tokens, ti + 1, in, end, s, r, c)) {
        shelf = cand;
        row = r;
        col = c;
        return true;
      }
    }
    return false;
  }
  // {row} / {col}: 1-3 decimal digits, value 1..999 (1-based like Bambuddy).
  size_t p = pos;
  while (p < in.size() && isspace((unsigned char) in[p])) p++;
  int val = 0;
  for (int digits = 0; digits < 3 && p < in.size() && isdigit((unsigned char) in[p]); digits++) {
    val = val * 10 + (in[p] - '0');
    p++;
    if (val <= 0) continue;
    std::string s = shelf;
    int r = row, c = col;
    if (tok.type == LOC_ROW) r = val;
    else c = val;
    if (matchLocationTokens(tokens, ti + 1, in, p, s, r, c)) {
      shelf = s;
      row = r;
      col = c;
      return true;
    }
  }
  return false;
}

}  // namespace

bool parseSpoolLocation(const std::string &location, std::string &shelf, int &row, int &col) {
  shelf.clear();
  row = 0;
  col = 0;
  std::string raw = trim(location);
  if (raw.empty()) return false;
  const char *fmt = settings.location_format[0] ? settings.location_format
                                                : BUDDYSEARCH_DEFAULT_LOCATION_FORMAT;
  std::vector<LocationToken> tokens;
  if (!compileLocationFormat(fmt, tokens)) {
    tokens.clear();
    if (!compileLocationFormat(BUDDYSEARCH_DEFAULT_LOCATION_FORMAT, tokens)) return false;
  }
  std::string outShelf;
  int outRow = 0, outCol = 0;
  if (!matchLocationTokens(tokens, 0, raw, 0, outShelf, outRow, outCol)) return false;
  if (outShelf.empty() || outRow <= 0 || outCol <= 0) return false;
  shelf = outShelf;
  row = outRow;
  col = outCol;
  return true;
}

int cellFirstLed(int row, int col, int rows, int cols, int pixelsPerSpool) {
  (void) rows;
  if (row < 1 || col < 1 || col > cols || pixelsPerSpool < 1) return -1;
  int r = row - 1;
  int c = col - 1;
  int colOrder = (r % 2 == 0) ? c : (cols - 1 - c);
  int cellOrder = r * cols + colOrder;
  return cellOrder * pixelsPerSpool;
}

void inventoryBegin() {
  if (!s_mutex) s_mutex = xSemaphoreCreateMutex();
  if (!s_fetchMutex) s_fetchMutex = xSemaphoreCreateMutex();
}

void inventoryRequestRefresh() { s_refreshRequested = true; }

// Re-evaluates the stored spool locations against the current shelf layout
// (enabled flags, names, rows/cols) without contacting Bambuddy again.
void inventoryReapplyLayout() {
  if (!s_mutex) inventoryBegin();
  if (!s_mutex) return;
  bool changed = false;
  int placed = 0;
  xSemaphoreTake(s_mutex, portMAX_DELAY);
  for (auto &sp : s_spools) {
    std::string oldShelf = sp.shelf;
    int oldRow = sp.row;
    int oldCol = sp.col;
    bool oldPlaced = sp.placed;
    parseLocationInto(sp);
    if (sp.placed) placed++;
    if (oldShelf != sp.shelf || oldRow != sp.row || oldCol != sp.col || oldPlaced != sp.placed) {
      changed = true;
    }
  }
  if (changed) {
    s_generation++;
    recomputeMatchesLocked();
  }
  xSemaphoreGive(s_mutex);
  if (changed) LOG_I("Regal-Layout auf Bestand angewendet (%d platziert)", placed);
}

bool inventoryConsumeRefreshRequest() {
  if (!s_refreshRequested) return false;
  s_refreshRequested = false;
  return true;
}

bool inventoryConfigured() {
  return strlen(settings.bambuddy_url) > 0 && strlen(settings.bambuddy_api_key) > 0;
}

int inventoryLedCount() {
  int n = 0;
  for (int i = 0; i < BUDDYSEARCH_MAX_SHELVES; i++) {
    if (settings.shelves[i].enabled) n += buddyLedsPerShelf(settings.shelves[i]);
  }
  return n;
}

void inventoryFetch() {
  if (!s_mutex) inventoryBegin();
  if (!inventoryConfigured()) {
    if (s_mutex && xSemaphoreTake(s_mutex, portMAX_DELAY) == pdTRUE) {
      s_loaded = false;
      s_loading = false;
      s_error = "Bambuddy-URL oder API-Key nicht konfiguriert";
      xSemaphoreGive(s_mutex);
    }
    return;
  }

  if (s_fetchMutex) xSemaphoreTake(s_fetchMutex, portMAX_DELAY);

  if (s_mutex && xSemaphoreTake(s_mutex, portMAX_DELAY) == pdTRUE) {
    s_loading = true;
    xSemaphoreGive(s_mutex);
  }

  String base = settings.bambuddy_url;
  while (base.endsWith("/")) base.remove(base.length() - 1);
  String url = base + "/api/v1/inventory/spools";

  HTTPClient http;
  std::vector<SpoolItem> parsed;
  std::string error;
  bool ok = false;
  DynamicJsonDocument doc(65536);
  doc.clear();

  http.setTimeout(8000);
  http.setConnectTimeout(4000);
  if (!http.begin(url)) {
    error = "HTTP-Client konnte nicht gestartet werden";
  } else {
    http.addHeader("X-API-Key", settings.bambuddy_api_key);
    http.addHeader("Accept", "application/json");
    int code = http.GET();
    if (code != HTTP_CODE_OK) {
      error = "Bambuddy antwortete mit HTTP " + std::to_string(code);
    } else {
      DeserializationError err = deserializeJson(doc, http.getStream());
      if (err) {
        error = std::string("JSON-Fehler: ") + err.c_str();
      } else if (!doc.is<JsonArray>()) {
        error = "Unerwartete Antwort von Bambuddy";
      } else {
        JsonArray arr = doc.as<JsonArray>();
        for (size_t i = 0; i < arr.size(); i++) {
          JsonObject obj = arr[i];
          SpoolItem sp;
          sp.id = obj["id"] | 0;
          if (sp.id <= 0) continue;
          sp.material = obj["material"] | "";
          sp.subtype = obj["subtype"] | "";
          sp.brand = obj["brand"] | "";
          sp.color_name = obj["color_name"] | "";
          const char *rgba = obj["rgba"] | "";
          if (rgba && strlen(rgba) >= 6) {
            char hex[7];
            for (int i = 0; i < 6; i++) hex[i] = (char) toupper((unsigned char) rgba[i]);
            hex[6] = '\0';
            sp.color_hex = hex;
          }
          const char *loc = obj["storage_location"];
          if (loc) sp.location = loc;
          parseLocationInto(sp);
          parsed.push_back(std::move(sp));
        }
        ok = true;
      }
    }
    http.end();
  }

  int loadedCount = (int) parsed.size();
  int matchedCount = 0;
  if (s_mutex && xSemaphoreTake(s_mutex, portMAX_DELAY) == pdTRUE) {
    s_loading = false;
    if (ok) {
      s_spools = std::move(parsed);
      s_loaded = true;
      s_error.clear();
      s_generation++;
      s_updated_ms = millis();
      recomputeMatchesLocked();
      matchedCount = (int) s_matched.size();
    } else {
      s_error = error.empty() ? "Bambuddy nicht erreichbar" : error;
    }
    xSemaphoreGive(s_mutex);
  }
  if (ok) {
    LOG_I("Bambuddy: %d Spulen geladen, %d markiert", loadedCount, matchedCount);
  } else {
    LOG_W("Bambuddy-Abruf fehlgeschlagen: %s", error.c_str());
  }
  if (s_fetchMutex) xSemaphoreGive(s_fetchMutex);
}

void inventorySetSearch(const std::string &query) {
  if (!s_mutex) inventoryBegin();
  if (!s_mutex) return;
  xSemaphoreTake(s_mutex, portMAX_DELAY);
  s_query = trim(query);
  s_explicit_search = false;
  s_explicit_ids.clear();
  s_search_generation++;
  recomputeMatchesLocked();
  uint32_t matchedCount = (uint32_t) s_matched.size();
  xSemaphoreGive(s_mutex);
  LOG_I("Suche '%s': %u Treffer", s_query.c_str(), (unsigned) matchedCount);
}

void inventorySetMatchedIds(const std::vector<int> &ids, const std::string &label) {
  if (!s_mutex) inventoryBegin();
  if (!s_mutex) return;
  xSemaphoreTake(s_mutex, portMAX_DELAY);
  s_query = trim(label);
  s_explicit_search = true;
  s_explicit_ids.clear();
  for (int id : ids) {
    if (id <= 0) continue;
    if (s_explicit_ids.size() >= 512) break;
    bool dup = false;
    for (int eid : s_explicit_ids) {
      if (eid == id) {
        dup = true;
        break;
      }
    }
    if (!dup) s_explicit_ids.push_back(id);
  }
  s_matched = computeExplicitMatches(s_spools, s_explicit_ids);
  if (s_query.empty() && !s_explicit_ids.empty()) s_query = "SpoolBuddy";
  s_search_generation++;
  uint32_t matchedCount = (uint32_t) s_matched.size();
  uint32_t totalCount = (uint32_t) s_explicit_ids.size();
  xSemaphoreGive(s_mutex);
  LOG_I("SpoolBuddy-Suche '%s': %u von %u IDs auf diesem Geraet markiert", s_query.c_str(),
        (unsigned) matchedCount, (unsigned) totalCount);
}

void inventoryClearSearch() {
  if (!s_mutex) inventoryBegin();
  if (!s_mutex) return;
  xSemaphoreTake(s_mutex, portMAX_DELAY);
  s_query.clear();
  s_explicit_search = false;
  s_explicit_ids.clear();
  s_search_generation++;
  s_matched.clear();
  xSemaphoreGive(s_mutex);
}

InventorySnapshot inventorySnapshot() {
  InventorySnapshot out;
  out.configured = inventoryConfigured();
  if (!s_mutex) inventoryBegin();
  if (!s_mutex) return out;
  xSemaphoreTake(s_mutex, portMAX_DELAY);
  out.loaded = s_loaded;
  out.loading = s_loading;
  out.error = s_error;
  out.generation = s_generation;
  out.updated_ms = s_updated_ms;
  out.spools = s_spools;
  out.query = s_query;
  out.search_active = !s_query.empty();
  out.search_generation = s_search_generation;
  out.matched_ids = s_matched;
  xSemaphoreGive(s_mutex);
  return out;
}
