#pragma once

#include <stdint.h>

#include "pp_board.h"

#if PP_HAS_DISPLAY

#include <Adafruit_GFX.h>

// A w x h window into another Adafruit_GFX: drawing at (x, y) here lands at
// (x + dx, y + dy) in `base`, and nothing outside the window is drawn. The
// pet stage uses it to draw at its own origin into a full-screen canvas.
// Every Adafruit_GFX primitive ends in one of the calls below (writePixel,
// writeFillRect and the writeFast lines forward to them in Adafruit_GFX), so
// all of them are offset and clipped. The offset may be negative.
class PpOffsetGfx : public Adafruit_GFX {
 public:
  PpOffsetGfx(Adafruit_GFX& base, int16_t dx, int16_t dy, int16_t w, int16_t h)
      : Adafruit_GFX(w, h), base_(base), dx_(dx), dy_(dy)
  {
  }

  void drawPixel(int16_t x, int16_t y, uint16_t color) override
  {
    if (x < 0 || y < 0 || x >= width() || y >= height()) {
      return;
    }
    base_.drawPixel(static_cast<int16_t>(x + dx_), static_cast<int16_t>(y + dy_), color);
  }

  void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color) override
  {
    if (!clip(x, y, w, h)) {
      return;
    }
    base_.fillRect(static_cast<int16_t>(x + dx_), static_cast<int16_t>(y + dy_), w, h, color);
  }

  void drawFastHLine(int16_t x, int16_t y, int16_t w, uint16_t color) override
  {
    int16_t h = 1;
    if (!clip(x, y, w, h)) {
      return;
    }
    base_.drawFastHLine(static_cast<int16_t>(x + dx_), static_cast<int16_t>(y + dy_), w, color);
  }

  void drawFastVLine(int16_t x, int16_t y, int16_t h, uint16_t color) override
  {
    int16_t w = 1;
    if (!clip(x, y, w, h)) {
      return;
    }
    base_.drawFastVLine(static_cast<int16_t>(x + dx_), static_cast<int16_t>(y + dy_), h, color);
  }

  // Adafruit_GFX::drawRGBBitmap is not virtual: these serve calls made on a
  // PpOffsetGfx. Calls through an Adafruit_GFX& draw pixel by pixel, which
  // drawPixel above clips.
  using Adafruit_GFX::drawRGBBitmap;
  void drawRGBBitmap(int16_t x, int16_t y, const uint16_t* px, int16_t w, int16_t h)
  {
    int16_t cx = x;
    int16_t cy = y;
    int16_t cw = w;
    int16_t ch = h;
    if (px == nullptr || w <= 0 || h <= 0 || !clip(cx, cy, cw, ch)) {
      return;
    }
    for (int16_t row = 0; row < ch; ++row) {
      const uint16_t* src = px + static_cast<int32_t>(cy - y + row) * w + (cx - x);
      base_.drawRGBBitmap(static_cast<int16_t>(cx + dx_), static_cast<int16_t>(cy + row + dy_),
                          const_cast<uint16_t*>(src), cw, 1);
    }
  }
  void drawRGBBitmap(int16_t x, int16_t y, uint16_t* px, int16_t w, int16_t h)
  {
    drawRGBBitmap(x, y, static_cast<const uint16_t*>(px), w, h);
  }

 private:
  // Sorts a negative width or height and clips the rectangle to the window.
  // False when nothing of it is left.
  // Not inlined: one copy serves every caller.
  __attribute__((noinline)) bool clip(int16_t& x, int16_t& y, int16_t& w, int16_t& h) const
  {
    if (w < 0) {
      x = static_cast<int16_t>(x + w + 1);
      w = static_cast<int16_t>(-w);
    }
    if (h < 0) {
      y = static_cast<int16_t>(y + h + 1);
      h = static_cast<int16_t>(-h);
    }
    int32_t x0 = x < 0 ? 0 : x;
    int32_t y0 = y < 0 ? 0 : y;
    int32_t x1 = static_cast<int32_t>(x) + w;
    int32_t y1 = static_cast<int32_t>(y) + h;
    if (x1 > width()) {
      x1 = width();
    }
    if (y1 > height()) {
      y1 = height();
    }
    if (x1 <= x0 || y1 <= y0) {
      return false;
    }
    x = static_cast<int16_t>(x0);
    y = static_cast<int16_t>(y0);
    w = static_cast<int16_t>(x1 - x0);
    h = static_cast<int16_t>(y1 - y0);
    return true;
  }

  Adafruit_GFX& base_;
  int16_t dx_;
  int16_t dy_;
};

#endif  // PP_HAS_DISPLAY
