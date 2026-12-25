#pragma once

#include <Arduino.h>
#include <stdint.h>
#include <string>
#include <vector>

struct SpoolItem {
  int id = 0;
  std::string material;
  std::string subtype;
  std::string brand;
  std::string color_name;
  std::string color_hex;  // RRGGBB
  std::string location;   // raw storage_location, e.g. "Billy-01 Row 4 Col 1"
  std::string shelf;
  int row = 0;
  int col = 0;
  bool placed = false;
};

struct InventorySnapshot {
  bool configured = false;
  bool loaded = false;
  bool loading = false;
  std::string error;
  uint32_t generation = 0;
  uint32_t updated_ms = 0;
  std::vector<SpoolItem> spools;
  std::string query;
  bool search_active = false;
  uint32_t search_generation = 0;
  std::vector<int> matched_ids;
};

void inventoryBegin();
bool inventoryConfigured();
void inventoryFetch();
void inventoryRequestRefresh();
void inventoryReapplyLayout();
bool inventoryConsumeRefreshRequest();
void inventorySetSearch(const std::string &query);
// Explicit result list pushed by SpoolBuddy inventory search: marks exactly
// these spool IDs on the shelves and shows `label` as the active search.
void inventorySetMatchedIds(const std::vector<int> &ids, const std::string &label);
void inventoryClearSearch();
InventorySnapshot inventorySnapshot();
int inventoryLedCount();

// Parses "Billy-01 Row 4 Col 1" (row/col 1-based, case-insensitive).
bool parseSpoolLocation(const std::string &location, std::string &shelf, int &row, int &col);

// Maps a 1-based row/column cell to its first LED index on a serpentine strip:
// row 1: left -> right, row 2: right -> left, etc.
int cellFirstLed(int row, int col, int rows, int cols, int pixelsPerSpool);
