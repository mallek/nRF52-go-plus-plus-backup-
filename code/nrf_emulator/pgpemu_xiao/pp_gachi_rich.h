#pragma once
// The rich art of the pet on the stage: which animation each role plays right now, and
// the pixels of the one being drawn. Pure: no Arduino, no allocation. The bytes come from
// an opened PpArt (pp_gachi_art.h), in practice the flash chip.

#include <stdint.h>

#include "pp_gachi_art.h"

// The pixels of one facing of one animation. Animations that need more are never picked.
static constexpr uint32_t PP_RICH_PIXEL_CAP = 16384;

struct PpRich {
  bool on;
  PpArt art;
  uint32_t rng;                                   // never 0
  int16_t current[PP_ROLE_COUNT];                 // animation index per role, -1 = none
  uint16_t ms[PP_ROLE_COUNT][PP_ART_MAX_FRAMES];  // frame times of each role's animation
  uint8_t shown;                                  // the role of the last pose
  uint32_t stale;                                 // roles (bits) owed a new pick
  int16_t cacheAnim;                              // what `pixels` holds, -1 = nothing
  uint8_t cacheFacing;
  uint8_t lift[PP_ART_MAX_FRAMES];                // of the cached animation and facing
  PpGachiAnim view;
  PpGachiSprite sprite;
  uint8_t pixels[PP_RICH_PIXEL_CAP];
};

void ppRichInit(PpRich& r);                       // off
// Opens the art and picks an animation for every role that has one. Animations that reach
// further than `maxReach` art pixels from the pet's centre are never picked. False (and
// off) when the art does not open or has no idle animation to stand on.
bool ppRichAttach(PpRich& r, const PpPackSource& src, uint32_t seed, uint8_t maxReach);
void ppRichDetach(PpRich& r);
// The role entries of a stage timing table: all zero frames when off.
void ppRichTimings(const PpRich& r, PpStageTimings& out);
// Tell it the role of every pose (PP_ROLE_NONE too). A role that stopped being shown gets
// a new animation for its next turn, never the same one twice running. The pick waits for
// `quiet`: while a reaction or a moment plays, the stage still counts in the old
// animation's times. True when a pick changed, so the caller refills the timing table.
bool ppRichShown(PpRich& r, uint8_t role, bool quiet);
// What to draw for a role and facing: the animation (pixels loaded on demand) and the
// sprite that carries its palette. `mirror` comes in as the pose's and goes out false when
// the art has a real facing for that side. nullptr when off or the role has nothing: the
// caller draws the slot.
const PpGachiAnim* ppRichAnim(PpRich& r, uint8_t role, uint8_t facing, bool& mirror);
const PpGachiSprite* ppRichSprite(const PpRich& r);
// For what ppRichAnim last returned: how many art rows each frame is lowered to stand on
// the ground. nullptr when off.
const uint8_t* ppRichLift(const PpRich& r);
const char* ppRichAnimName(const PpRich& r, uint8_t role);   // "" when none
// Starts the picks over from `seed`: every role gets the animation that seed gives it,
// whatever it had. For a run that must repeat. The caller refills its timing table.
void ppRichReseed(PpRich& r, uint32_t seed);
// The roles the pet has an animation for: bit n is PpAnimRole n. 0 when off.
uint32_t ppRichRolesHad(const PpRich& r);
// Makes `name` the role's animation when the pet has it in that role and the role is not
// showing. False otherwise, and nothing changes. The caller refills its timing table.
bool ppRichPrefer(PpRich& r, PpAnimRole role, const char* name);
