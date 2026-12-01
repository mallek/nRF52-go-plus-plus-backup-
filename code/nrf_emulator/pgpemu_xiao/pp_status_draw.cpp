#include "pp_status_draw.h"

#if PP_HAS_DISPLAY

#include <stdio.h>
#include <string.h>

#include "pp_gachi_ui.h"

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

static void tallFrame(Adafruit_GFX& g, const PpStatusTallLayout& S, const char* header, const char* name,
                      const PpMenuColors& c, const PpBatteryView* battery)
{
  g.fillScreen(c.bg);
  textInRect(g, c, S.header, header, PP_STATUS_TALL_HEADER_SIZE, c.dim, 0);
  if (battery != nullptr && battery->present) {
    ppGachiDrawBatteryIcon(g, S.battery, *battery, c);
  }
  uint8_t size = ppTallTextSize(name, S.name.w, S.name.h, PP_STATUS_TALL_NAME_MAX_SIZE);
  textInRect(g, c, S.name, name, size, c.accent, 1);
  // A on the left and B on the right, as on the CLUE; A+B under them.
  textInRect(g, c, S.hintsTop, "A hold: reset", PP_STATUS_TALL_HINT_SIZE, c.dim, 0);
  textInRect(g, c, S.hintsTop, "B: wake", PP_STATUS_TALL_HINT_SIZE, c.dim, 2);
  textInRect(g, c, S.hintsBottom, "A+B: menu", PP_STATUS_TALL_HINT_SIZE, c.dim, 1);
}

// "sleep in" over "MM:SS". Fixed widths, so it overwrites itself.
static void tallCountdown(Adafruit_GFX& g, const PpStatusTallLayout& S, uint32_t secs, const PpMenuColors& c)
{
  char time[12];
  snprintf(time, sizeof(time), "%02u:%02u", static_cast<unsigned>(secs / 60), static_cast<unsigned>(secs % 60));
  textInRect(g, c, S.sleepWord, "sleep in", PP_STATUS_TALL_SLEEP_SIZE, c.accent, 1);
  textInRect(g, c, S.sleepTime, time, PP_STATUS_TALL_SLEEP_SIZE, c.accent, 1);
}

static void tallLines(Adafruit_GFX& g, int16_t w, const PpStatusTallLayout& S, int link, bool countdown,
                      uint32_t secs, uint16_t caught, uint16_t fled, uint16_t spun, const char* lastEvent,
                      uint16_t lastEventColor, const PpMenuColors& c)
{
  g.fillRect(0, S.band.y, w, S.band.h, c.bg);
  if (link == PP_STATUS_CONNECTED) {
    textInRect(g, c, S.link, "CONNECTED", PP_STATUS_TALL_LINK_SIZE, kGood, 1);
  } else if (link == PP_STATUS_DISCONNECTED) {
    textInRect(g, c, S.link, "DISCONNECTED", PP_STATUS_TALL_LINK_SIZE, kBad, 1);
  } else {
    textInRect(g, c, S.link, "WAITING", PP_STATUS_TALL_LINK_SIZE, c.fg, 1);
  }
  if (countdown) {
    tallCountdown(g, S, secs, c);
  }
  char counts[40];
  ppGachiCountersText(counts, sizeof(counts), caught, fled, spun,
                      static_cast<int16_t>(S.counters.w / ppGachiCharW(PP_STATUS_TALL_COUNTERS_SIZE)));
  textInRect(g, c, S.counters, counts, PP_STATUS_TALL_COUNTERS_SIZE, c.fg, 1);
  uint8_t size = ppTallTextSize(lastEvent, S.event.w, S.event.h, PP_STATUS_TALL_EVENT_SIZE);
  textInRect(g, c, S.event, lastEvent, size, lastEventColor, 1);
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
  PpStatusTallLayout S;
  if (ppStatusTallScreen(w, h, S)) {
    tallFrame(g, S, header, name, c, battery);
    return;
  }
  g.fillScreen(c.bg);
  centerText(g, w, c, header, 6, 2, c.dim);
  uint8_t size = nameSize(name);
  centerText(g, w, c, name, 70 - (size * 8) / 2, size, c.accent);
  // Each hint sits on the side of the button it names: A left, B right.
  leftText(g, c, "A hold: reset", 226, 1, c.dim);
  centerText(g, w, c, "A+B: menu", 226, 1, c.dim);
  rightText(g, w, c, "B: wake", 226, 1, c.dim);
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
                       uint16_t lastEventColor, const PpMenuColors& c)
{
  PpStatusTallLayout S;
  if (ppStatusTallScreen(w, h, S)) {
    tallLines(g, w, S, link, countdown, secs, caught, fled, spun, lastEvent, lastEventColor, c);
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
