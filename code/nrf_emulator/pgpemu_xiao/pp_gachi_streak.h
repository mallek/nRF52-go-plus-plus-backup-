#pragma once
// The catch streak: catches in a row with no flee. A flee breaks it; a quiet stretch
// cools it off. It lives in memory only and gives nothing in the game: the pet on the
// stage shows it.
// Pure: no Arduino, no clock. The caller passes `now` in milliseconds; all time math is
// safe across the 32-bit wrap.

#include <stdint.h>

#include "pp_feedback_logic.h"

static constexpr uint32_t PP_STREAK_COOL_MS = 75000;

enum PpStreakEnd : uint8_t { PP_STREAK_ON, PP_STREAK_BROKEN, PP_STREAK_COOLED };

struct PpStreak {
  uint16_t count;
  uint32_t lastCatchAt;
};

void ppStreakInit(PpStreak& s);
// CAUGHT: one more (the count stops at 65535); when the last catch was PP_STREAK_COOL_MS
// or more ago the old streak is over first: COOLED, `ended` is the count it had, and the
// count is 1. FLED with a streak running: BROKEN, `ended`
// is the count it had, and the count is 0. DISCONNECTED: the count is 0, silently.
// Anything else changes nothing. `ended` is set only when the result is not ON.
PpStreakEnd ppStreakOnEvent(PpStreak& s, PpFeedbackEvent event, uint32_t now, uint16_t& ended);
// A running streak with no catch for PP_STREAK_COOL_MS: COOLED, `ended` is the count it
// had, and the count is 0.
PpStreakEnd ppStreakTick(PpStreak& s, uint32_t now, uint16_t& ended);
// The ladder: 0 for no streak, 1 for 1, 2 for 2 to 3, 3 for 4 to 6, 4 for 7 and up.
uint8_t ppStreakLevel(uint16_t count);
// At the top level the pet hops once more on catch 12, 17, 22 and so on.
bool ppStreakExtraHop(uint16_t count);
