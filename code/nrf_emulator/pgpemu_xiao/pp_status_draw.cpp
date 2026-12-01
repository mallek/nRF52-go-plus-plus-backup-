#include "pp_status_draw.h"

#if PP_HAS_DISPLAY

#include <stdio.h>
#include <string.h>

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

}  // namespace

int16_t ppStatusLinesTop(int16_t h)
{
  (void)h;
  return 120;
}

int16_t ppStatusLinesHeight(int16_t h)
{
  (void)h;
  return 104;
}

void ppStatusDrawFrame(Adafruit_GFX& g, int16_t w, int16_t h, const char* header, const char* name,
                       const PpMenuColors& c)
{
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

void ppStatusDrawCountdown(Adafruit_GFX& g, int16_t w, int16_t h, uint32_t secs, const PpMenuColors& c)
{
  (void)h;
  char line[24];
  snprintf(line, sizeof(line), "sleep in %02u:%02u", static_cast<unsigned>(secs / 60),
           static_cast<unsigned>(secs % 60));
  centerText(g, w, c, line, 150, 2, c.accent);
}

void ppStatusDrawLines(Adafruit_GFX& g, int16_t w, int16_t h, int link, bool countdown, uint32_t secs,
                       uint16_t caught, uint16_t fled, uint16_t spun, const char* lastEvent,
                       uint16_t lastEventColor, const PpMenuColors& c)
{
  (void)h;
  g.fillRect(0, ppStatusLinesTop(h), w, ppStatusLinesHeight(h), c.bg);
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
  (void)h;
  if (first) {
    g.fillRect(0, top, w, bandH, c.bg);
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
  (void)h;
  g.fillScreen(c.bg);
  centerText(g, w, c, "SWITCHING TO", 80, 2, c.dim);
  centerText(g, w, c, name, 110, 4, c.accent);
  centerText(g, w, c, "then pair it in GO", 160, 2, c.fg);
}

#endif  // PP_HAS_DISPLAY
