#pragma once

#include <stdint.h>

#include "pp_board.h"

#if PP_HAS_DISPLAY

#include <Adafruit_GFX.h>

// The screen the display code draws on. One backend per board implements it
// (pp_screen_clue.cpp for the CLUE); the display code names no panel.

// RGB565 colors the display code uses by name (the ST77XX values).
namespace PpColor {
constexpr uint16_t Black = 0x0000;
constexpr uint16_t White = 0xFFFF;
constexpr uint16_t Green = 0x07E0;
constexpr uint16_t Red = 0xF800;
constexpr uint16_t Cyan = 0x07FF;
constexpr uint16_t Yellow = 0xFFE0;
}  // namespace PpColor

// Pixels at each edge that touch or a rounded corner can make hard to use.
struct PpInsets {
  int16_t left;
  int16_t top;
  int16_t right;
  int16_t bottom;
};

class PpScreen {
 public:
  // Panel up and ready to draw. The backlight is left as the board has always
  // had it at boot (the CLUE lights it at once); a board that can dim may leave
  // it off, and the display code lights it at its level once the first screen
  // is shown. False if there is no panel.
  virtual bool begin() = 0;
  virtual int16_t width() const = 0;
  virtual int16_t height() const = 0;
  // Draw here, then present() the rectangle that changed.
  virtual Adafruit_GFX& gfx() = 0;
  // Shows a rectangle of gfx() on the panel. A no-op when gfx() is the panel.
  virtual void present(int16_t x, int16_t y, int16_t w, int16_t h) = 0;
  // True when gfx() is an off-screen canvas (present() is needed).
  virtual bool buffered() const = 0;
  // Puts the controller to sleep; the caller drops the light first.
  virtual void sleepPanel() = 0;
  // Wakes the controller (waiting out the panel's own timings). The panel's
  // memory may be lost on wake (the CLUE keeps it, the 1.47 does not), so the
  // caller must redraw and present the whole screen before turning the light
  // on.
  virtual void wakePanel() = 0;
  // 0 off, 255 full. Boards without dimming treat any level above 0 as on.
  virtual void backlight(uint8_t level) = 0;
  // A finger on the screen, in screen coordinates. Always false without touch.
  virtual bool readTouch(int16_t& x, int16_t& y) = 0;
  virtual PpInsets safeInsets() const = 0;
  // Puts a w x h RGB565 block on the visible screen at once (no present()),
  // clipped to the screen. It bypasses the buffer: on a buffered screen do not
  // mix it with gfx() drawing and present() over the same area, or present()
  // puts the buffer's older pixels back over it.
  virtual void drawRGBBitmap(int16_t x, int16_t y, const uint16_t* px, int16_t w, int16_t h) = 0;
  // The whole screen black, visible at once.
  virtual void fillScreenBlack() = 0;

 protected:
  ~PpScreen() = default;
};

// The board's screen. Defined by the board's backend.
PpScreen& ppScreen();

#endif  // PP_HAS_DISPLAY
