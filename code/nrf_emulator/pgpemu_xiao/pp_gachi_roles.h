#pragma once
// What each named animation of a rich art file is for, and how it is timed on the stage.
// The files on the card hold the art as it was drawn; everything that may want tuning
// lives here, in the firmware.

#include <stdint.h>

#include "pp_gachi_stage.h"   // PpAnimRole

// The art is timed for a game that draws 60 frames a second; the stage draws about
// twelve. Every frame of an animation shows at least this long, unless its rule keeps
// the art's own times.
static constexpr uint16_t PP_ANIM_MIN_FRAME_MS = 100;

enum : uint8_t {
  PP_ANIM_KEEP_TIMES = 1,   // loops and quick jumps: the art's own frame times
  PP_ANIM_GROUNDED = 2      // every frame is set down on the ground (the art is drawn from above)
};

struct PpAnimRule {
  const char* name;
  uint32_t roles;        // bit n = PpAnimRole n: the roles it plays
  uint32_t fallback;     // roles it plays only when the creature has nothing else for them
  uint16_t holdMs;       // extra time on the last frame, for animations that end in a pose
  uint8_t flags;
};

// The rule for an animation name, or nullptr: the stage has no use for it (yet).
const PpAnimRule* ppAnimRule(const char* name);
