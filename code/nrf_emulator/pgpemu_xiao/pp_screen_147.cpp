#include "pp_screen.h"

#if PP_BOARD_XIAO147 && PP_HAS_DISPLAY

#include <Adafruit_GFX.h>
#include <new>

#include "pp_gachi_layout.h"
#include "pp_lcd147.h"

static_assert(PP_HAS_SCREEN_BUFFER == 1, "the 1.47 screen draws into a canvas: PP_HAS_SCREEN_BUFFER must be 1");
static_assert(PP_SAFE_MARGIN_147 == PP_GACHI_TALL_MARGIN,
              "the tall layout's margin must be the 1.47's safe margin");

// The XIAO 1.47" 172x320 touch panel, through Jack's driver (pp_lcd147.h).
//
// gfx() is a full-screen GFXcanvas16 (110,080 bytes, on the heap) that
// present() pushes to the panel, because the driver opens a transaction for
// every fillRect and blit: drawing text and sprites straight to the panel
// would be thousands of them per screen. If the canvas cannot be allocated,
// gfx() draws straight to the panel instead (slow, but it works) and
// buffered() is false.
//
// begin() leaves the backlight OFF, unlike the CLUE: the display code lights it
// itself once the first screen is drawn, so the panel's power-on contents are
// never seen.

namespace {

static constexpr int16_t kW = 172;
static constexpr int16_t kH = 320;
static_assert(kW == PP_UI_W && kH == PP_UI_H, "the driver's screen size");

static PPLcd147 lcd;
// True once the driver's begin() has run: nothing reaches the panel before.
static bool lcdBegun = false;

// Clips a rectangle to the screen. False when nothing of it is left (or w or h
// is not positive).
static bool clipToScreen(int16_t& x, int16_t& y, int16_t& w, int16_t& h)
{
  if (w <= 0 || h <= 0) {
    return false;
  }
  int32_t x0 = x < 0 ? 0 : x;
  int32_t y0 = y < 0 ? 0 : y;
  int32_t x1 = static_cast<int32_t>(x) + w;
  int32_t y1 = static_cast<int32_t>(y) + h;
  if (x1 > kW) {
    x1 = kW;
  }
  if (y1 > kH) {
    y1 = kH;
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

// Pushes the clipped part of a w x h block whose rows are `stride` pixels
// apart: one blit when whole rows are contiguous, else one per row.
static void blitClipped(int16_t x, int16_t y, int16_t w, int16_t h, const uint16_t* px, int32_t stride)
{
  int16_t cx = x;
  int16_t cy = y;
  int16_t cw = w;
  int16_t ch = h;
  if (px == nullptr || !clipToScreen(cx, cy, cw, ch)) {
    return;
  }
  const uint16_t* first = px + static_cast<int32_t>(cy - y) * stride + (cx - x);
  if (cw == stride) {
    lcd.blit(cx, cy, cw, ch, first);
    return;
  }
  for (int16_t row = 0; row < ch; ++row) {
    lcd.blit(cx, static_cast<int16_t>(cy + row), cw, 1, first + static_cast<int32_t>(row) * stride);
  }
}

// Straight to the panel, for when there is no canvas. Every Adafruit_GFX
// primitive ends in drawPixel or fillRect (or the fast lines and fillScreen,
// which go to fillRect), and the driver clips fillRect to the screen.
class PpDirectGfx : public Adafruit_GFX {
 public:
  PpDirectGfx() : Adafruit_GFX(kW, kH) {}

  void drawPixel(int16_t x, int16_t y, uint16_t color) override
  {
    if (!lcdBegun || x < 0 || y < 0 || x >= kW || y >= kH) {
      return;
    }
    lcd.fillRect(x, y, 1, 1, color);
  }

  void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color) override
  {
    if (!lcdBegun) {
      return;
    }
    if (w < 0) {
      x = static_cast<int16_t>(x + w + 1);
      w = static_cast<int16_t>(-w);
    }
    if (h < 0) {
      y = static_cast<int16_t>(y + h + 1);
      h = static_cast<int16_t>(-h);
    }
    lcd.fillRect(x, y, w, h, color);
  }

  void drawFastHLine(int16_t x, int16_t y, int16_t w, uint16_t color) override
  {
    fillRect(x, y, w, 1, color);
  }

  void drawFastVLine(int16_t x, int16_t y, int16_t h, uint16_t color) override
  {
    fillRect(x, y, 1, h, color);
  }

  void fillScreen(uint16_t color) override
  {
    if (!lcdBegun) {
      return;
    }
    lcd.fillRect(0, 0, kW, kH, color);
  }
};

static PpDirectGfx direct;
// The canvas object lives here; its pixels are on the heap. Placement new, so
// a failed allocation is seen through getBuffer() rather than a throwing new.
alignas(GFXcanvas16) uint8_t canvasStore[sizeof(GFXcanvas16)];

class PpScreen147 : public PpScreen {
 public:
  bool begin() override
  {
    lcd.begin();
    lcdBegun = true;
    if (canvas_ != nullptr) {
      // A repeated begin(): the panel is black again, so is the canvas.
      canvas_->fillScreen(PpColor::Black);
    }
    if (canvas_ == nullptr && !noCanvas_) {
      GFXcanvas16* c = new (canvasStore) GFXcanvas16(kW, kH);
      if (c->getBuffer() != nullptr) {
        canvas_ = c;
        canvas_->setTextWrap(false);
      } else {
        c->~GFXcanvas16();
        noCanvas_ = true;
        Serial.println("Display: no canvas");
      }
    }
    direct.setTextWrap(false);
    // The panel's memory is not cleared at start-up; make it black so lighting
    // it early can show nothing else. The new canvas is already zero (black).
    lcd.fillRect(0, 0, kW, kH, PpColor::Black);
    return true;
  }

  int16_t width() const override
  {
    return kW;
  }

  int16_t height() const override
  {
    return kH;
  }

  Adafruit_GFX& gfx() override
  {
    if (canvas_ != nullptr) {
      return *canvas_;
    }
    return direct;
  }

  void present(int16_t x, int16_t y, int16_t w, int16_t h) override
  {
    if (canvas_ == nullptr) {
      return;
    }
    // The canvas is the whole screen, so its rows are kW pixels apart. Clip
    // first, so the source is read from the clipped rectangle.
    if (!clipToScreen(x, y, w, h)) {
      return;
    }
    blitClipped(x, y, w, h, canvas_->getBuffer() + static_cast<int32_t>(y) * kW + x, kW);
  }

  bool buffered() const override
  {
    return canvas_ != nullptr;
  }

  void sleepPanel() override
  {
    // The driver drops the backlight first and remembers when it slept.
    lcd.sleep();
  }

  void wakePanel() override
  {
    // The driver waits out the 120 ms after Sleep In and restarts the
    // controller (about 270 ms). Its memory is not kept, so put the last frame
    // back from the canvas (or black without one); the caller still redraws
    // and presents the whole screen before lighting it.
    lcd.wake();
    if (canvas_ != nullptr) {
      present(0, 0, kW, kH);
    } else {
      lcd.fillRect(0, 0, kW, kH, PpColor::Black);
    }
  }

  void backlight(uint8_t level) override
  {
    lcd.backlight(level);
  }

  bool readTouch(int16_t& x, int16_t& y) override
  {
    if (!lcdBegun) {
      return false;
    }
    return lcd.touchRead(x, y);
  }

  PpInsets safeInsets() const override
  {
    return PpInsets{ PP_SAFE_MARGIN_147, PP_SAFE_MARGIN_147, PP_SAFE_MARGIN_147, PP_SAFE_MARGIN_147 };
  }

  void drawRGBBitmap(int16_t x, int16_t y, const uint16_t* px, int16_t w, int16_t h) override
  {
    if (!lcdBegun) {
      return;
    }
    // The driver drops a rectangle that is partly off screen, so clip here.
    blitClipped(x, y, w, h, px, w);
  }

  void fillScreenBlack() override
  {
    if (!lcdBegun) {
      return;
    }
    if (canvas_ != nullptr) {
      canvas_->fillScreen(PpColor::Black);
    }
    lcd.fillRect(0, 0, kW, kH, PpColor::Black);
  }

 private:
  GFXcanvas16* canvas_ = nullptr;
  bool noCanvas_ = false;
};

static PpScreen147 screen;

}  // namespace

PpScreen& ppScreen()
{
  return screen;
}

#endif  // PP_BOARD_XIAO147 && PP_HAS_DISPLAY
