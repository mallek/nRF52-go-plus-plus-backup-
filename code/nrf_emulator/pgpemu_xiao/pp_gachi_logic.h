#pragma once

#include <stdint.h>

#include "pp_feedback_logic.h"
#include "pp_gachi_pack.h"
#include "pp_gachi_tuning.h"

// PokeGachi game state, grants and pet arrival. Pure logic: no Arduino, no
// allocation. Compiled into the sketch and also by the host tests in tests/gachi/.

static constexpr uint16_t PP_GACHI_DEX_BYTES = 160;    // one bit per creature id, 0..PP_CREATURE_ID_MAX
// Where the pet lives (the tall screen's ten locations); 0 is the meadow.
static constexpr uint8_t PP_GACHI_LOCATION_COUNT = 10;

struct PpGachiRetired {
  PpCreatureId dex;
  bool shiny;
  uint16_t battlesWon;
};

struct PpGachiState {
  bool hasPet;
  PpCreatureId petDex;
  PpCreatureId petNext;                       // the form the pet evolves into; 0 = a final form, or not picked yet
  bool petShiny;
  uint8_t nutrition, happiness, experience;   // for the current stage
  uint16_t petBattlesWon;                     // this pet, all stages; saturates
  bool arrivalPending;                        // a new pet the player has not been shown
  uint8_t berries;
  uint8_t opponentCount;
  PpCreatureId opponents[PP_GACHI_OPPONENT_CAP];   // creature ids; [0] is the oldest
  uint8_t dexRaised[PP_GACHI_DEX_BYTES];      // bit = creature id
  uint8_t dexShiny[PP_GACHI_DEX_BYTES];
  uint8_t sanctuaryCount;
  PpGachiRetired sanctuary[PP_GACHI_SANCTUARY_CAP];  // [0] is the oldest
  uint32_t rng;                               // xorshift32 state, never 0
  uint8_t location;                           // where the pet lives, 0..PP_GACHI_LOCATION_COUNT-1; play moves it
};

enum PpGachiGrant : uint8_t {
  PP_GACHI_GRANT_NONE,
  PP_GACHI_GRANT_BERRY,
  PP_GACHI_GRANT_OPPONENT,
  PP_GACHI_GRANT_PET
};

void ppGachiInit(PpGachiState& st, uint32_t seed);        // a fresh game; seed 0 is replaced by a fixed non-zero value
uint32_t ppGachiRandom(PpGachiState& st, uint32_t n);     // 0..n-1; n == 0 returns 0
// With a pack that is not ok an event grants nothing.
PpGachiGrant ppGachiOnEvent(PpGachiState& st, const PpPack& pack, PpFeedbackEvent event, bool enabled);
// By creature id. An id of 0 or above PP_CREATURE_ID_MAX is never raised and marks nothing.
bool ppGachiDexRaised(const PpGachiState& st, PpCreatureId dex);
bool ppGachiDexShiny(const PpGachiState& st, PpCreatureId dex);
void ppGachiDexMark(PpGachiState& st, PpCreatureId dex, bool shiny);      // sets raised, and shiny when asked
uint16_t ppGachiDexRaisedCount(const PpGachiState& st, const PpPack& pack);
// The nth raised creature of the pack (from 0), in the pack's order. False past the last.
bool ppGachiDexRaisedAt(const PpGachiState& st, const PpPack& pack, uint16_t n, PpCreature& out);   // creatures of the pack that are raised
bool ppGachiDexEmpty(const PpGachiState& st);                        // nothing raised yet
bool ppGachiLineComplete(const PpGachiState& st, const PpPack& pack, uint16_t line);  // every final form of it is raised

enum PpGachiResult : uint8_t {
  PP_GACHI_OK,
  PP_GACHI_NO_PET,
  PP_GACHI_NO_BERRIES,
  PP_GACHI_NUTRITION_FULL,
  PP_GACHI_PLAY_NEED_FOOD,     // no longer returned: play does not wait for the other tracks
  PP_GACHI_PLAY_NEED_BATTLE,   // no longer returned
  PP_GACHI_PLAY_NEED_BOTH,     // no longer returned
  PP_GACHI_PLAY_FULL,          // happiness is full for this stage
  PP_GACHI_NO_OPPONENT,
  PP_GACHI_NOT_READY,
  PP_GACHI_EVOLVED,
  PP_GACHI_RETIRED
};

uint8_t ppGachiNeed(const PpGachiState& st, const PpPack& pack);   // care points for the current stage; 0 with no pet
bool ppGachiReady(const PpGachiState& st, const PpPack& pack);     // pet, and all three tracks >= need
bool ppGachiIsFinalForm(const PpGachiState& st, const PpPack& pack);
// Sets petNext, the form the pet evolves into: 0 with no pet or for a final form, the one
// next form for most creatures, and a random one of them for a creature with several. A
// petNext that is already one of the pet's next forms is kept, so the pick is made once,
// when the pet becomes that creature. The random state moves only for a real choice.
void ppGachiPickNext(PpGachiState& st, const PpPack& pack);
PpGachiResult ppGachiFeed(PpGachiState& st, const PpPack& pack);
PpGachiResult ppGachiPlay(PpGachiState& st, const PpPack& pack);
PpGachiResult ppGachiBattleResult(PpGachiState& st, const PpPack& pack, bool won);
PpGachiResult ppGachiAdvance(PpGachiState& st, const PpPack& pack);    // evolve, or retire a ready final form
void ppGachiReset(PpGachiState& st);               // fresh game, keeps the random state
