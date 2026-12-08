#include "pp_menu_draw.h"

#if PP_HAS_DISPLAY

#include <string.h>

#include "pp_gachi_layout.h"

namespace {

// Text size 2 of the built-in font: 12 px per character, 16 px tall.
static constexpr uint8_t kTextSize = 2;
static constexpr int16_t kCharW = 6 * kTextSize;
static constexpr int16_t kCharH = 8 * kTextSize;

static constexpr int16_t kTitleY = 6;
// The row geometry is shared with ppMenuRowAt (pp_menu_logic.h), which maps a tap
// back to a row.
static constexpr int16_t kRowsTop = PP_MENU_ROWS_TOP;
static constexpr int16_t kRowH = PP_MENU_ROW_H;
static constexpr int16_t kHintsFromBottom = 18;
static constexpr int16_t kSideMargin = 6;
static constexpr int16_t kTextInset = 8;
static constexpr int16_t kArrowW = 16;

// Prints at most maxChars characters of s, so a long text is cut, never wrapped.
void printCut(Adafruit_GFX& gfx, int16_t x, int16_t y, const char* s, int16_t maxChars, uint16_t color,
              uint8_t size = kTextSize)
{
  if (maxChars <= 0) {
    return;
  }
  gfx.setTextSize(size);
  gfx.setTextColor(color);
  gfx.setCursor(x, y);
  for (int16_t i = 0; i < maxChars && s[i] != '\0'; ++i) {
    gfx.write(static_cast<uint8_t>(s[i]));
  }
}

int16_t cutLen(const char* s, int16_t maxChars)
{
  int16_t len = static_cast<int16_t>(strlen(s));
  if (maxChars < 0) {
    return 0;
  }
  return len < maxChars ? len : maxChars;
}

// Return arrow in a 16 x 16 box: down the right side, then left to a head.
void drawBackArrow(Adafruit_GFX& gfx, int16_t x, int16_t y, uint16_t color)
{
  gfx.fillRect(x + 12, y + 2, 2, 9, color);
  gfx.fillRect(x + 6, y + 9, 8, 2, color);
  gfx.fillTriangle(x + 1, y + 10, x + 6, y + 5, x + 6, y + 15, color);
}

// True when the whole row (label, " *" when active, a one character gap and the
// value) fits between left and right at these sizes.
bool rowFits(const PpMenuRowView& row, int16_t room, uint8_t labelSize, uint8_t valueSize)
{
  int16_t labelW = static_cast<int16_t>((strlen(row.label) + (row.active ? 2 : 0)) * 6 * labelSize);
  int16_t valueLen = static_cast<int16_t>(strlen(row.value));
  int16_t valueW = valueLen > 0 ? static_cast<int16_t>(6 * labelSize + valueLen * 6 * valueSize) : 0;
  return labelW + valueW <= room;
}

// narrow: a tall screen. Values are always small there, and when the label still
// does not fit, the whole row is small, so nothing is cut that could be read. A
// square screen keeps the row size and cuts.
// The usable width of a row's text: what drawRow leaves after the margins and the arrow.
int16_t rowRoom(int16_t w, const PpMenuRowView& row)
{
  int16_t room = static_cast<int16_t>(w - 2 * (kSideMargin + kTextInset));
  return row.isBack ? static_cast<int16_t>(room - kArrowW - 6) : room;
}

// narrow (a tall screen): the label size for every row of the page, so the rows match.
// Large unless one row would not fit at the large size.
uint8_t pageLabelSize(int16_t w, const PpMenuView& view)
{
  for (uint8_t i = 0; i < view.rowCount; ++i) {
    bool arrow = strcmp(view.rows[i].value, ">") == 0;
    if (!rowFits(view.rows[i], rowRoom(w, view.rows[i]), kTextSize, arrow ? kTextSize : 1)) {
      return 1;
    }
  }
  return kTextSize;
}

void drawRow(Adafruit_GFX& gfx, int16_t w, int16_t y, const PpMenuRowView& row, const PpMenuColors& colors,
             bool narrow, uint8_t pageSize)
{
  if (row.selected) {
    gfx.fillRect(kSideMargin, y, w - 2 * kSideMargin, kRowH - 4, colors.accent);
  }
  uint16_t ink = row.selected ? colors.bg : colors.fg;
  int16_t textY = y + (kRowH - 4 - kCharH) / 2;
  int16_t left = kSideMargin + kTextInset;
  int16_t right = w - kSideMargin - kTextInset;

  if (row.isBack) {
    drawBackArrow(gfx, left, textY, ink);
    left += kArrowW + 6;
  }

  uint8_t labelSize = kTextSize;
  uint8_t valueSize = kTextSize;
  if (narrow) {
    // Every value is small there, so the rows match each other whether or not
    // one would have fit at the row size.
    // The ">" of a row that opens a page stays at the row size.
    // The label takes the page's size (pageLabelSize), so the rows match each other.
    bool arrow = strcmp(row.value, ">") == 0;
    valueSize = arrow ? kTextSize : 1;
    labelSize = row.isBack ? kTextSize : pageSize;
  }
  int16_t labelW = static_cast<int16_t>(6 * labelSize);
  int16_t valueW = static_cast<int16_t>(6 * valueSize);
  int16_t labelY = y + (kRowH - 4 - 8 * labelSize) / 2;
  int16_t valueY = y + (kRowH - 4 - 8 * valueSize) / 2;

  // The value sits against the right edge; the label gets what is left.
  int16_t valueChars = cutLen(row.value, (right - left) / valueW);
  int16_t valueX = right - valueChars * valueW;
  int16_t labelRoom = valueChars > 0 ? valueX - labelW - left : right - left;
  int16_t labelChars = cutLen(row.label, labelRoom / labelW);
  printCut(gfx, left, labelY, row.label, labelChars, ink, labelSize);
  if (row.active && (labelChars + 2) * labelW <= labelRoom) {
    printCut(gfx, left + labelChars * labelW, labelY, " *", 2, ink, labelSize);
  }
  printCut(gfx, valueX, valueY, row.value, valueChars, ink, valueSize);
}

}  // namespace

void ppMenuDraw(Adafruit_GFX& gfx, int16_t w, int16_t h, const PpMenuView& view, const PpMenuColors& colors)
{
  gfx.fillScreen(colors.bg);
  gfx.setTextWrap(false);

  int16_t maxChars = (w - 2 * kSideMargin) / kCharW;
  int16_t titleChars = cutLen(view.title, maxChars);
  printCut(gfx, (w - titleChars * kCharW) / 2, kTitleY, view.title, titleChars, colors.dim);

  bool narrow = ppGachiLayoutIsTall(w, h);
  uint8_t pageSize = narrow ? pageLabelSize(w, view) : kTextSize;
  for (uint8_t i = 0; i < view.rowCount; ++i) {
    drawRow(gfx, w, kRowsTop + i * kRowH, view.rows[i], colors, narrow, pageSize);
  }

  // Markers when the list continues above or below what is shown.
  int16_t mid = w / 2;
  if (view.firstRow > 0) {
    gfx.fillTriangle(mid - 6, kRowsTop - 3, mid + 6, kRowsTop - 3, mid, kRowsTop - 9, colors.dim);
  }
  if (view.firstRow + view.rowCount < view.totalRows) {
    int16_t y = kRowsTop + view.rowCount * kRowH - 2;
    gfx.fillTriangle(mid - 6, y, mid + 6, y, mid, y + 6, colors.dim);
  }

  // Each hint sits on the side of the button it names.
  // On a narrow screen both hints may not fit at the row text size; drop to the
  // small font before cutting anything.
  int16_t hintY = h - kHintsFromBottom;
  int16_t room = w - 2 * kSideMargin;
  int16_t bothChars = static_cast<int16_t>(strlen(view.hintLeft) + strlen(view.hintRight) + 1);
  uint8_t hintSize = (bothChars * kCharW <= room) ? kTextSize : 1;
  int16_t hintLeftX = kSideMargin;
  PpGachiTallLayout tall;
  if (narrow && ppGachiTallLayout(w, h, PP_GACHI_TALL_MARGIN, tall)) {
    // The home screen's hint row: small, inside the corners.
    hintY = tall.hintRow.y;
    hintSize = 1;
    hintLeftX = tall.hintRow.x;
    room = tall.hintRow.w;
  }
  int16_t hintCharW = 6 * hintSize;
  int16_t half = (room / 2) / hintCharW;
  int16_t leftChars = cutLen(view.hintLeft, half);
  int16_t rightChars = cutLen(view.hintRight, half);
  gfx.setTextSize(hintSize);
  gfx.setTextColor(colors.dim);
  gfx.setCursor(hintLeftX, hintY);
  for (int16_t i = 0; i < leftChars; ++i) {
    gfx.write(static_cast<uint8_t>(view.hintLeft[i]));
  }
  gfx.setCursor(hintLeftX + room - rightChars * hintCharW, hintY);
  for (int16_t i = 0; i < rightChars; ++i) {
    gfx.write(static_cast<uint8_t>(view.hintRight[i]));
  }
}

#endif  // PP_HAS_DISPLAY
