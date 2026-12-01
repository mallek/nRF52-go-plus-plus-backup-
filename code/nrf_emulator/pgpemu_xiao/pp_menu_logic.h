#pragma once

#include <stdint.h>

// Table-driven menu: navigation and the view the screen draws. Pure: no Arduino,
// no hardware, no knowledge of what any setting is. Compiled into the sketch and
// also by the host tests in tests/menu/.
//
// A menu is a set of pages. Every page shows a Back row first (row 0), then its
// own rows. A page is either a fixed array of items or a list whose rows come
// from the provider (for example the identities in this build).
//
// The owner of a menu supplies the tables and a provider of plain functions.
// The logic reaches every value through that provider, so adding a setting is
// one table entry plus its provider case; nothing here changes.

static constexpr uint8_t PP_MENU_MAX_DEPTH = 4;
static constexpr uint8_t PP_MENU_MAX_VISIBLE = 8;
static constexpr uint32_t PP_MENU_TIMEOUT_MS = 20000;
static constexpr uint8_t PP_MENU_NONE = 0xff;

enum PpMenuItemKind : uint8_t {
  PP_MENU_CHOICE,   // SELECT steps to the next value
  PP_MENU_SUBMENU,  // SELECT opens another page
  PP_MENU_ACTION    // SELECT is reported to the caller
};

struct PpMenuItem {
  const char* label;
  PpMenuItemKind kind;
  uint8_t id;    // CHOICE: provider id. SUBMENU: provider id for the value text.
                 // ACTION: action id.
  uint8_t page;  // SUBMENU only: index of the page to open.
};

struct PpMenuPage {
  const char* title;
  const PpMenuItem* items;  // nullptr for a list page
  uint8_t itemCount;        // 0 for a list page
  uint8_t listId;           // list pages only: provider list id, also the action id
};

// Any pointer may be nullptr; the logic treats that as "no choices / no rows".
struct PpMenuProvider {
  uint8_t (*choiceCount)(uint8_t id);
  uint8_t (*choiceCurrent)(uint8_t id);
  const char* (*choiceText)(uint8_t id, uint8_t n);
  void (*choiceSet)(uint8_t id, uint8_t n);
  const char* (*valueText)(uint8_t id);  // value shown on a SUBMENU row
  uint8_t (*listCount)(uint8_t listId);
  const char* (*listText)(uint8_t listId, uint8_t n);
  uint8_t (*listActive)(uint8_t listId);  // PP_MENU_NONE if none
  // May be nullptr. When it returns non-null for an item's id, that text
  // replaces the item's static label.
  const char* (*labelText)(uint8_t id);
  // May be nullptr. True hides item `item` (its index in the page's item
  // array) of page `page`: it takes no row and cannot be selected. Rows can
  // appear and vanish while the menu is open.
  bool (*hidden)(uint8_t page, uint8_t item);
};

struct PpMenu {
  const PpMenuPage* pages;  // pages[0] is the top page
  uint8_t pageCount;
  const PpMenuProvider* provider;
  const char* hintLeft;
  const char* hintRight;
};

struct PpMenuState {
  bool open;
  uint8_t depth;  // 0 = top page
  uint8_t page[PP_MENU_MAX_DEPTH];
  uint8_t cursor[PP_MENU_MAX_DEPTH];  // row index, 0 to 255; row 0 is Back
  uint32_t lastInputAt;
};

// Abstract inputs, so buttons and touch map to the same thing.
enum PpMenuInput : uint8_t { PP_MENU_IN_NEXT, PP_MENU_IN_SELECT, PP_MENU_IN_BACK };

enum PpMenuOutcome : uint8_t {
  PP_MENU_OUT_NONE,
  PP_MENU_OUT_REDRAW,
  PP_MENU_OUT_CLOSED,
  PP_MENU_OUT_ACTION  // id + arg say which; the menu stays open
};

struct PpMenuResult {
  PpMenuOutcome outcome;
  uint8_t id;
  uint8_t arg;
};

// Opens on the top page with the cursor on the first row after Back.
void ppMenuOpen(PpMenuState& st, const PpMenu& menu, uint32_t now);
// Opens the menu with `page` on top of the top page, so Back returns to the top
// page. The top page's cursor is put on the SUBMENU row that leads to `page`
// when there is one. An invalid page, or page 0, behaves as ppMenuOpen.
void ppMenuOpenAt(PpMenuState& st, const PpMenu& menu, uint8_t page, uint32_t now);
// Restarts the idle timeout without an input (the caller was busy showing
// something else). Does nothing when the menu is closed.
void ppMenuKeepAlive(PpMenuState& st, uint32_t now);
PpMenuResult ppMenuInput(PpMenuState& st, const PpMenu& menu, PpMenuInput in, uint32_t now);
// A tap on absolute row `row` (0 = Back): moves the cursor there, then SELECT.
PpMenuResult ppMenuSelectRow(PpMenuState& st, const PpMenu& menu, uint8_t row, uint32_t now);
// Closes the menu after PP_MENU_TIMEOUT_MS without input.
PpMenuResult ppMenuTick(PpMenuState& st, uint32_t now);
// Rows on the current page, including the Back row. 0 when closed.
uint16_t ppMenuRowCount(const PpMenuState& st, const PpMenu& menu);

// Two-button boards: maps this loop's button state to an input. One button
// alone acts on its press edge. While both are down nothing acts, so the
// chord that opens the menu cannot turn into NEXT then SELECT inside it.
// Returns false when there is no input.
bool ppMenuTwoButtonInput(bool nextEdge, bool selectEdge, bool nextDown, bool selectDown, PpMenuInput& out);

// ---- view: what the screen draws -----------------------------------------

struct PpMenuRowView {
  const char* label;  // "Back" for the Back row; never nullptr
  const char* value;  // "" when the row has none; never nullptr. CHOICE, SUBMENU, ACTION rows
  bool isBack;
  bool selected;  // the cursor is here
  bool active;    // list row that is the current one
};

struct PpMenuView {
  const char* title;
  uint8_t firstRow;   // absolute index of rows[0], for mapping taps
  uint8_t rowCount;   // rows filled
  uint16_t totalRows;  // rows on the page (up to 256)
  PpMenuRowView rows[PP_MENU_MAX_VISIBLE];
  const char* hintLeft;
  const char* hintRight;
};

// Fills `out` with up to maxRows rows (clamped to 1..PP_MENU_MAX_VISIBLE),
// scrolled so the cursor row is always included. A closed menu gives 0 rows.
void ppMenuBuildView(const PpMenuState& st, const PpMenu& menu, uint8_t maxRows, PpMenuView& out);

// ---- row geometry: where the drawing puts the rows ------------------------

// pp_menu_draw.cpp draws row i of the view (rows[i]) from y = PP_MENU_ROWS_TOP +
// i * PP_MENU_ROW_H, one PP_MENU_ROW_H apart, across the screen. The same numbers
// map a tap back to a row, so the two cannot drift apart.
static constexpr int16_t PP_MENU_ROWS_TOP = 34;
static constexpr int16_t PP_MENU_ROW_H = 30;
// Space kept under the rows for the "more below" marker and the hint line.
static constexpr int16_t PP_MENU_BOTTOM_RESERVE = 26;

// How many rows fit on a screen of height h (title and hint line excluded).
// Pass this as maxRows to ppMenuBuildView.
uint8_t ppMenuRowsThatFit(int16_t h);

// The view row (index into PpMenuView.rows, so the absolute row is firstRow plus
// this) drawn at height y on a screen of height h, or -1 above the first row or
// below the last row that fits. The caller also checks it against rowCount.
int16_t ppMenuRowAt(int16_t h, int16_t y);
