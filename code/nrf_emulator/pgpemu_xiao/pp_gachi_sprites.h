#pragma once

#include <stdint.h>

#include "pp_gachi_pack.h"   // PpPack, PpCreature, PpGachiAnim, PpGachiSprite
#include "pp_gachi_stage.h"

// The active pack for everything that draws or lists. Pure: no Arduino, no allocation.
// The pack passed to ppGachiSetActivePack must stay alive and unmoved while it is active
// (the sketch passes a pack inside its static session).
void ppGachiSetActivePack(const PpPack* pack);  // nullptr = none. Forgets the art of both roles.
const PpPack& ppGachiActivePack();              // a cleared pack when there is none
bool ppGachiCreature(PpCreatureId dex, PpCreature& out);   // a record of the active pack, by value

// The game shows at most two creatures at once. PET is the current pet, anywhere it is drawn: the stage,
// cards, its side of a battle. GUEST is the one other creature: the opponent in a battle, the form being left
// during an evolve. Only Idle is ever asked of a guest.
enum PpArtRole : uint8_t { PP_ART_PET, PP_ART_GUEST, PP_ART_ROLE_COUNT };

// The art for a role. With shiny set and no shiny art, the normal art. nullptr when the active pack has no
// such creature. The pointer is good until the next call for the same role with another creature or shiny
// flag, or until the active pack changes.
const PpGachiSprite* ppGachiSpriteFor(PpArtRole role, PpCreatureId dex, bool shiny);

// The animation to draw: the one asked for, or Idle when it is missing.
// nullptr when the sprite is null or has no Idle either.
const PpGachiAnim* ppGachiSpriteAnim(const PpGachiSprite* sprite, PpStageAnim anim);

// Fills the stage's timing table for a sprite (all zero frames for nullptr).
void ppGachiSpriteTimings(const PpGachiSprite* sprite, PpStageTimings& out);

// The largest whole-number scale (1 to 8) at which every creature of a pack, in every
// animation and its shiny art, fits a box: twice its widest reach from the frame's
// centre in boxW, its height above the ground line in boxH. One scale for the whole
// pack, so no creature is tuned on its own. 0 when the pack has no art or nothing fits.
// A roster pack (no pictures of its own) gets the scale it names, else 3, made smaller
// only if the stand-in would not fit; its rich art is drawn at that scale.
uint8_t ppGachiPackFitScale(const PpPack& p, int16_t boxW, int16_t boxH);
