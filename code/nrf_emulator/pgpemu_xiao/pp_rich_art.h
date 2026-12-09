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
// The pet on the stage and where its art is: the set and number its pack names, and how
// far from its centre an animation may reach, in art pixels, at the pack's scale. A
// creature id of 0 or an empty set: none. A change drops the art at once; the new pet's
// art follows when its file is on the chip.
// nextNumber is the art number of the form the pet evolves into (0: none); its file is kept
// on the chip beside the pet's, so an evolve away from the card still has its art.
void ppRichArtWant(PpCreatureId creature, const char* set, uint16_t number, bool shiny, uint8_t maxReach,
                   uint16_t nextNumber = 0, bool nextShiny = false);
// Every loop pass: a few milliseconds of copying or checking at most. True when the art
// just became ready, so the caller refills its stage timings.
bool ppRichArtUpdate();
// Fills the role entries of a stage timing table (zero frames when there is no art).
void ppRichArtTimings(PpStageTimings& out);
// Tell it the role of each pose, and whether the stage is quiet (no reaction or moment
// playing). True when the caller should refill its stage timings.
bool ppRichArtPosed(uint8_t role, bool quiet);
// The animation and sprite to draw for a role of this pet, or nullptr: draw the pack's.
const PpGachiAnim* ppRichArtAnim(PpCreatureId dex, bool shiny, uint8_t role, uint8_t facing, bool& mirror);
const PpGachiSprite* ppRichArtSprite();
const uint8_t* ppRichArtLift();
// The art is being played. With it: the roles the pet has an animation for (bit n is
// PpAnimRole n), and asking for one animation by name within a role (false when the pet
// lacks it or the role is on screen; on true the caller refills its stage timings).
bool ppRichArtOn();
uint32_t ppRichArtRolesHad();
bool ppRichArtPrefer(uint8_t role, const char* name);
// Starts the animation picks over from a seed (a run that must repeat). The caller refills
// its stage timings.
void ppRichArtReseed(uint32_t seed);
// For the serial status text. state: 0 no art wanted, 1 being checked or copied, 2 ready,
// 3 none for this pet (the order of PpDiagArt).
struct PpRichArtInfo {
  bool flash;
  bool card;
  uint8_t state;
  uint16_t number;
  bool shiny;
  uint16_t nextNumber;
  bool nextReady;
};
void ppRichArtInfo(PpRichArtInfo& out);
// Around System OFF: the chip into its deep power-down, and back if the sleep failed.
void ppRichArtPowerDown();
void ppRichArtResume();
