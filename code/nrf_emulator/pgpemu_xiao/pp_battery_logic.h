#pragma once

#include <stdint.h>

// Battery smoothing, display hysteresis and icon segments. Pure: no Arduino, no
// hardware. Compiled into the sketch and also by the host tests in tests/battery/.
// The percent curve itself is ppBatteryPercentFromMillivolts in pp_feedback_logic.h.

struct PpBatteryView {
  bool present;     // false: no icon
  uint8_t percent;  // 0..100
  bool charging;
};

// First-order smoothing of the millivolt reading. prevMv 0 means "no reading yet"
// and returns newMv; otherwise (3 * prevMv + newMv) / 4.
uint16_t ppBatterySmooth(uint16_t prevMv, uint16_t newMv);

// Percent shown on screen. Moves only when measured differs from shown by 2 or more,
// or when measured reaches 0 or 100. first returns measured.
uint8_t ppBatteryStablePercent(uint8_t shown, uint8_t measured, bool first);

// Icon fill, 0..4: 0 under 10 percent, 1 under 30, 2 under 55, 3 under 80, else 4.
uint8_t ppBatteryFillSegments(uint8_t percent);
