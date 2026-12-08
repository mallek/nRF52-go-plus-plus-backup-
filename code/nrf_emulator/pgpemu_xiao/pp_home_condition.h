#pragma once
// Pure logic: the lasting conditions the tall home screen shows (Pokemon storage full,
// no balls, a likely full bag) and the power-off countdown text. A condition is a state, not a message:
// it stays through every sleep and wake of the screen until the event that clears it.
// Kept in RAM only, so a reboot clears them.

#include <stddef.h>
#include <stdint.h>

#include "pp_feedback_logic.h"

enum PpHomeCondition : uint8_t { PP_COND_NONE, PP_COND_BOX_FULL, PP_COND_NO_BALLS, PP_COND_BAG_FULL };

// Turned-down spins in a row (no working spin between) that make a full bag likely.
static constexpr uint8_t PP_BAG_FULL_SPIN_DOWNS = 3;

struct PpHomeConditions {
  bool boxFull;    // set by the storage-full signal; cleared by the next catch or flee
  bool noBalls;    // set by the out-of-balls signal; cleared by the next catch
  // The game sends no bag-full signal of its own. With a full bag every stop ends in a
  // single 10 FF FF write right after the press (seen 2026-12-07: stop-passed, every
  // stop); a turned-down spin (spin-failed) also happens with room in the bag. Either
  // counts as a spin that gave nothing; PP_BAG_FULL_SPIN_DOWNS in a row make it a guess
  // worth showing ("BAG FULL?"); one working spin clears it.
  uint8_t spinDowns;
  bool bagFull;
};

void ppHomeConditionsInit(PpHomeConditions& c);
// Applies a catcher event. True when what is shown changed.
bool ppHomeConditionsOnEvent(PpHomeConditions& c, PpFeedbackEvent event);
// The one to show: storage full, then no balls, then the bag (the guess) last.
PpHomeCondition ppHomeConditionShown(const PpHomeConditions& c);
// The red line for a condition: "BOX FULL", "NO BALLS", "BAG FULL?", or "" for none.
const char* ppHomeConditionText(PpHomeCondition cond);
// The tall status screen's LAST line for the text screen's last event ("caught!",
// "spun", ...): "CAUGHT ONE", "SPUN A STOP", ... Unknown texts come back as they are;
// an empty one is "PHONE LOST" while the phone is gone, else "".
const char* ppStatusEventText(const char* lastEvent, bool phoneLost);
// "OFF IN 4:59": minutes, then seconds with two digits.
void ppHomeCountdownText(char* buf, size_t cap, uint32_t secondsLeft);
