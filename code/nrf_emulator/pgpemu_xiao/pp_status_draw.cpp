#include "pp_status_draw.h"

#if PP_HAS_DISPLAY

#include <stdio.h>
#include <string.h>

#include "pp_gachi_ui.h"
#include "pp_home_condition.h"

namespace {

// The ST77XX green and red the old inline code used.
static constexpr uint16_t kGood = 0x07E0;
static constexpr uint16_t kBad = 0xF800;

static void centerText(Adafruit_GFX& g, int16_t w, const PpMenuColors& c, const char* text, int16_t y,
                       uint8_t size, uint16_t color)
{
  g.setTextSize(size);
  g.setTextColor(color, c.bg);
  int16_t tw = static_cast<int16_t>(strlen(text) * 6 * size);
  g.setCursor((w - tw) / 2, y);
  g.print(text);
}

static void leftText(Adafruit_GFX& g, const PpMenuColors& c, const char* text, int16_t y, uint8_t size,
                     uint16_t color)
{
  g.setTextSize(size);
  g.setTextColor(color, c.bg);
  g.setCursor(4, y);
  g.print(text);
}

static void rightText(Adafruit_GFX& g, int16_t w, const PpMenuColors& c, const char* text, int16_t y,
                      uint8_t size, uint16_t color)
{
  g.setTextSize(size);
  g.setTextColor(color, c.bg);
  g.setCursor(w - 4 - static_cast<int16_t>(strlen(text) * 6 * size), y);
  g.print(text);
}

static uint8_t nameSize(const char* name)
{
  size_t len = strlen(name);
  if (len <= 6) {
    return 6;
  }
  if (len <= 8) {
    return 4;
  }
  return 3;
}

// ---------------------------------------------------------------- tall screen

// s inside r, cut to its width, its ink (7 rows of the font's 8) centred in r's
// height. align: 0 left, 1 centre, 2 right. Drawn with the background behind it,
// so a text of the same length overwrites the one before.
static void textInRect(Adafruit_GFX& g, const PpMenuColors& c, const PpRect& r, const char* s, uint8_t size,
                       uint16_t color, uint8_t align)
{
  int16_t room = static_cast<int16_t>(r.w / ppGachiCharW(size));
  int16_t n = static_cast<int16_t>(strlen(s));
  if (n > room) {
    n = room;
  }
  int16_t textW = static_cast<int16_t>(n * ppGachiCharW(size));
  int16_t x = r.x;
  if (align == 1) {
    x = static_cast<int16_t>(r.x + (r.w - textW) / 2);
  } else if (align == 2) {
    x = static_cast<int16_t>(r.x + r.w - textW);
  }
  g.setTextWrap(false);
  g.setTextSize(size);
  g.setTextColor(color, c.bg);
  g.setCursor(x, static_cast<int16_t>(r.y + (r.h - 7 * size) / 2));
  for (int16_t i = 0; i < n; ++i) {
    g.write(static_cast<uint8_t>(s[i]));
  }
}

// "OFF IN 4:59" in the condition row. Fixed width for the same minutes, so it
// overwrites itself; the row is cleared first all the same.
static void tallCountdown(Adafruit_GFX& g, const PpStatusTallLayout& S, uint32_t secs, const PpMenuColors& c)
{
  char text[16];
  ppHomeCountdownText(text, sizeof(text), secs);
  g.fillRect(S.condition.x, S.condition.y, S.condition.w, S.condition.h, c.bg);
  textInRect(g, c, S.condition, text, PP_STATUS_TALL_CONDITION_SIZE, kBad, 1);
}

static void tallLines(Adafruit_GFX& g, const PpStatusTallLayout& S, int link, bool countdown, uint32_t secs,
                      uint16_t caught, uint16_t fled, uint16_t spun, const char* lastEvent, uint16_t lastEventColor,
                      const PpMenuColors& c, const char* condition)
{
  g.fillRect(S.band.x, S.band.y, S.band.w, S.band.h, c.bg);
  if (link == PP_STATUS_CONNECTED) {
    textInRect(g, c, S.link, "CONNECTED", PP_STATUS_TALL_LINK_SIZE, kGood, 1);
  } else if (link == PP_STATUS_DISCONNECTED) {
    textInRect(g, c, S.link, "NO PHONE", PP_STATUS_TALL_LINK_SIZE, kBad, 1);
  } else {
    textInRect(g, c, S.link, "WAITING", PP_STATUS_TALL_LINK_SIZE, c.fg, 1);
  }
  static const char* const kLabels[PP_STATUS_TALL_COUNTS] = {"CAUGHT", "FLED", "SPUN"};
  const uint16_t counts[PP_STATUS_TALL_COUNTS] = {caught, fled, spun};
  for (uint8_t i = 0; i < PP_STATUS_TALL_COUNTS; ++i) {
    textInRect(g, c, S.label[i], kLabels[i], PP_STATUS_TALL_LABEL_SIZE, c.fg, 0);
    char n[8];
    snprintf(n, sizeof(n), "%u", static_cast<unsigned>(counts[i]));
    // Five digits do not fit at the count size: the label's size then.
    uint8_t size = counts[i] > 9999 ? PP_STATUS_TALL_LABEL_SIZE : PP_STATUS_TALL_COUNT_SIZE;
    textInRect(g, c, S.count[i], n, size, c.fg, 2);
  }
  g.fillRect(S.divider.x, S.divider.y, S.divider.w, S.divider.h, c.dim);
  textInRect(g, c, S.caption, "LAST", PP_STATUS_TALL_CAPTION_SIZE, c.dim, 0);
  const char* event = ppStatusEventText(lastEvent, link == PP_STATUS_DISCONNECTED);
  // The phone going is news in plain white; a warning keeps its colour.
  uint16_t eventColor = lastEvent != nullptr && lastEvent[0] != '\0' && lastEventColor != c.dim ? lastEventColor : c.fg;
  uint8_t size = ppTallTextSize(event, S.event.w, S.event.h, PP_STATUS_TALL_EVENT_SIZE);
  textInRect(g, c, S.event, event, size, eventColor, 0);
  if (countdown) {
    tallCountdown(g, S, secs, c);
  } else if (condition != nullptr && condition[0] != '\0') {
    textInRect(g, c, S.condition, condition, PP_STATUS_TALL_CONDITION_SIZE, kBad, 1);
  }
}

}  // namespace

int16_t ppStatusLinesTop(int16_t w, int16_t h)
{
  PpStatusTallLayout S;
  if (ppStatusTallScreen(w, h, S)) {
    return S.band.y;
  }
  return 120;
}

int16_t ppStatusLinesHeight(int16_t w, int16_t h)
{
  PpStatusTallLayout S;
  if (ppStatusTallScreen(w, h, S)) {
    return S.band.h;
  }
  return 104;
}

void ppStatusDrawFrame(Adafruit_GFX& g, int16_t w, int16_t h, const char* header, const char* name,
                       const PpMenuColors& c, const PpBatteryView* battery)
{
  (void)battery;
  (void)h;
  g.fillScreen(c.bg);
  centerText(g, w, c, header, 6, 2, c.dim);
  uint8_t size = nameSize(name);
  centerText(g, w, c, name, 70 - (size * 8) / 2, size, c.accent);
  // Each hint sits on the side of the button it names: A left, B right.
  leftText(g, c, "A hold: reset", 226, 1, c.dim);
  centerText(g, w, c, "A+B: menu", 226, 1, c.dim);
  rightText(g, w, c, "B: wake", 226, 1, c.dim);
}

void ppStatusDrawTallFrame(Adafruit_GFX& g, int16_t w, int16_t h, const char* identity, const char* linkWord,
                           uint16_t linkColor, const PpBatteryView* battery, const PpMenuColors& c)
{
  g.fillScreen(c.bg);
  PpStatusTallLayout S;
  if (!ppStatusTallScreen(w, h, S)) {
    return;
  }
  PpGachiHomeLines lines;
  lines.topLeft = identity;
  lines.topRight = linkWord;
  lines.topRightColor = linkColor;
  lines.pantryOverride = nullptr;
  lines.bottom = nullptr;
  lines.bottomColor = c.fg;
  if (battery != nullptr) {
    lines.battery = *battery;
  }
  ppGachiDrawTallHeaderRow(g, w, h, lines, c);
  // A on the left, the chord on the right.
  textInRect(g, c, S.hints, "A hold:reset", PP_STATUS_TALL_HINT_SIZE, c.dim, 0);
  textInRect(g, c, S.hints, "A+B:menu", PP_STATUS_TALL_HINT_SIZE, c.dim, 2);
}

void ppStatusDrawCountdown(Adafruit_GFX& g, int16_t w, int16_t h, uint32_t secs, const PpMenuColors& c)
{
  PpStatusTallLayout S;
  if (ppStatusTallScreen(w, h, S)) {
    tallCountdown(g, S, secs, c);
    return;
  }
  char line[24];
  snprintf(line, sizeof(line), "sleep in %02u:%02u", static_cast<unsigned>(secs / 60),
           static_cast<unsigned>(secs % 60));
  centerText(g, w, c, line, 150, 2, c.accent);
}

void ppStatusDrawLines(Adafruit_GFX& g, int16_t w, int16_t h, int link, bool countdown, uint32_t secs,
                       uint16_t caught, uint16_t fled, uint16_t spun, const char* lastEvent,
                       uint16_t lastEventColor, const PpMenuColors& c, const char* condition)
{
  PpStatusTallLayout S;
  if (ppStatusTallScreen(w, h, S)) {
    tallLines(g, S, link, countdown, secs, caught, fled, spun, lastEvent, lastEventColor, c, condition);
    return;
  }
  g.fillRect(0, ppStatusLinesTop(w, h), w, ppStatusLinesHeight(w, h), c.bg);
  // With the countdown showing, the counters move down a little.
  int16_t shift = countdown ? 6 : 0;
  if (link == PP_STATUS_CONNECTED) {
    centerText(g, w, c, "CONNECTED", 124, 3, kGood);
  } else if (link == PP_STATUS_DISCONNECTED) {
    centerText(g, w, c, "DISCONNECTED", 122, 3, kBad);
  } else {
    centerText(g, w, c, "WAITING", 122, 3, c.fg);
  }
  if (countdown) {
    ppStatusDrawCountdown(g, w, h, secs, c);
  }
  char counts[32];
  snprintf(counts, sizeof(counts), "caught %u  fled %u", caught, fled);
  centerText(g, w, c, counts, 164 + shift, 2, c.fg);
  char spins[16];
  snprintf(spins, sizeof(spins), "spun %u", spun);
  centerText(g, w, c, spins, 182 + shift, 2, c.fg);
  centerText(g, w, c, lastEvent, 206, 2, lastEventColor);
}

void ppStatusDrawResetHold(Adafruit_GFX& g, int16_t w, int16_t h, int16_t top, int16_t bandH, uint32_t heldMs,
                           uint32_t resetHoldMs, bool first, const PpMenuColors& c)
{
  if (first) {
    g.fillRect(0, top, w, bandH, c.bg);
  }
  // The bar's block is 82 rows. A tall screen's band is deeper: the block sits in its middle.
  static constexpr int16_t kBlockH = 82;
  if (ppGachiLayoutIsTall(w, h) && bandH > kBlockH) {
    top = static_cast<int16_t>(top + (bandH - kBlockH) / 2);
  }
  if (first) {
    centerText(g, w, c, "HOLD TO RESET", top + 8, 2, c.accent);
    g.drawRect(20, top + 36, w - 40, 26, c.fg);
    centerText(g, w, c, "release to cancel", top + 74, 1, c.dim);
  }
  uint32_t clamped = heldMs > resetHoldMs ? resetHoldMs : heldMs;
  int16_t barMax = static_cast<int16_t>(w - 44);
  int16_t bw = static_cast<int16_t>((clamped * static_cast<uint32_t>(barMax)) / resetHoldMs);
  g.fillRect(22, top + 38, bw, 22, kBad);
}

void ppStatusDrawBoot(Adafruit_GFX& g, int16_t w, int16_t h, const char* version, const PpMenuColors& c)
{
  g.fillScreen(c.bg);
  int16_t inner = static_cast<int16_t>(w - 2 * PP_GACHI_TALL_MARGIN);
  // A block of 104 rows a little above the middle.
  int16_t y = static_cast<int16_t>((h - 104) / 2 - 16);
  PpRect line = {PP_GACHI_TALL_MARGIN, y, inner, 40};
  textInRect(g, c, line, "PGP+", 5, c.accent, 1);
  line = {PP_GACHI_TALL_MARGIN, static_cast<int16_t>(y + 52), inner, 24};
  textInRect(g, c, line, "CLONE", 3, c.fg, 1);
  char v[16];
  snprintf(v, sizeof(v), "v%s", version);
  line = {PP_GACHI_TALL_MARGIN, static_cast<int16_t>(y + 88), inner, 16};
  textInRect(g, c, line, v, 2, c.dim, 1);
}

void ppStatusDrawSwitching(Adafruit_GFX& g, int16_t w, int16_t h, const char* name, const PpMenuColors& c)
{
  g.fillScreen(c.bg);
  if (ppGachiLayoutIsTall(w, h)) {
    // A block of 116 rows in the middle of the screen; the hint takes two lines.
    static constexpr int16_t kNameH = 32;
    int16_t inner = static_cast<int16_t>(w - 2 * PP_GACHI_TALL_MARGIN);
    int16_t y = static_cast<int16_t>((h - 116) / 2);
    PpRect line = {PP_GACHI_TALL_MARGIN, y, inner, 16};
    textInRect(g, c, line, "SWITCHING TO", 2, c.dim, 1);
    PpRect nameBox = {PP_GACHI_TALL_MARGIN, static_cast<int16_t>(y + 30), inner, kNameH};
    textInRect(g, c, nameBox, name, ppTallTextSize(name, inner, kNameH, 4), c.accent, 1);
    line.y = static_cast<int16_t>(y + 80);
    textInRect(g, c, line, "then pair it", 2, c.fg, 1);
    line.y = static_cast<int16_t>(y + 100);
    textInRect(g, c, line, "in GO", 2, c.fg, 1);
    return;
  }
  centerText(g, w, c, "SWITCHING TO", 80, 2, c.dim);
  centerText(g, w, c, name, 110, 4, c.accent);
  centerText(g, w, c, "then pair it in GO", 160, 2, c.fg);
}

#endif  // PP_HAS_DISPLAY
