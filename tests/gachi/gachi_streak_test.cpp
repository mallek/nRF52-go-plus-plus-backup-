// Host tests for pp_gachi_streak: catches in a row, broken by a flee, cooled by quiet.
// Or all host tests: bash tests/run.sh

#include <cstdio>

#include "pp_gachi_streak.h"

static int failures = 0;

#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) {                                                     \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);      \
      ++failures;                                                      \
    }                                                                  \
  } while (0)

static void testLevels()
{
  CHECK(ppStreakLevel(0) == 0);
  CHECK(ppStreakLevel(1) == 1);
  CHECK(ppStreakLevel(2) == 2 && ppStreakLevel(3) == 2);
  CHECK(ppStreakLevel(4) == 3 && ppStreakLevel(6) == 3);
  CHECK(ppStreakLevel(7) == 4 && ppStreakLevel(200) == 4);
}

static void testExtraHop()
{
  CHECK(ppStreakExtraHop(12) && ppStreakExtraHop(17) && ppStreakExtraHop(22));
  CHECK(!ppStreakExtraHop(7) && !ppStreakExtraHop(10) && !ppStreakExtraHop(11) && !ppStreakExtraHop(13));
  CHECK(!ppStreakExtraHop(0) && !ppStreakExtraHop(2));
}

static void testFleeBreaks()
{
  PpStreak s;
  ppStreakInit(s);
  uint16_t ended = 99;
  for (uint32_t i = 0; i < 3; ++i) {
    CHECK(ppStreakOnEvent(s, PP_FEEDBACK_CAUGHT, 1000 * i, ended) == PP_STREAK_ON);
  }
  CHECK(s.count == 3);
  CHECK(ppStreakOnEvent(s, PP_FEEDBACK_FLED, 4000, ended) == PP_STREAK_BROKEN);
  CHECK(ended == 3 && s.count == 0);
  // Nothing to break.
  CHECK(ppStreakOnEvent(s, PP_FEEDBACK_FLED, 5000, ended) == PP_STREAK_ON);
}

static void testCoolsOff()
{
  PpStreak s;
  ppStreakInit(s);
  uint16_t ended = 0;
  CHECK(ppStreakTick(s, 500, ended) == PP_STREAK_ON);      // nothing to cool
  ppStreakOnEvent(s, PP_FEEDBACK_CAUGHT, 1000, ended);
  CHECK(ppStreakTick(s, 75999, ended) == PP_STREAK_ON);
  CHECK(ppStreakTick(s, 76000, ended) == PP_STREAK_COOLED);
  CHECK(ended == 1 && s.count == 0);
  CHECK(ppStreakTick(s, 200000, ended) == PP_STREAK_ON);
  // A catch restarts the clock.
  ppStreakOnEvent(s, PP_FEEDBACK_CAUGHT, 300000, ended);
  ppStreakOnEvent(s, PP_FEEDBACK_CAUGHT, 360000, ended);
  CHECK(ppStreakTick(s, 430000, ended) == PP_STREAK_ON && s.count == 2);
}

static void testClockWrap()
{
  PpStreak s;
  ppStreakInit(s);
  uint16_t ended = 0;
  ppStreakOnEvent(s, PP_FEEDBACK_CAUGHT, 0xFFFFF000u, ended);
  CHECK(ppStreakTick(s, 0x00000100u, ended) == PP_STREAK_ON);
  CHECK(ppStreakTick(s, 0xFFFFF000u + 75000u, ended) == PP_STREAK_COOLED);
}

static void testOtherEvents()
{
  PpStreak s;
  ppStreakInit(s);
  uint16_t ended = 0;
  ppStreakOnEvent(s, PP_FEEDBACK_CAUGHT, 0, ended);
  ppStreakOnEvent(s, PP_FEEDBACK_CAUGHT, 10, ended);
  CHECK(ppStreakOnEvent(s, PP_FEEDBACK_POKESTOP_SPUN, 20, ended) == PP_STREAK_ON && s.count == 2);
  CHECK(ppStreakOnEvent(s, PP_FEEDBACK_POKEMON_NEARBY, 30, ended) == PP_STREAK_ON && s.count == 2);
  // A spin is not a catch: the cool-off still counts from the last catch.
  CHECK(ppStreakTick(s, 75010, ended) == PP_STREAK_COOLED);
  ppStreakOnEvent(s, PP_FEEDBACK_CAUGHT, 80000, ended);
  CHECK(ppStreakOnEvent(s, PP_FEEDBACK_DISCONNECTED, 80100, ended) == PP_STREAK_ON && s.count == 0);
  // The count stops, it does not wrap.
  for (uint32_t i = 0; i < 70000; ++i) {
    ppStreakOnEvent(s, PP_FEEDBACK_CAUGHT, 90000, ended);
  }
  CHECK(s.count == 65535);
}

// A catch after the quiet time starts a new streak even when nothing ticked in between
// (a menu was up): the old one is reported as cooled.
static void testCatchAfterTheQuietTimeStartsOver()
{
  PpStreak s;
  ppStreakInit(s);
  uint16_t ended = 0;
  for (uint32_t i = 0; i < 5; ++i) {
    ppStreakOnEvent(s, PP_FEEDBACK_CAUGHT, 1000 + 1000 * i, ended);
  }
  CHECK(s.count == 5);
  CHECK(ppStreakOnEvent(s, PP_FEEDBACK_CAUGHT, 5000 + PP_STREAK_COOL_MS - 1, ended) == PP_STREAK_ON);
  CHECK(s.count == 6);
  const uint32_t last = 5000 + PP_STREAK_COOL_MS - 1;
  ended = 0;
  CHECK(ppStreakOnEvent(s, PP_FEEDBACK_CAUGHT, last + PP_STREAK_COOL_MS, ended) == PP_STREAK_COOLED);
  CHECK(ended == 6 && s.count == 1 && s.lastCatchAt == last + PP_STREAK_COOL_MS);
  // Across the clock's wrap too.
  PpStreak w;
  ppStreakInit(w);
  ppStreakOnEvent(w, PP_FEEDBACK_CAUGHT, 0xFFFFF000u, ended);
  ppStreakOnEvent(w, PP_FEEDBACK_CAUGHT, 0xFFFFF000u + 2000u, ended);
  CHECK(w.count == 2);
  CHECK(ppStreakOnEvent(w, PP_FEEDBACK_CAUGHT, 0xFFFFF000u + 2000u + PP_STREAK_COOL_MS, ended) == PP_STREAK_COOLED);
  CHECK(w.count == 1);
}

int main()
{
  testCatchAfterTheQuietTimeStartsOver();
  testLevels();
  testExtraHop();
  testFleeBreaks();
  testCoolsOff();
  testClockWrap();
  testOtherEvents();
  if (failures == 0) {
    std::printf("gachi_streak: all passed\n");
  }
  return failures == 0 ? 0 : 1;
}
