#pragma once

#include <stdint.h>

#include "pp_feedback_logic.h"
#include "pp_gachi_battle.h"
#include "pp_gachi_logic.h"
#include "pp_gachi_pack.h"

// PokeGachi game glue: the live state, its flash file and the catcher event intake.
// Files on InternalFS, one pair per pack: /g-<pack id>.bin (the save) and /g-<pack id>.new
// (the save being written). The old /gachi.bin and /gachi.new are never touched.
// Per device: an identity switch and a factory reset both keep them.
//
// Call ppGachiBegin() after ppSettingsBegin(). Everything here runs from loop(), never
// from a BLE callback: events arrive through the feedback queue.
void ppGachiBegin();                          // open the baked packs, load or start fresh the game of the chosen one
void ppGachiOnEvent(PpFeedbackEvent event);   // from the loop() dispatch in pp_feedback.cpp
PpGachiGrant ppGachiLastGrant();              // what the most recent ppGachiOnEvent granted
// every loop(). dark: the screen is off. Runs the saves that are due: a menu action's when
// the screen goes dark (10 minutes at most), catcher grants every 30 minutes.
void ppGachiUpdate(uint32_t now, bool dark);
void ppGachiFlush();                          // save now if anything is unsaved

bool ppGachiAvailable();                      // at least one pack opened at boot
bool ppGachiEnabled();                        // the pokegachi setting, and a pack to play
void ppGachiSetEnabled(bool on);              // sets the setting; flushes
const PpGachiState& ppGachiState();
bool ppGachiUnsaved();                        // something changed since the last save (for the status text)

// With PokeGachi off these change nothing and return PP_GACHI_NO_PET.
PpGachiResult ppGachiDoFeed();                // each asks for a save soon when it changed anything
PpGachiResult ppGachiDoPlay();
PpGachiResult ppGachiDoAdvance();
// Where the pet lives (play moves it); out of range is ignored. Asks for a save soon.
void ppGachiSetLocation(uint8_t location);
bool ppGachiBattleOpponent(PpCreatureId& dex);     // the oldest waiting opponent; false with no pet or none waiting
PpGachiPick ppGachiOpponentPick();            // a random pick for the opponent
void ppGachiBattleFinish(bool won);           // applies the result, asks for a save soon
void ppGachiAckArrival();                     // clears arrivalPending, saves
void ppGachiResetGame();                      // fresh game, saves
// For testing over serial: makes the pet another creature of the pack, as it is otherwise.
// False with no pet or an id the pack does not have. Saves at once.
bool ppGachiDebugSetPet(PpCreatureId creature, bool shiny);

// Packs. Build order is the order of the generated header.
uint8_t ppGachiPackCount();
const PpPack& ppGachiPackAt(uint8_t index);      // a cleared pack past the end
uint8_t ppGachiActivePackIndex();                // 0 when there are no packs
// True when the active pack changed. Saves the game being left and loads the other at once;
// remembers the choice in the settings. False (nothing changed) when the save fails.
bool ppGachiSwitchPack(uint8_t index);
bool ppGachiPackDex(uint8_t index, uint16_t& raised, uint16_t& total);   // Pokedex count of any pack in the build
