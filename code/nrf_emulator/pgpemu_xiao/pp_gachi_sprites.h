#pragma once

#include <stdint.h>

#include "pp_gachi_pack.h"   // PpGachiAnim, PpGachiSprite
#include "pp_gachi_stage.h"

// PokeGachi sprite table. The pixel data comes from a generated header made by
// tools/sprites/gen_sprites.py (gitignored). Without it the table is empty and
// every lookup returns nullptr, so the UI draws a placeholder.
// The sprite for a species; shiny falls back to the normal sprite when the shiny is missing.
// nullptr when the build has no sprite for it (the UI then draws a placeholder).
const PpGachiSprite* ppGachiSpriteFor(uint8_t dex, bool shiny);

// The animation to draw: the one asked for, or Idle when it is missing.
// nullptr when the sprite is null or has no Idle either.
const PpGachiAnim* ppGachiSpriteAnim(const PpGachiSprite* sprite, PpStageAnim anim);

// Fills the stage's timing table for a sprite (all zero frames for nullptr).
void ppGachiSpriteTimings(const PpGachiSprite* sprite, PpStageTimings& out);
