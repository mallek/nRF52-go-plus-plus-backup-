#pragma once
// Tracks: what a pet with rich art does for each state of the catch streak. One default
// track serves every creature with whatever animations it has; a creature can have its
// own row that changes some states.
// Pure: tables and lookups only.

#include <stdint.h>

#include "pp_gachi_stage.h"   // PpAnimRole

enum PpTrackState : uint8_t {
  // Stances: what the pet does between events at each level of the streak.
  PP_TS_CALM, PP_TS_L1, PP_TS_L2, PP_TS_L3, PP_TS_L4,
  // Played once when a level is reached.
  PP_TS_STEP1, PP_TS_STEP2, PP_TS_STEP3, PP_TS_STEP4,
  PP_TS_EXTRA,          // the extra hop at the top level
  PP_TS_BROKEN_SMALL,   // a flee ended a short streak
  PP_TS_BROKEN_BIG,     // ... a longer one
  PP_TS_BROKEN_FAINT,   // ... a long one
  PP_TS_COOLED,         // the streak went quiet
  PP_TS_SPIN_LOOK,      // a spin: looks up at the disk
  PP_TS_SPIN_GOT,       // ... and got a berry
  PP_TS_SPIN_FULL,      // ... and had no room
  PP_TS_COUNT
};

enum : uint8_t {
  PP_TF_STAND = 1,      // a stance that stays put (no stroll)
  PP_TF_NO_ALERT = 2,   // in this stance a nearby Pokemon gets no "!"
  PP_TF_NO_SPIN = 4,    // in this stance a spin gets no reaction from the pet
  PP_TF_FLOP = 8        // a broken streak with nothing sad to play: the plain flop
};

struct PpTrackPlay {
  uint8_t role;        // a PpAnimRole, or PP_ROLE_NONE: nothing full-body
  uint8_t times;       // how often a one-shot plays
  uint8_t flags;       // PP_TF_*, for stances
  const char* anim;    // the animation to prefer within the role, or nullptr: any
};

struct PpTrack;

// The creature's own track, or the default one. Never nullptr.
const PpTrack* ppTrackFor(const char* artSet, uint16_t artNumber);
// What plays for `state`, given the roles the pet has an animation for (bit n = PpAnimRole
// n). A row's own choice is used when the pet has its role; else the default track's list
// for the state, first role the pet has; else nothing. nullptr is the default track.
PpTrackPlay ppTrackResolve(const PpTrack* track, PpTrackState state, uint32_t rolesHad);
