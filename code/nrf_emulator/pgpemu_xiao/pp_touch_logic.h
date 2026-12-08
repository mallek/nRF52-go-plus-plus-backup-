#pragma once

#include <stdint.h>

// Tap detection and touch zones. Pure: no Arduino, no hardware. Compiled into the
// sketch and also by the host tests in tests/touch/.
//
// The caller polls the touch controller and feeds each sample to ppTouchUpdate.
// A tap is reported once, on release. Time uses unsigned subtraction, so a wrap of
// the 32-bit millisecond clock does not matter.

struct PpTouchZone {
  int16_t x, y, w, h;
  uint8_t id;  // 0 means "none" and is never used for a zone
};

struct PpTouchSample {
  bool down;
  int16_t x, y;
};

struct PpTouchState {
  uint8_t phase;  // 0 = finger up, 1 = finger down
  bool moved;     // the finger left the slop radius while down
  uint32_t downAt, lastChangeAt;
  int16_t x0, y0;  // press point
  int16_t x1, y1;  // last point seen while down (the release point after a release)
};

struct PpTouchTap {
  int16_t x, y;  // the press point
};

static constexpr uint32_t PP_TOUCH_DEBOUNCE_MS = 30;
static constexpr uint32_t PP_TOUCH_TAP_MAX_MS = 600;
static constexpr int16_t PP_TOUCH_SLOP_PX = 14;

void ppTouchReset(PpTouchState& s);

// True once, on release, when the finger was down at least the debounce time, up
// within the tap time, and never moved more than the slop from the press point.
bool ppTouchUpdate(PpTouchState& s, const PpTouchSample& sample, uint32_t now, PpTouchTap& tap);

// The id of the zone holding the point (edges inclusive of x..x+w-1), or 0 for none.
uint8_t ppTouchZoneAt(const PpTouchZone* zones, uint8_t n, int16_t x, int16_t y);

// True only when both points hit the same non-zero zone. The caller uses this on the
// press point (the tap) and the release point (PpTouchState x1,y1) to reject a tap
// that did not stay in its zone.
bool ppTouchSameZone(const PpTouchZone* zones, uint8_t n, int16_t x0, int16_t y0, int16_t x1, int16_t y1);

// A tap acts only if the screen is lit AND a button started that lit period.
bool ppTouchMayAct(bool screenLit, bool litByButton);
