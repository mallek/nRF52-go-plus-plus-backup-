#pragma once

#include "pp_gachi_logic.h"
#include "pp_gachi_pack.h"

// State the PC preview stubs for pp_identity.h, pp_settings.h and pp_gachi.h
// answer from. The preview code sets these before it builds a menu view.
extern PpGachiState gStubGachi;
extern bool gStubGachiEnabled;
extern bool gStubDemoAvailable;                  // the Demo row of PokeGachi > Settings shows

// The packs the menu lists (the pack list page, the Pack row, "no pack"). The active pack the
// drawing code reads is the real one set through ppGachiSetActivePack; these only feed the menu.
static constexpr uint8_t STUB_MAX_PACKS = 4;
extern bool gStubGachiAvailable;                 // false: a build with no packs
extern uint8_t gStubPackCount;
extern uint8_t gStubPackActive;
void stubSetPack(uint8_t index, const char* name, uint8_t raised, uint8_t total);
