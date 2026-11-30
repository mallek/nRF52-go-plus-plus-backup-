#pragma once

#include <stddef.h>
#include <stdint.h>

#include "pp_gachi_logic.h"
#include "pp_gachi_pack.h"

// PokeGachi session: the opened packs, the active one and its game, with saves behind a
// small store interface so switching is host tested. Pure: no Arduino, no allocation.
// Compiled into the sketch and also by the host tests in tests/gachi/.

static constexpr uint8_t PP_GACHI_MAX_PACKS = 4;

// Where save records live. The device keeps them in files; tests keep them in memory.
struct PpGachiStore {
  size_t (*load)(void* ctx, const char* packId, uint8_t* out, size_t cap);     // bytes read; 0 when there is none
  bool (*save)(void* ctx, const char* packId, const uint8_t* record, size_t n);
  void* ctx;
};

struct PpGachiSession {
  PpPack packs[PP_GACHI_MAX_PACKS];
  uint8_t packCount;
  uint8_t active;              // index into packs; meaningful when packCount > 0
  PpGachiState game;           // the active pack's game
  bool dirty;                  // game has changes the store does not have
  bool saveSoon;               // a menu action changed it: save at the next quiet screen
  uint32_t dirtySince;         // millis when it became dirty
  uint32_t soonSince;          // millis when saveSoon was set
};

void ppSessionInit(PpGachiSession& s);
// Opens and adds a pack. False (nothing added) when it does not open, the list is full, or its id is already there.
bool ppSessionAddPack(PpGachiSession& s, const PpPackSource& src);
// Makes the pack named wantId active, or the first pack when wantId is empty or not in the build, and loads
// its game (a fresh game seeded by seed when the store has none or it does not read). False with no packs.
// A game that came fresh because there was nothing to read is not dirty.
bool ppSessionStart(PpGachiSession& s, const char* wantId, const PpGachiStore& store, uint32_t seed);
const PpPack& ppSessionPack(const PpGachiSession& s);        // the active pack; a cleared pack when there is none
bool ppSessionSave(PpGachiSession& s, const PpGachiStore& store);      // writes the game; clears dirty on success
// Marks the game changed at `now`. soon: a menu action, saved at the next quiet screen (or after
// PP_GACHI_SOON_SAVE_MS at most). Otherwise (catcher grants) it waits PP_GACHI_GRANT_SAVE_MS.
void ppSessionMarkDirty(PpGachiSession& s, uint32_t now, bool soon);
// True when a dirty game should be written now. quiet: the screen can stall for a save unseen
// (a still menu, or the screen dark). A flash save stalls the loop for a moment.
bool ppSessionSaveDue(const PpGachiSession& s, uint32_t now, bool quiet);
// After a failed save: stays dirty, and the retry waits a whole grant interval from `now`.
void ppSessionSaveFailed(PpGachiSession& s, uint32_t now);
// Saves the current game (even when not dirty), then loads pack `index`. False, with nothing changed, when
// index is bad or already active, or when the save fails.
bool ppSessionSwitch(PpGachiSession& s, uint8_t index, const PpGachiStore& store, uint32_t seed);
// Pokedex count of any pack in the build without making it active. For the active pack it reads the live game.
bool ppSessionDexCount(const PpGachiSession& s, uint8_t index, const PpGachiStore& store, uint8_t& raised, uint8_t& total);
void ppSessionResetGame(PpGachiSession& s);                  // the active pack's game only; sets dirty
