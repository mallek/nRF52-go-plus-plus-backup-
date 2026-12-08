#include "pp_menu_logic.h"

namespace {

static constexpr PpMenuResult kNone = { PP_MENU_OUT_NONE, 0, 0 };
static constexpr PpMenuResult kRedraw = { PP_MENU_OUT_REDRAW, 0, 0 };
static constexpr PpMenuResult kClosed = { PP_MENU_OUT_CLOSED, 0, 0 };

const PpMenuPage* pageAt(const PpMenu& menu, uint8_t index)
{
  if (menu.pages == nullptr || index >= menu.pageCount) {
    return nullptr;
  }
  return &menu.pages[index];
}

const PpMenuPage* currentPage(const PpMenuState& st, const PpMenu& menu)
{
  if (!st.open || st.depth >= PP_MENU_MAX_DEPTH) {
    return nullptr;
  }
  return pageAt(menu, st.page[st.depth]);
}

bool isListPage(const PpMenuPage& page)
{
  return page.items == nullptr;
}

// Rows of a list page, not counting Back. The provider's count is a byte, so a list
// holds at most 255 rows and the page 256 with Back; the cursor stays a byte (0 to 255).
uint8_t listRows(const PpMenu& menu, const PpMenuPage& page)
{
  if (menu.provider == nullptr || menu.provider->listCount == nullptr) {
    return 0;
  }
  return menu.provider->listCount(page.listId);
}

uint8_t listActive(const PpMenu& menu, const PpMenuPage& page)
{
  if (menu.provider == nullptr || menu.provider->listActive == nullptr) {
    return PP_MENU_NONE;
  }
  return menu.provider->listActive(page.listId);
}

uint8_t pageIndex(const PpMenu& menu, const PpMenuPage& page)
{
  return static_cast<uint8_t>(&page - menu.pages);
}

bool itemHidden(const PpMenu& menu, const PpMenuPage& page, uint8_t item)
{
  if (menu.provider == nullptr || menu.provider->hidden == nullptr) {
    return false;
  }
  return menu.provider->hidden(pageIndex(menu, page), item);
}

uint8_t itemTotal(const PpMenuPage& page)
{
  return page.itemCount > 254 ? 254 : page.itemCount;
}

// Items of a fixed page that currently take a row.
uint8_t visibleItems(const PpMenu& menu, const PpMenuPage& page)
{
  uint8_t shown = 0;
  uint8_t total = itemTotal(page);
  for (uint8_t i = 0; i < total; ++i) {
    if (!itemHidden(menu, page, i)) {
      ++shown;
    }
  }
  return shown;
}

// The n-th visible item of a fixed page, or nullptr.
const PpMenuItem* visibleItem(const PpMenu& menu, const PpMenuPage& page, uint8_t n)
{
  uint8_t total = itemTotal(page);
  for (uint8_t i = 0; i < total; ++i) {
    if (itemHidden(menu, page, i)) {
      continue;
    }
    if (n == 0) {
      return &page.items[i];
    }
    --n;
  }
  return nullptr;
}

uint16_t rowsOnPage(const PpMenu& menu, const PpMenuPage& page)
{
  if (isListPage(page)) {
    return static_cast<uint16_t>(1 + listRows(menu, page));
  }
  return static_cast<uint16_t>(1 + visibleItems(menu, page));
}

// Where the cursor starts on a page: the first row after Back, or the active
// row of a list. A page with only Back starts on Back.
uint8_t startCursor(const PpMenu& menu, const PpMenuPage& page)
{
  uint16_t rows = rowsOnPage(menu, page);
  if (rows <= 1) {
    return 0;
  }
  if (isListPage(page)) {
    uint8_t active = listActive(menu, page);
    if (active < rows - 1) {
      return static_cast<uint8_t>(1 + active);
    }
  }
  return 1;
}

PpMenuResult pop(PpMenuState& st)
{
  if (st.depth == 0) {
    st.open = false;
    return kClosed;
  }
  --st.depth;
  return kRedraw;
}

PpMenuResult selectChoice(const PpMenu& menu, uint8_t id)
{
  const PpMenuProvider* p = menu.provider;
  if (p == nullptr || p->choiceCount == nullptr || p->choiceSet == nullptr) {
    return kNone;
  }
  uint8_t count = p->choiceCount(id);
  if (count == 0) {
    return kNone;
  }
  uint8_t current = p->choiceCurrent != nullptr ? p->choiceCurrent(id) : 0;
  if (current >= count) {
    current = 0;
  }
  p->choiceSet(id, static_cast<uint8_t>((current + 1) % count));
  return kRedraw;
}

PpMenuResult selectItem(PpMenuState& st, const PpMenu& menu, const PpMenuItem& item)
{
  switch (item.kind) {
    case PP_MENU_CHOICE: {
      return selectChoice(menu, item.id);
    }
    case PP_MENU_SUBMENU: {
      const PpMenuPage* target = pageAt(menu, item.page);
      if (target == nullptr || st.depth + 1 >= PP_MENU_MAX_DEPTH) {
        return kNone;
      }
      ++st.depth;
      st.page[st.depth] = item.page;
      st.cursor[st.depth] = startCursor(menu, *target);
      return kRedraw;
    }
    case PP_MENU_ACTION: {
      PpMenuResult r = { PP_MENU_OUT_ACTION, item.id, 0 };
      return r;
    }
    default: {
      return kNone;
    }
  }
}

PpMenuResult select(PpMenuState& st, const PpMenu& menu, const PpMenuPage& page)
{
  uint8_t row = st.cursor[st.depth];
  if (row == 0 || row >= rowsOnPage(menu, page)) {
    return pop(st);
  }
  uint8_t n = static_cast<uint8_t>(row - 1);
  if (isListPage(page)) {
    if (n == listActive(menu, page)) {
      return pop(st);
    }
    PpMenuResult r = { PP_MENU_OUT_ACTION, page.listId, n };
    return r;
  }
  const PpMenuItem* item = visibleItem(menu, page, n);
  if (item == nullptr) {
    return kNone;
  }
  return selectItem(st, menu, *item);
}

}  // namespace

void ppMenuOpen(PpMenuState& st, const PpMenu& menu, uint32_t now)
{
  st.open = false;
  st.depth = 0;
  for (uint8_t i = 0; i < PP_MENU_MAX_DEPTH; ++i) {
    st.page[i] = 0;
    st.cursor[i] = 0;
  }
  st.lastInputAt = now;
  const PpMenuPage* top = pageAt(menu, 0);
  if (top == nullptr) {
    return;
  }
  st.open = true;
  st.cursor[0] = startCursor(menu, *top);
}

void ppMenuOpenAt(PpMenuState& st, const PpMenu& menu, uint8_t page, uint32_t now)
{
  ppMenuOpen(st, menu, now);
  const PpMenuPage* target = pageAt(menu, page);
  if (!st.open || page == 0 || target == nullptr || PP_MENU_MAX_DEPTH < 2) {
    return;
  }
  const PpMenuPage* top = pageAt(menu, 0);
  if (top != nullptr && !isListPage(*top)) {
    uint8_t shown = visibleItems(menu, *top);
    for (uint8_t i = 0; i < shown; ++i) {
      const PpMenuItem* item = visibleItem(menu, *top, i);
      if (item != nullptr && item->kind == PP_MENU_SUBMENU && item->page == page) {
        st.cursor[0] = static_cast<uint8_t>(1 + i);
        break;
      }
    }
  }
  st.depth = 1;
  st.page[1] = page;
  st.cursor[1] = startCursor(menu, *target);
}

void ppMenuKeepAlive(PpMenuState& st, uint32_t now)
{
  if (st.open) {
    st.lastInputAt = now;
  }
}

PpMenuResult ppMenuInput(PpMenuState& st, const PpMenu& menu, PpMenuInput in, uint32_t now)
{
  const PpMenuPage* page = currentPage(st, menu);
  if (page == nullptr) {
    return kNone;
  }
  st.lastInputAt = now;
  {
    uint16_t rowsNow = rowsOnPage(menu, *page);
    if (st.cursor[st.depth] >= rowsNow) {
      st.cursor[st.depth] = static_cast<uint8_t>(rowsNow - 1);
      if (in == PP_MENU_IN_SELECT) {
        // The row that was under the cursor is gone: show the page as it is now.
        return kRedraw;
      }
    }
  }
  switch (in) {
    case PP_MENU_IN_NEXT: {
      uint16_t rows = rowsOnPage(menu, *page);
      if (rows <= 1) {
        st.cursor[st.depth] = 0;
        return kNone;
      }
      st.cursor[st.depth] = static_cast<uint8_t>((st.cursor[st.depth] + 1) % rows);
      return kRedraw;
    }
    case PP_MENU_IN_SELECT: {
      return select(st, menu, *page);
    }
    case PP_MENU_IN_BACK: {
      return pop(st);
    }
    default: {
      return kNone;
    }
  }
}

PpMenuResult ppMenuSelectRow(PpMenuState& st, const PpMenu& menu, uint8_t row, uint32_t now)
{
  const PpMenuPage* page = currentPage(st, menu);
  if (page == nullptr || row >= rowsOnPage(menu, *page)) {
    return kNone;
  }
  st.cursor[st.depth] = row;
  return ppMenuInput(st, menu, PP_MENU_IN_SELECT, now);
}

PpMenuResult ppMenuTick(PpMenuState& st, uint32_t now)
{
  if (!st.open) {
    return kNone;
  }
  // Unsigned subtraction: correct across the millis() wrap.
  if (static_cast<uint32_t>(now - st.lastInputAt) >= PP_MENU_TIMEOUT_MS) {
    st.open = false;
    return kClosed;
  }
  return kNone;
}

uint16_t ppMenuRowCount(const PpMenuState& st, const PpMenu& menu)
{
  const PpMenuPage* page = currentPage(st, menu);
  if (page == nullptr) {
    return 0;
  }
  return rowsOnPage(menu, *page);
}

namespace {

const char* orEmpty(const char* s)
{
  return s != nullptr ? s : "";
}

const char* itemValue(const PpMenu& menu, const PpMenuItem& item)
{
  const PpMenuProvider* p = menu.provider;
  if (p == nullptr) {
    return "";
  }
  if (item.kind == PP_MENU_CHOICE) {
    if (p->choiceCount == nullptr || p->choiceText == nullptr) {
      return "";
    }
    uint8_t count = p->choiceCount(item.id);
    if (count == 0) {
      return "";
    }
    uint8_t current = p->choiceCurrent != nullptr ? p->choiceCurrent(item.id) : 0;
    if (current >= count) {
      current = 0;
    }
    return orEmpty(p->choiceText(item.id, current));
  }
  if ((item.kind == PP_MENU_SUBMENU || item.kind == PP_MENU_ACTION) && p->valueText != nullptr) {
    return orEmpty(p->valueText(item.id));
  }
  return "";
}

const char* itemLabel(const PpMenu& menu, const PpMenuItem& item)
{
  const PpMenuProvider* p = menu.provider;
  if (p != nullptr && p->labelText != nullptr) {
    const char* over = p->labelText(item.id);
    if (over != nullptr) {
      return over;
    }
  }
  return orEmpty(item.label);
}

void fillRow(const PpMenu& menu, const PpMenuPage& page, uint8_t row, PpMenuRowView& out)
{
  out.label = "";
  out.value = "";
  out.isBack = false;
  out.selected = false;
  out.active = false;
  if (row == 0) {
    out.label = "Back";
    out.isBack = true;
    return;
  }
  uint8_t n = static_cast<uint8_t>(row - 1);
  if (isListPage(page)) {
    if (menu.provider != nullptr && menu.provider->listText != nullptr) {
      out.label = orEmpty(menu.provider->listText(page.listId, n));
    }
    out.active = (n == listActive(menu, page));
    return;
  }
  const PpMenuItem* item = visibleItem(menu, page, n);
  if (item == nullptr) {
    return;
  }
  out.label = itemLabel(menu, *item);
  out.value = itemValue(menu, *item);
}

}  // namespace

void ppMenuBuildView(const PpMenuState& st, const PpMenu& menu, uint8_t maxRows, PpMenuView& out)
{
  out.title = "";
  out.firstRow = 0;
  out.rowCount = 0;
  out.totalRows = 0;
  out.hintLeft = orEmpty(menu.hintLeft);
  out.hintRight = orEmpty(menu.hintRight);
  const PpMenuPage* page = currentPage(st, menu);
  if (page == nullptr) {
    return;
  }
  if (maxRows < 1) {
    maxRows = 1;
  }
  if (maxRows > PP_MENU_MAX_VISIBLE) {
    maxRows = PP_MENU_MAX_VISIBLE;
  }
  uint16_t total = rowsOnPage(menu, *page);
  uint8_t cursor = st.cursor[st.depth];
  if (cursor >= total) {
    cursor = 0;
  }
  out.title = orEmpty(page->title);
  out.totalRows = total;
  out.firstRow = cursor < maxRows ? 0 : static_cast<uint8_t>(cursor - maxRows + 1);
  uint16_t left = static_cast<uint16_t>(total - out.firstRow);
  out.rowCount = left < maxRows ? static_cast<uint8_t>(left) : maxRows;
  for (uint8_t i = 0; i < out.rowCount; ++i) {
    uint8_t row = static_cast<uint8_t>(out.firstRow + i);
    fillRow(menu, *page, row, out.rows[i]);
    out.rows[i].selected = (row == cursor);
  }
}

bool ppMenuTwoButtonInput(bool nextEdge, bool selectEdge, bool nextDown, bool selectDown, PpMenuInput& out)
{
  if (nextDown && selectDown) {
    return false;
  }
  if (nextEdge) {
    out = PP_MENU_IN_NEXT;
    return true;
  }
  if (selectEdge) {
    out = PP_MENU_IN_SELECT;
    return true;
  }
  return false;
}

uint8_t ppMenuRowsThatFit(int16_t h)
{
  int16_t rows = (h - PP_MENU_ROWS_TOP - PP_MENU_BOTTOM_RESERVE) / PP_MENU_ROW_H;
  if (rows < 1) {
    rows = 1;
  }
  if (rows > PP_MENU_MAX_VISIBLE) {
    rows = PP_MENU_MAX_VISIBLE;
  }
  return static_cast<uint8_t>(rows);
}

int16_t ppMenuRowAt(int16_t h, int16_t y)
{
  if (y < PP_MENU_ROWS_TOP) {
    return -1;
  }
  int16_t row = static_cast<int16_t>((y - PP_MENU_ROWS_TOP) / PP_MENU_ROW_H);
  return row < ppMenuRowsThatFit(h) ? row : -1;
}
