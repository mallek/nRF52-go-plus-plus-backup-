#pragma once
// The scripted demo: a fixed list of GO events, about 75 seconds, that shows the pet's
// whole catch streak for a recording. The display plays it on the stage only: nothing in
// it reaches the game or the save.
// Pure: a table and its lookups.

#include <stdint.h>

#include "pp_feedback_logic.h"

// The stage's and the art picks' random state at the start, so every run looks the same.
static constexpr uint32_t PP_DEMO_SEED = 0x5EED1234;

struct PpDemoStep {
  uint32_t atMs;            // from the start of the demo
  PpFeedbackEvent event;    // PP_FEEDBACK_NONE: the end
  bool berry;               // for a spin: the pantry had room
};

uint16_t ppDemoStepCount();
// Sorted by atMs; the last one is the end. Past the last: the end.
const PpDemoStep& ppDemoStepAt(uint16_t i);
