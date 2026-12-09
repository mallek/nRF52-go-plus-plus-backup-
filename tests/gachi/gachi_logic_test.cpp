// Host tests for pp_gachi_logic. Run from tests/gachi (fixtures are ../packs/*.pgpk):
//   bash tests/run.sh gachilogic
// Stand-in ids: 1 DOT -> 2 BLOB -> 3 GLOB, 4 PIP -> 5 POP, 6 NUB (idle only, no shiny).

#include <cstdio>
#include <cstring>

#include "pack_file.h"
#include "pp_gachi_logic.h"
#include "pp_gachi_pack.h"
#include "pp_gachi_tuning.h"

static int failures = 0;

#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) {                                                     \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);      \
      ++failures;                                                      \
    }                                                                  \
  } while (0)

static PpPack standin;
static PpPack trio;
static PpPack odd;
static PpPack solo;

static PpPack loadPack(uint8_t slot, const char* name)
{
  char path[64];
  std::snprintf(path, sizeof(path), "../packs/%s.pgpk", name);
  PpPack p;
  if (ppPackOpen(testPackSource(slot, path), p) != PP_PACK_OK) {
    std::printf("FAIL: cannot open pack %s\n", name);
    ++failures;
  }
  return p;
}

static bool inPack(const PpPack& pack, PpCreatureId id)
{
  PpCreature c;
  return ppPackCreatureById(pack, id, c);
}

static void testInit()
{
  const uint32_t seeds[] = {0, 7};
  for (uint32_t seed : seeds) {
    PpGachiState st;
    std::memset(&st, 0xAB, sizeof(st));
    ppGachiInit(st, seed);
    CHECK(!st.hasPet);
    CHECK(!st.arrivalPending);
    CHECK(st.berries == 0);
    CHECK(st.opponentCount == 0);
    CHECK(ppGachiDexEmpty(st));
    uint8_t zero[PP_GACHI_DEX_BYTES] = {};
    CHECK(std::memcmp(st.dexShiny, zero, sizeof(zero)) == 0);
    CHECK(st.sanctuaryCount == 0);
    CHECK(st.petBattlesWon == 0);
    CHECK(st.nutrition == 0 && st.happiness == 0 && st.experience == 0);
    CHECK(st.rng != 0);
  }
}

static void testRandomRange()
{
  PpGachiState st;
  ppGachiInit(st, 0);
  bool seen[11] = {};
  for (int i = 0; i < 10000; ++i) {
    uint32_t r = ppGachiRandom(st, 11);
    CHECK(r < 11);
    if (r < 11) {
      seen[r] = true;
    }
    CHECK(st.rng != 0);
  }
  for (int i = 0; i < 11; ++i) {
    CHECK(seen[i]);
  }
  CHECK(ppGachiRandom(st, 0) == 0);
  CHECK(st.rng != 0);
}

static void testSpinGrantsBerryToCap()
{
  PpGachiState st;
  ppGachiInit(st, 3);
  int berry = 0;
  int none = 0;
  for (int i = 0; i < 12; ++i) {
    PpGachiGrant g = ppGachiOnEvent(st, standin, PP_FEEDBACK_POKESTOP_SPUN, true);
    if (g == PP_GACHI_GRANT_BERRY) {
      CHECK(none == 0);
      ++berry;
    } else if (g == PP_GACHI_GRANT_NONE) {
      ++none;
    }
  }
  CHECK(st.berries == PP_GACHI_BERRY_CAP);
  CHECK(berry == 10);
  CHECK(none == 2);
}

static void testDisabledIgnoresAll()
{
  PpGachiState st;
  ppGachiInit(st, 5);
  PpGachiState before;
  std::memcpy(&before, &st, sizeof(st));
  CHECK(ppGachiOnEvent(st, standin, PP_FEEDBACK_POKESTOP_SPUN, false) == PP_GACHI_GRANT_NONE);
  CHECK(ppGachiOnEvent(st, standin, PP_FEEDBACK_CAUGHT, false) == PP_GACHI_GRANT_NONE);
  CHECK(std::memcmp(&before, &st, sizeof(st)) == 0);
}

static void testFirstCatchDeliversStarter()
{
  for (uint32_t seed = 1; seed <= 300; ++seed) {
    PpGachiState st;
    ppGachiInit(st, seed);
    CHECK(ppGachiOnEvent(st, standin, PP_FEEDBACK_CAUGHT, true) == PP_GACHI_GRANT_PET);
    CHECK(st.hasPet);
    CHECK(st.petDex == 1 || st.petDex == 4);
    CHECK(st.arrivalPending);
    CHECK(st.opponentCount == 0);
    CHECK(ppGachiDexRaised(st, st.petDex));
    CHECK(ppGachiDexRaisedCount(st, standin) == 1);
    CHECK(st.nutrition == 0 && st.happiness == 0 && st.experience == 0);
    CHECK(st.petBattlesWon == 0);
  }
}

static void testCatchWithPetGrantsOpponentToCap()
{
  PpGachiState st;
  ppGachiInit(st, 11);
  CHECK(ppGachiOnEvent(st, standin, PP_FEEDBACK_CAUGHT, true) == PP_GACHI_GRANT_PET);
  for (int i = 0; i < 5; ++i) {
    CHECK(ppGachiOnEvent(st, standin, PP_FEEDBACK_CAUGHT, true) == PP_GACHI_GRANT_OPPONENT);
    CHECK(st.opponentCount == i + 1);
  }
  PpCreatureId kept[PP_GACHI_OPPONENT_CAP];
  std::memcpy(kept, st.opponents, sizeof(kept));
  for (int i = 0; i < 2; ++i) {
    CHECK(ppGachiOnEvent(st, standin, PP_FEEDBACK_CAUGHT, true) == PP_GACHI_GRANT_NONE);
  }
  CHECK(st.opponentCount == PP_GACHI_OPPONENT_CAP);
  CHECK(std::memcmp(kept, st.opponents, sizeof(kept)) == 0);
  for (int i = 0; i < PP_GACHI_OPPONENT_CAP; ++i) {
    CHECK(inPack(standin, st.opponents[i]));
  }

  // order kept: replay with the same seed and compare the append order
  PpGachiState b;
  ppGachiInit(b, 11);
  ppGachiOnEvent(b, standin, PP_FEEDBACK_CAUGHT, true);
  for (int i = 0; i < 5; ++i) {
    PpCreatureId before[PP_GACHI_OPPONENT_CAP];
    std::memcpy(before, b.opponents, sizeof(before));
    ppGachiOnEvent(b, standin, PP_FEEDBACK_CAUGHT, true);
    for (int j = 0; j < i; ++j) {
      CHECK(b.opponents[j] == before[j]);
    }
    CHECK(b.opponents[i] == st.opponents[i]);
  }
}

static void testOffThenOnKeepsState()
{
  PpGachiState st;
  ppGachiInit(st, 21);
  ppGachiOnEvent(st, standin, PP_FEEDBACK_POKESTOP_SPUN, true);
  ppGachiOnEvent(st, standin, PP_FEEDBACK_POKESTOP_SPUN, true);
  ppGachiOnEvent(st, standin, PP_FEEDBACK_CAUGHT, true);
  ppGachiOnEvent(st, standin, PP_FEEDBACK_CAUGHT, true);
  CHECK(st.berries == 2);
  CHECK(st.opponentCount == 1);
  PpGachiState before;
  std::memcpy(&before, &st, sizeof(st));
  for (int i = 0; i < 20; ++i) {
    CHECK(ppGachiOnEvent(st, standin, PP_FEEDBACK_POKESTOP_SPUN, false) == PP_GACHI_GRANT_NONE);
    CHECK(ppGachiOnEvent(st, standin, PP_FEEDBACK_CAUGHT, false) == PP_GACHI_GRANT_NONE);
  }
  CHECK(std::memcmp(&before, &st, sizeof(st)) == 0);
  CHECK(ppGachiOnEvent(st, standin, PP_FEEDBACK_POKESTOP_SPUN, true) == PP_GACHI_GRANT_BERRY);
  CHECK(st.berries == 3);
  CHECK(ppGachiOnEvent(st, standin, PP_FEEDBACK_CAUGHT, true) == PP_GACHI_GRANT_OPPONENT);
  CHECK(st.opponentCount == 2);
}

static void testArrivalPrefersIncompleteLines()
{
  for (uint32_t seed = 1; seed <= 200; ++seed) {
    PpGachiState st;
    ppGachiInit(st, seed);
    ppGachiDexMark(st, 3, false);
    ppGachiDexMark(st, 5, false);
    CHECK(ppGachiLineComplete(st, standin, 0));
    CHECK(ppGachiLineComplete(st, standin, 1));
    CHECK(!ppGachiLineComplete(st, standin, 2));
    CHECK(ppGachiOnEvent(st, standin, PP_FEEDBACK_CAUGHT, true) == PP_GACHI_GRANT_PET);
    CHECK(st.petDex == 6);
  }
}

static void testArrivalWhenAllComplete()
{
  bool seen[7] = {};
  for (uint32_t seed = 1; seed <= 400; ++seed) {
    PpGachiState st;
    ppGachiInit(st, seed);
    ppGachiDexMark(st, 3, false);
    ppGachiDexMark(st, 5, false);
    ppGachiDexMark(st, 6, false);
    CHECK(ppGachiOnEvent(st, standin, PP_FEEDBACK_CAUGHT, true) == PP_GACHI_GRANT_PET);
    if (st.petDex < 7) {
      seen[st.petDex] = true;
    }
  }
  CHECK(seen[1] && seen[4] && seen[6]);
  CHECK(!seen[2] && !seen[3] && !seen[5]);
}

static void testShinyOdds()
{
  PpGachiState st;
  ppGachiInit(st, 99);
  int shiny = 0;
  for (int i = 0; i < 6400; ++i) {
    st.hasPet = false;
    st.petShiny = false;
    CHECK(ppGachiOnEvent(st, standin, PP_FEEDBACK_CAUGHT, true) == PP_GACHI_GRANT_PET);
    if (st.petShiny) {
      ++shiny;
      CHECK(ppGachiDexShiny(st, st.petDex));
    }
  }
  // About a third of the pets are NUB, which has no shiny art.
  CHECK(shiny >= 35 && shiny <= 160);
  CHECK(!ppGachiDexShiny(st, 6));
}

static void testCatchDeliveringPetKeepsPantry()
{
  PpGachiState st;
  ppGachiInit(st, 13);
  st.berries = PP_GACHI_BERRY_CAP;
  st.opponentCount = PP_GACHI_OPPONENT_CAP;
  for (int i = 0; i < PP_GACHI_OPPONENT_CAP; ++i) {
    st.opponents[i] = (uint8_t)(i + 1);
  }
  CHECK(ppGachiOnEvent(st, standin, PP_FEEDBACK_CAUGHT, true) == PP_GACHI_GRANT_PET);
  CHECK(st.berries == PP_GACHI_BERRY_CAP);
  CHECK(st.opponentCount == PP_GACHI_OPPONENT_CAP);
  for (int i = 0; i < PP_GACHI_OPPONENT_CAP; ++i) {
    CHECK(st.opponents[i] == i + 1);
  }

  // and below the caps, with no pet
  PpGachiState b;
  ppGachiInit(b, 14);
  b.berries = 3;
  b.opponentCount = 2;
  b.opponents[0] = 4;
  b.opponents[1] = 6;
  CHECK(ppGachiOnEvent(b, standin, PP_FEEDBACK_CAUGHT, true) == PP_GACHI_GRANT_PET);
  CHECK(b.berries == 3);
  CHECK(b.opponentCount == 2);
  CHECK(b.opponents[0] == 4 && b.opponents[1] == 6);
}

static void testOtherEventsIgnored()
{
  const PpFeedbackEvent others[] = {PP_FEEDBACK_FLED, PP_FEEDBACK_CONNECTED, PP_FEEDBACK_READY,
                                    PP_FEEDBACK_BAG_FULL};
  PpGachiState st;
  ppGachiInit(st, 17);
  ppGachiOnEvent(st, standin, PP_FEEDBACK_CAUGHT, true);
  PpGachiState before;
  std::memcpy(&before, &st, sizeof(st));
  for (PpFeedbackEvent e : others) {
    CHECK(ppGachiOnEvent(st, standin, e, true) == PP_GACHI_GRANT_NONE);
  }
  CHECK(std::memcmp(&before, &st, sizeof(st)) == 0);
}

// A state holding a pet of the given dex with the given tracks.
static PpGachiState petStateIn(uint8_t dex, uint8_t n, uint8_t h, uint8_t x)
{
  PpGachiState st;
  ppGachiInit(st, 4242);
  st.hasPet = true;
  st.petDex = dex;
  st.nutrition = n;
  st.happiness = h;
  st.experience = x;
  ppGachiDexMark(st, dex, false);
  return st;
}

static PpGachiState petState(uint8_t dex, uint8_t n, uint8_t h, uint8_t x)
{
  return petStateIn(dex, n, h, x);
}

static void testNeedAndReady()
{
  PpGachiState none;
  ppGachiInit(none, 1);
  CHECK(ppGachiNeed(none, standin) == 0);
  CHECK(!ppGachiReady(none, standin));
  PpGachiState a = petState(1, 5, 5, 4);
  CHECK(ppGachiNeed(a, standin) == 5);
  CHECK(!ppGachiReady(a, standin));
  a.experience = 5;
  CHECK(ppGachiReady(a, standin));
  PpGachiState b = petState(2, 5, 5, 5);
  CHECK(ppGachiNeed(b, standin) == 10);
  CHECK(!ppGachiReady(b, standin));
  CHECK(ppGachiNeed(petState(4, 0, 0, 0), standin) == 8);
  CHECK(ppGachiNeed(petState(5, 0, 0, 0), standin) == 5);
  CHECK(!ppGachiIsFinalForm(a, standin));
  CHECK(ppGachiIsFinalForm(petState(3, 0, 0, 0), standin));
  CHECK(ppGachiIsFinalForm(petState(5, 0, 0, 0), standin));
  CHECK(!ppGachiIsFinalForm(none, standin));
}

static void testFeed()
{
  PpGachiState none;
  ppGachiInit(none, 1);
  none.berries = 3;
  CHECK(ppGachiFeed(none, standin) == PP_GACHI_NO_PET);
  CHECK(none.berries == 3);

  PpGachiState st = petState(1, 0, 0, 0);
  PpGachiState before;
  std::memcpy(&before, &st, sizeof(st));
  CHECK(ppGachiFeed(st, standin) == PP_GACHI_NO_BERRIES);
  CHECK(std::memcmp(&before, &st, sizeof(st)) == 0);

  st.berries = 4;
  CHECK(ppGachiFeed(st, standin) == PP_GACHI_OK);
  CHECK(st.berries == 3);
  CHECK(st.nutrition == 1);

  st.nutrition = 5;
  CHECK(ppGachiFeed(st, standin) == PP_GACHI_NUTRITION_FULL);
  CHECK(st.berries == 3);
  CHECK(st.nutrition == 5);
  st.berries = 0;
  CHECK(ppGachiFeed(st, standin) == PP_GACHI_NUTRITION_FULL);
}

static void testPlayLimit()
{
  // Play counts whatever the other two tracks say, up to the stage's need.
  PpGachiState a = petState(2, 0, 0, 0);
  CHECK(ppGachiPlay(a, standin) == PP_GACHI_OK);
  CHECK(a.happiness == 1);
  CHECK(a.nutrition == 0 && a.experience == 0);
  uint8_t need = ppGachiNeed(a, standin);
  for (uint8_t i = 1; i < need; ++i) {
    CHECK(ppGachiPlay(a, standin) == PP_GACHI_OK);
  }
  CHECK(a.happiness == need);
  CHECK(ppGachiPlay(a, standin) == PP_GACHI_PLAY_FULL);
  CHECK(a.happiness == need);
  PpGachiState none;
  ppGachiInit(none, 1);
  CHECK(ppGachiPlay(none, standin) == PP_GACHI_NO_PET);
}

static void testPlayFull()
{
  PpGachiState st = petState(1, 5, 5, 5);
  CHECK(ppGachiPlay(st, standin) == PP_GACHI_PLAY_FULL);
  CHECK(st.happiness == 5);
}

static void testBattleWin()
{
  PpGachiState st = petState(1, 0, 0, 0);
  st.opponentCount = 3;
  st.opponents[0] = 4;
  st.opponents[1] = 6;
  st.opponents[2] = 5;
  CHECK(ppGachiBattleResult(st, standin, true) == PP_GACHI_OK);
  CHECK(st.opponentCount == 2);
  CHECK(st.opponents[0] == 6 && st.opponents[1] == 5);
  CHECK(st.experience == 1);
  CHECK(st.petBattlesWon == 1);
}

static void testBattleWinAtFullExperience()
{
  PpGachiState st = petState(1, 0, 0, 5);
  st.opponentCount = 2;
  st.opponents[0] = 4;
  st.opponents[1] = 6;
  st.petBattlesWon = 65535;
  CHECK(ppGachiBattleResult(st, standin, true) == PP_GACHI_OK);
  CHECK(st.opponentCount == 1 && st.opponents[0] == 6);
  CHECK(st.experience == 5);
  CHECK(st.petBattlesWon == 65535);
  st.petBattlesWon = 9;
  st.opponentCount = 1;
  CHECK(ppGachiBattleResult(st, standin, true) == PP_GACHI_OK);
  CHECK(st.petBattlesWon == 10);
  CHECK(st.opponentCount == 0);
}

static void testBattleLossKeepsOpponent()
{
  PpGachiState st = petState(1, 2, 1, 1);
  st.opponentCount = 2;
  st.opponents[0] = 4;
  st.opponents[1] = 6;
  PpGachiState before;
  std::memcpy(&before, &st, sizeof(st));
  CHECK(ppGachiBattleResult(st, standin, false) == PP_GACHI_OK);
  CHECK(std::memcmp(&before, &st, sizeof(st)) == 0);
}

static void testBattleNoOpponent()
{
  PpGachiState st = petState(1, 0, 0, 0);
  CHECK(ppGachiBattleResult(st, standin, true) == PP_GACHI_NO_OPPONENT);
  CHECK(ppGachiBattleResult(st, standin, false) == PP_GACHI_NO_OPPONENT);
  PpGachiState none;
  ppGachiInit(none, 1);
  none.opponentCount = 1;
  none.opponents[0] = 4;
  CHECK(ppGachiBattleResult(none, standin, true) == PP_GACHI_NO_PET);
  CHECK(none.opponentCount == 1);
}

static void testEvolve()
{
  PpGachiState st = petState(1, 5, 5, 5);
  st.petShiny = true;
  st.petBattlesWon = 12;
  CHECK(ppGachiAdvance(st, standin) == PP_GACHI_EVOLVED);
  CHECK(st.hasPet);
  CHECK(st.petDex == 2);
  CHECK(st.nutrition == 0 && st.happiness == 0 && st.experience == 0);
  CHECK(ppGachiDexRaised(st, 2));
  CHECK(ppGachiDexShiny(st, 2));
  CHECK(ppGachiNeed(st, standin) == 10);
  CHECK(st.petShiny);
  CHECK(st.petBattlesWon == 12);

  PpGachiState plain = petState(1, 5, 5, 5);
  CHECK(ppGachiAdvance(plain, standin) == PP_GACHI_EVOLVED);
  CHECK(!ppGachiDexShiny(plain, 2));
}

static void testRetire()
{
  PpGachiState st = petState(3, 10, 10, 10);
  st.petShiny = true;
  st.petBattlesWon = 77;
  std::memset(st.dexRaised, 0, sizeof(st.dexRaised));
  CHECK(!ppGachiLineComplete(st, standin, 0));
  ppGachiDexMark(st, 3, false);
  CHECK(ppGachiAdvance(st, standin) == PP_GACHI_RETIRED);
  CHECK(!st.hasPet);
  CHECK(st.nutrition == 0 && st.happiness == 0 && st.experience == 0);
  CHECK(st.sanctuaryCount == 1);
  CHECK(st.sanctuary[0].dex == 3);
  CHECK(st.sanctuary[0].shiny);
  CHECK(st.sanctuary[0].battlesWon == 77);
  CHECK(ppGachiLineComplete(st, standin, 0));
}

static void testAdvanceNotReady()
{
  PpGachiState st = petState(1, 5, 5, 4);
  PpGachiState before;
  std::memcpy(&before, &st, sizeof(st));
  CHECK(ppGachiAdvance(st, standin) == PP_GACHI_NOT_READY);
  CHECK(std::memcmp(&before, &st, sizeof(st)) == 0);
  PpGachiState none;
  ppGachiInit(none, 1);
  CHECK(ppGachiAdvance(none, standin) == PP_GACHI_NO_PET);
}

static void testSanctuaryKeepsNewest32()
{
  PpGachiState st;
  ppGachiInit(st, 8);
  for (int i = 0; i <= 32; ++i) {
    st.hasPet = true;
    st.petDex = 3;
    st.petShiny = false;
    st.nutrition = st.happiness = st.experience = 5;
    st.petBattlesWon = (uint16_t)i;
    CHECK(ppGachiAdvance(st, standin) == PP_GACHI_RETIRED);
  }
  CHECK(st.sanctuaryCount == PP_GACHI_SANCTUARY_CAP);
  CHECK(st.sanctuary[0].battlesWon == 1);
  CHECK(st.sanctuary[31].battlesWon == 32);
}

static void testReset()
{
  PpGachiState st;
  ppGachiInit(st, 31);
  ppGachiOnEvent(st, standin, PP_FEEDBACK_POKESTOP_SPUN, true);
  ppGachiOnEvent(st, standin, PP_FEEDBACK_CAUGHT, true);
  ppGachiFeed(st, standin);
  ppGachiPlay(st, standin);
  uint32_t rng = st.rng;
  ppGachiReset(st);
  CHECK(st.rng == rng && st.rng != 0);
  PpGachiState fresh;
  ppGachiInit(fresh, 1);
  fresh.rng = rng;
  CHECK(std::memcmp(&fresh, &st, sizeof(st)) == 0);
}

static void checkInvariants(const PpGachiState& st, const PpPack& pack)
{
  CHECK(st.berries <= PP_GACHI_BERRY_CAP);
  CHECK(st.opponentCount <= PP_GACHI_OPPONENT_CAP);
  uint8_t need = ppGachiNeed(st, pack);
  CHECK(st.nutrition <= need);
  CHECK(st.happiness <= need);
  CHECK(st.experience <= need);
  CHECK(st.sanctuaryCount <= PP_GACHI_SANCTUARY_CAP);
  if (st.hasPet) {
    CHECK(inPack(pack, st.petDex));
  }
}

static bool allLinesComplete(const PpGachiState& st, const PpPack& pack)
{
  for (uint8_t l = 0; l < pack.lineCount; ++l) {
    if (!ppGachiLineComplete(st, pack, l)) {
      return false;
    }
  }
  return true;
}

// The scripted run: spin, catch, feed, win, play, advance, until every line is complete.
static void longRun(const PpPack& pack, uint32_t seed, uint8_t expectRaised)
{
  PpGachiState st;
  ppGachiInit(st, seed);
  int steps = 0;
  bool done = false;
  while (steps < 200000 && !done) {
    ++steps;
    ppGachiOnEvent(st, pack, PP_FEEDBACK_POKESTOP_SPUN, true);
    ppGachiOnEvent(st, pack, PP_FEEDBACK_CAUGHT, true);
    while (ppGachiFeed(st, pack) == PP_GACHI_OK) {
    }
    while (st.hasPet && st.opponentCount > 0 && st.experience < ppGachiNeed(st, pack)) {
      ppGachiBattleResult(st, pack, true);
    }
    while (ppGachiPlay(st, pack) == PP_GACHI_OK) {
    }
    ppGachiAdvance(st, pack);
    checkInvariants(st, pack);
    done = allLinesComplete(st, pack);
  }
  CHECK(done);
  CHECK(ppGachiDexRaisedCount(st, pack) == expectRaised);
  std::printf("gachi_logic: long run (%s) finished in %d steps\n", pack.id, steps);
}

static void testLongRun()
{
  longRun(standin, 12345, 6);
  longRun(trio, 777, 3);
}

static void testFirstPetIsAStarterBase()
{
  for (uint32_t seed = 1; seed <= 500; ++seed) {
    PpGachiState st;
    ppGachiInit(st, seed);
    ppGachiOnEvent(st, standin, PP_FEEDBACK_CAUGHT, true);
    CHECK(st.petDex == 1 || st.petDex == 4);
  }
}

static void testLaterPetsComeFromIncompleteLines()
{
  // Exact ids are covered in testArrivalPrefersIncompleteLines and testArrivalWhenAllComplete.
  // Here: odd with the starter line done leaves lines 7 and 3 open.
  bool seen7 = false;
  bool seen3 = false;
  for (uint32_t seed = 1; seed <= 300; ++seed) {
    PpGachiState st;
    ppGachiInit(st, seed);
    ppGachiDexMark(st, 255, false);
    CHECK(ppGachiOnEvent(st, odd, PP_FEEDBACK_CAUGHT, true) == PP_GACHI_GRANT_PET);
    CHECK(st.petDex == 7 || st.petDex == 3);
    seen7 = seen7 || st.petDex == 7;
    seen3 = seen3 || st.petDex == 3;
  }
  CHECK(seen7 && seen3);
}

static void testNoStarterMarkedMeansAnyLine()
{
  bool seen[4] = {};
  for (uint32_t seed = 1; seed <= 300; ++seed) {
    PpGachiState st;
    ppGachiInit(st, seed);
    ppGachiOnEvent(st, trio, PP_FEEDBACK_CAUGHT, true);
    if (st.petDex >= 1 && st.petDex <= 3) {
      seen[st.petDex] = true;
    }
  }
  CHECK(seen[1] && seen[2] && seen[3]);
}

static void testOpponentIsAnyCreatureOfThePack()
{
  bool seen[7] = {};
  for (uint32_t seed = 1; seed <= 400; ++seed) {
    PpGachiState st = petState(1, 0, 0, 0);
    st.rng = seed;
    CHECK(ppGachiOnEvent(st, standin, PP_FEEDBACK_CAUGHT, true) == PP_GACHI_GRANT_OPPONENT);
    uint8_t id = st.opponents[0];
    CHECK(id >= 1 && id <= 6);
    if (id >= 1 && id <= 6) {
      seen[id] = true;
    }
  }
  for (int i = 1; i <= 6; ++i) {
    CHECK(seen[i]);
  }
  const uint8_t oddIds[] = {200, 201, 202, 203, 255, 7, 3, 9};
  bool seenOdd[8] = {};
  for (uint32_t seed = 1; seed <= 600; ++seed) {
    PpGachiState st;
    ppGachiInit(st, seed);
    st.hasPet = true;
    st.petDex = 200;
    ppGachiOnEvent(st, odd, PP_FEEDBACK_CAUGHT, true);
    bool found = false;
    for (int i = 0; i < 8; ++i) {
      if (st.opponents[0] == oddIds[i]) {
        found = true;
        seenOdd[i] = true;
      }
    }
    CHECK(found);
  }
  for (int i = 0; i < 8; ++i) {
    CHECK(seenOdd[i]);
  }
}

static void testShinyOnlyWithShinyArt()
{
  for (uint32_t seed = 1; seed <= 2000; ++seed) {
    PpGachiState st;
    ppGachiInit(st, seed);
    ppGachiDexMark(st, 3, false);
    ppGachiDexMark(st, 5, false);
    ppGachiOnEvent(st, standin, PP_FEEDBACK_CAUGHT, true);
    CHECK(st.petDex == 6);
    CHECK(!st.petShiny);
    CHECK(!ppGachiDexShiny(st, 6));
  }
  int shiny = 0;
  for (uint32_t seed = 1; seed <= 2000; ++seed) {
    PpGachiState st;
    ppGachiInit(st, seed);
    ppGachiDexMark(st, 5, false);
    ppGachiDexMark(st, 6, false);
    ppGachiOnEvent(st, standin, PP_FEEDBACK_CAUGHT, true);
    CHECK(st.petDex == 1);
    if (st.petShiny) {
      ++shiny;
    }
  }
  CHECK(shiny >= 1);
}

static void testSameDrawsWithOrWithoutShinyArt()
{
  // A first pet takes two draws: the line, then the shiny roll, shiny art or not.
  PpGachiState a;
  ppGachiInit(a, 4);
  ppGachiOnEvent(a, standin, PP_FEEDBACK_CAUGHT, true);   // 2 starter lines
  PpGachiState b;
  ppGachiInit(b, 4);
  ppGachiRandom(b, 2);
  ppGachiRandom(b, PP_GACHI_SHINY_ODDS);
  CHECK(a.rng == b.rng);
  PpGachiState c;
  ppGachiInit(c, 4);
  ppGachiOnEvent(c, odd, PP_FEEDBACK_CAUGHT, true);       // 1 starter line, no shiny art
  PpGachiState d;
  ppGachiInit(d, 4);
  ppGachiRandom(d, 1);
  ppGachiRandom(d, PP_GACHI_SHINY_ODDS);
  CHECK(c.rng == d.rng);
}

static void testShinyStaysThroughAFormWithoutShinyArt()
{
  PpGachiState st;
  ppGachiInit(st, 3);
  st.hasPet = true;
  st.petDex = 200;
  st.petShiny = true;
  ppGachiDexMark(st, 200, true);
  st.nutrition = st.happiness = st.experience = 1;
  CHECK(ppGachiAdvance(st, odd) == PP_GACHI_EVOLVED);
  CHECK(st.petDex == 201);
  CHECK(st.petShiny);
  CHECK(ppGachiDexRaised(st, 201));
  CHECK(ppGachiDexShiny(st, 201));
}

static void testLineOfOneRetires()
{
  PpGachiState st;
  ppGachiInit(st, 3);
  st.hasPet = true;
  st.petDex = 2;
  ppGachiDexMark(st, 2, false);
  CHECK(ppGachiIsFinalForm(st, trio));
  CHECK(ppGachiNeed(st, trio) == 2);
  st.nutrition = st.happiness = st.experience = 2;
  CHECK(ppGachiReady(st, trio));
  CHECK(ppGachiAdvance(st, trio) == PP_GACHI_RETIRED);
  CHECK(!st.hasPet);
  CHECK(st.sanctuaryCount == 1 && st.sanctuary[0].dex == 2);
}

static void testFiveStageLine()
{
  PpGachiState st;
  ppGachiInit(st, 3);
  CHECK(ppGachiOnEvent(st, odd, PP_FEEDBACK_CAUGHT, true) == PP_GACHI_GRANT_PET);
  CHECK(st.petDex == 200);
  const uint8_t chain[] = {201, 202, 203, 255};
  for (uint8_t id : chain) {
    CHECK(ppGachiNeed(st, odd) == 1);
    CHECK(!ppGachiIsFinalForm(st, odd));
    st.nutrition = st.happiness = st.experience = 1;
    CHECK(ppGachiAdvance(st, odd) == PP_GACHI_EVOLVED);
    CHECK(st.petDex == id);
  }
  CHECK(ppGachiIsFinalForm(st, odd));
  st.nutrition = st.happiness = st.experience = 1;
  CHECK(ppGachiAdvance(st, odd) == PP_GACHI_RETIRED);
  CHECK(st.sanctuary[0].dex == 255);
  const uint8_t marks[] = {200, 201, 202, 203, 255};
  for (uint8_t id : marks) {
    CHECK(ppGachiDexRaised(st, id));
  }
  CHECK(!ppGachiDexRaised(st, 7));
  CHECK(ppGachiDexRaisedCount(st, odd) == 5);
  CHECK(ppGachiLineComplete(st, odd, 0));
}

static void testPackOfOne()
{
  PpGachiState st;
  ppGachiInit(st, 9);
  CHECK(ppGachiOnEvent(st, solo, PP_FEEDBACK_CAUGHT, true) == PP_GACHI_GRANT_PET);
  CHECK(st.petDex == 1);
  CHECK(ppGachiNeed(st, solo) == 99);
  for (int i = 0; i < 99; ++i) {
    ppGachiOnEvent(st, solo, PP_FEEDBACK_POKESTOP_SPUN, true);
    CHECK(ppGachiFeed(st, solo) == PP_GACHI_OK);
    CHECK(ppGachiPlay(st, solo) == PP_GACHI_OK);
    CHECK(ppGachiOnEvent(st, solo, PP_FEEDBACK_CAUGHT, true) == PP_GACHI_GRANT_OPPONENT);
    CHECK(st.opponents[st.opponentCount - 1] == 1);
    CHECK(ppGachiBattleResult(st, solo, true) == PP_GACHI_OK);
  }
  CHECK(ppGachiReady(st, solo));
  CHECK(ppGachiAdvance(st, solo) == PP_GACHI_RETIRED);
  CHECK(ppGachiOnEvent(st, solo, PP_FEEDBACK_CAUGHT, true) == PP_GACHI_GRANT_PET);
  CHECK(st.petDex == 1);
}

static void testBrokenPackGrantsNothing()
{
  PpPack broken;
  ppPackClear(broken);
  PpGachiState st;
  ppGachiInit(st, 5);
  PpGachiState before;
  std::memcpy(&before, &st, sizeof(st));
  CHECK(ppGachiOnEvent(st, broken, PP_FEEDBACK_POKESTOP_SPUN, true) == PP_GACHI_GRANT_NONE);
  CHECK(ppGachiOnEvent(st, broken, PP_FEEDBACK_CAUGHT, true) == PP_GACHI_GRANT_NONE);
  CHECK(std::memcmp(&before, &st, sizeof(st)) == 0);
  CHECK(ppGachiNeed(st, broken) == 0);
  CHECK(!ppGachiReady(st, broken));
  PpGachiState pet = petState(1, 5, 5, 5);
  CHECK(ppGachiNeed(pet, broken) == 0);
  CHECK(!ppGachiReady(pet, broken));
  CHECK(!ppGachiIsFinalForm(pet, broken));
}

// ---- a roster with a branching line -------------------------------------------------
// 300 ALPHA -> 301 BETA -> 302 GAMMA, 310 FORK -> 311 LEFT or 312 RIGHT, 320 SOLO.

static PpPack roster;

static PpGachiState rosterPet(PpCreatureId dex, uint32_t seed)
{
  PpGachiState st;
  ppGachiInit(st, seed);
  st.hasPet = true;
  st.petDex = dex;
  ppGachiPickNext(st, roster);
  uint8_t need = ppGachiNeed(st, roster);
  st.nutrition = need;
  st.happiness = need;
  st.experience = need;
  return st;
}

static void testNextFormIsPicked()
{
  // A plain link: the one next form, and the random state is left alone.
  PpGachiState st = rosterPet(300, 5);
  PpGachiState same;
  ppGachiInit(same, 5);
  CHECK(st.petNext == 301 && st.rng == same.rng);
  // A final form has none.
  st = rosterPet(302, 5);
  CHECK(st.petNext == 0);
  // A branch: one of its forms, and over many seeds both.
  bool left = false;
  bool right = false;
  for (uint32_t seed = 1; seed <= 64; ++seed) {
    st = rosterPet(310, seed);
    CHECK(st.petNext == 311 || st.petNext == 312);
    left = left || st.petNext == 311;
    right = right || st.petNext == 312;
    // Picked once: asking again keeps it.
    PpCreatureId first = st.petNext;
    ppGachiPickNext(st, roster);
    CHECK(st.petNext == first);
  }
  CHECK(left && right);
  // A next form that is not one of the pet's is picked again.
  st = rosterPet(300, 5);
  st.petNext = 312;
  ppGachiPickNext(st, roster);
  CHECK(st.petNext == 301);
  // No pet, or a pack that is not ok: none.
  st.hasPet = false;
  ppGachiPickNext(st, roster);
  CHECK(st.petNext == 0);
  PpPack broken;
  ppPackClear(broken);
  st = rosterPet(300, 5);
  ppGachiPickNext(st, broken);
  CHECK(st.petNext == 0);
}

static void testEvolveFollowsTheNextForm()
{
  for (uint32_t seed = 1; seed <= 16; ++seed) {
    PpGachiState st = rosterPet(310, seed);
    PpCreatureId want = st.petNext;
    CHECK(ppGachiAdvance(st, roster) == PP_GACHI_EVOLVED);
    CHECK(st.petDex == want && st.petNext == 0 && ppGachiDexRaised(st, want));
    CHECK(ppGachiIsFinalForm(st, roster));
  }
  // Down a plain line the next form is set at each step.
  PpGachiState st = rosterPet(300, 9);
  CHECK(ppGachiAdvance(st, roster) == PP_GACHI_EVOLVED && st.petDex == 301 && st.petNext == 302);
  // A game from an older save has no next form yet: it is picked at the evolve.
  st = rosterPet(300, 9);
  st.petNext = 0;
  CHECK(ppGachiAdvance(st, roster) == PP_GACHI_EVOLVED && st.petDex == 301 && st.petNext == 302);
  // A pet that arrives gets its next form too, and is a creature nothing evolves into.
  PpGachiState fresh;
  ppGachiInit(fresh, 21);
  bool sawBase[3] = {false, false, false};
  for (int i = 0; i < 200; ++i) {
    fresh.hasPet = false;
    fresh.arrivalPending = false;
    fresh.berries = 0;
    for (int e = 0; e < 400 && !fresh.hasPet; ++e) {
      ppGachiOnEvent(fresh, roster, (e % 2) == 0 ? PP_FEEDBACK_CAUGHT : PP_FEEDBACK_POKESTOP_SPUN, true);
    }
    CHECK(fresh.hasPet);
    CHECK(fresh.petDex == 300 || fresh.petDex == 310 || fresh.petDex == 320);
    sawBase[fresh.petDex == 300 ? 0 : (fresh.petDex == 310 ? 1 : 2)] = true;
    if (fresh.petDex == 300) {
      CHECK(fresh.petNext == 301);
    } else if (fresh.petDex == 310) {
      CHECK(fresh.petNext == 311 || fresh.petNext == 312);
    } else {
      CHECK(fresh.petNext == 0);
    }
  }
  CHECK(sawBase[0] && sawBase[1] && sawBase[2]);
}

static void testBranchingLineIsCompleteWithEveryFinalForm()
{
  PpGachiState st;
  ppGachiInit(st, 3);
  CHECK(!ppGachiLineComplete(st, roster, 1));
  ppGachiDexMark(st, 310, false);
  ppGachiDexMark(st, 311, false);
  CHECK(!ppGachiLineComplete(st, roster, 1));
  ppGachiDexMark(st, 312, false);
  CHECK(ppGachiLineComplete(st, roster, 1));
  // A plain line: its one final form.
  CHECK(!ppGachiLineComplete(st, roster, 0));
  ppGachiDexMark(st, 302, false);
  CHECK(ppGachiLineComplete(st, roster, 0));
  CHECK(!ppGachiLineComplete(st, roster, 2) && !ppGachiLineComplete(st, roster, 3));
}

// The raised creatures of a pack, in the pack's order.
static void testDexRaisedAt()
{
  PpGachiState st;
  ppGachiInit(st, 3);
  PpCreature c;
  CHECK(!ppGachiDexRaisedAt(st, roster, 0, c));
  ppGachiDexMark(st, 320, false);
  ppGachiDexMark(st, 301, true);
  ppGachiDexMark(st, 311, false);
  ppGachiDexMark(st, 999, false);   // not in the pack: never listed
  CHECK(ppGachiDexRaisedCount(st, roster) == 3);
  CHECK(ppGachiDexRaisedAt(st, roster, 0, c) && c.id == 301);
  CHECK(ppGachiDexRaisedAt(st, roster, 1, c) && c.id == 311);
  CHECK(ppGachiDexRaisedAt(st, roster, 2, c) && c.id == 320);
  CHECK(!ppGachiDexRaisedAt(st, roster, 3, c) && !ppGachiDexRaisedAt(st, roster, 65535, c));
  PpPack broken;
  ppPackClear(broken);
  CHECK(!ppGachiDexRaisedAt(st, broken, 0, c));
}

// The Pokedex holds ids up to PP_CREATURE_ID_MAX; anything past it marks and reads nothing.
static void testDexWideIds()
{
  PpGachiState st;
  ppGachiInit(st, 3);
  ppGachiDexMark(st, 1025, true);
  ppGachiDexMark(st, 256, false);
  ppGachiDexMark(st, PP_CREATURE_ID_MAX, false);
  CHECK(ppGachiDexRaised(st, 1025) && ppGachiDexShiny(st, 1025));
  CHECK(ppGachiDexRaised(st, 256) && !ppGachiDexShiny(st, 256));
  CHECK(ppGachiDexRaised(st, PP_CREATURE_ID_MAX));
  CHECK(!ppGachiDexRaised(st, 1) && !ppGachiDexRaised(st, 0) && !ppGachiDexRaised(st, 1024));
  PpGachiState before = st;
  ppGachiDexMark(st, (PpCreatureId)(PP_CREATURE_ID_MAX + 1), true);
  ppGachiDexMark(st, 65535, true);
  CHECK(std::memcmp(&before, &st, sizeof(st)) == 0);
  CHECK(!ppGachiDexRaised(st, (PpCreatureId)(PP_CREATURE_ID_MAX + 1)) && !ppGachiDexShiny(st, 65535));
  CHECK(!ppGachiDexEmpty(st));
}

int main()
{
  testDexWideIds();
  roster = loadPack(4, "roster");
  testNextFormIsPicked();
  testEvolveFollowsTheNextForm();
  testBranchingLineIsCompleteWithEveryFinalForm();
  testDexRaisedAt();
  standin = loadPack(0, "standin");
  trio = loadPack(1, "trio");
  odd = loadPack(2, "odd");
  solo = loadPack(3, "solo");
  testNeedAndReady();
  testFeed();
  testPlayLimit();
  testPlayFull();
  testBattleWin();
  testBattleWinAtFullExperience();
  testBattleLossKeepsOpponent();
  testBattleNoOpponent();
  testEvolve();
  testRetire();
  testAdvanceNotReady();
  testSanctuaryKeepsNewest32();
  testReset();
  testLongRun();
  testFirstPetIsAStarterBase();
  testLaterPetsComeFromIncompleteLines();
  testNoStarterMarkedMeansAnyLine();
  testOpponentIsAnyCreatureOfThePack();
  testShinyOnlyWithShinyArt();
  testSameDrawsWithOrWithoutShinyArt();
  testShinyStaysThroughAFormWithoutShinyArt();
  testLineOfOneRetires();
  testFiveStageLine();
  testPackOfOne();
  testBrokenPackGrantsNothing();
  testInit();
  testRandomRange();
  testSpinGrantsBerryToCap();
  testDisabledIgnoresAll();
  testFirstCatchDeliversStarter();
  testCatchWithPetGrantsOpponentToCap();
  testOffThenOnKeepsState();
  testArrivalPrefersIncompleteLines();
  testArrivalWhenAllComplete();
  testShinyOdds();
  testCatchDeliveringPetKeepsPantry();
  testOtherEventsIgnored();
  if (failures == 0) {
    std::printf("gachi_logic: all passed\n");
    return 0;
  }
  std::printf("gachi_logic: %d failure(s)\n", failures);
  return 1;
}
