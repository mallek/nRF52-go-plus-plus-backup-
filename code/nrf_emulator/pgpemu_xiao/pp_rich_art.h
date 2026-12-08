#pragma once
// The pet's rich art on the device: its file is copied from the SD card to the flash chip
// and played from there (pp_gachi_art_store.h, pp_gachi_rich.h). On a board without the
// parts every call here does nothing and the pet is drawn from the pack, as always.

#include <stdint.h>

#include "pp_board.h"
#include "pp_gachi_pack.h"
#include "pp_gachi_stage.h"

// Once, after the display is up: starts the flash chip and looks for a card.
void ppRichArtBegin();
// The pet on the stage (dex 0: none). A change drops the art at once; the new pet's art
// follows when its file is on the chip.
void ppRichArtWant(const char* packId, uint8_t dex, bool shiny);
// Every loop pass: a few milliseconds of copying or checking at most. True when the art
// just became ready, so the caller refills its stage timings.
bool ppRichArtUpdate();
// Fills the role entries of a stage timing table (zero frames when there is no art).
void ppRichArtTimings(PpStageTimings& out);
// Tell it the role of each pose, and whether the stage is quiet (no reaction or moment
// playing). True when the caller should refill its stage timings.
bool ppRichArtPosed(uint8_t role, bool quiet);
// The animation and sprite to draw for a role of this pet, or nullptr: draw the pack's.
const PpGachiAnim* ppRichArtAnim(uint8_t dex, bool shiny, uint8_t role, uint8_t facing, bool& mirror);
const PpGachiSprite* ppRichArtSprite();
// Around System OFF: the chip into its deep power-down, and back if the sleep failed.
void ppRichArtPowerDown();
void ppRichArtResume();
