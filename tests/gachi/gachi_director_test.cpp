// Host tests for pp_gachi_director: GO events and time in, cues for the stage out.
// Or all host tests: bash tests/run.sh

#include <cstdio>
#include <initializer_list>

#include "pp_gachi_director.h"

static int failures = 0;

#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) {                                                     \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);      \
      ++failures;                                                      \
    }                                                                  \
  } while (0)

static const uint8_t kNoBeat = PP_TS_COUNT;

static PpCue ev(PpDirector& d, PpFeedbackEvent e, uint32_t now, bool visible = true, uint8_t flags = 0,
                bool berry = true)
{
  return ppDirectorOnEvent(d, e, berry, visible, flags, now);
}

static void testTenCatches()
{
  // A catch every 2 s: the pet steps up at 1, 2, 4 and 7 and does nothing full-body between.
  PpDirector d;
  ppDirectorInit(d);
  CHECK(ppDirectorStance(d) == PP_TS_CALM);
  const uint8_t want[10] = {PP_TS_STEP1, PP_TS_STEP2, kNoBeat, PP_TS_STEP3, kNoBeat,
                            kNoBeat,     PP_TS_STEP4, kNoBeat, kNoBeat,     kNoBeat};
  const PpTrackState stance[10] = {PP_TS_L1, PP_TS_L2, PP_TS_L2, PP_TS_L3, PP_TS_L3,
                                   PP_TS_L3, PP_TS_L4, PP_TS_L4, PP_TS_L4, PP_TS_L4};
  for (uint8_t i = 0; i < 10; ++i) {
    PpCue c = ev(d, PP_FEEDBACK_CAUGHT, 1000 + 2000u * i);
    CHECK(c.beat == want[i] && c.beat2 == kNoBeat);
    CHECK(c.catchMark && c.catchCount == i + 1);
    CHECK(!c.bubble && !c.disk && !c.fleeMark && !c.berry);
    CHECK(ppDirectorStance(d) == stance[i]);
    PpCue t = ppDirectorTick(d, true, 1000 + 2000u * i + 1000);
    CHECK(t.beat == kNoBeat && !t.catchMark);
  }
}

static void testExtraHop()
{
  PpDirector d;
  ppDirectorInit(d);
  for (uint16_t n = 1; n <= 18; ++n) {
    PpCue c = ev(d, PP_FEEDBACK_CAUGHT, 1000u * n);
    if (n == 12 || n == 17) {
      CHECK(c.beat == PP_TS_EXTRA);
    } else if (n > 7) {
      CHECK(c.beat == kNoBeat);
    }
  }
  // The pill stops at 99.
  for (uint16_t n = 19; n <= 120; ++n) {
    PpCue c = ev(d, PP_FEEDBACK_CAUGHT, 1000u * n);
    CHECK(c.catchCount == (n > 99 ? 99 : n));
  }
}

static PpCue fleeAfter(uint16_t catches)
{
  PpDirector d;
  ppDirectorInit(d);
  for (uint16_t n = 0; n < catches; ++n) {
    ev(d, PP_FEEDBACK_CAUGHT, 1000u * n);
  }
  PpCue c = ev(d, PP_FEEDBACK_FLED, 1000u * catches + 500);
  CHECK(c.fleeMark && !c.catchMark);
  CHECK(ppDirectorStance(d) == PP_TS_CALM);
  CHECK(d.streak.count == 0);
  return c;
}

static void testBrokenSizes()
{
  CHECK(fleeAfter(0).beat == kNoBeat);
  CHECK(fleeAfter(1).beat == PP_TS_BROKEN_SMALL);
  CHECK(fleeAfter(3).beat == PP_TS_BROKEN_SMALL);
  CHECK(fleeAfter(4).beat == PP_TS_BROKEN_BIG);
  CHECK(fleeAfter(6).beat == PP_TS_BROKEN_BIG);
  CHECK(fleeAfter(7).beat == PP_TS_BROKEN_FAINT);
  CHECK(fleeAfter(30).beat == PP_TS_BROKEN_FAINT);
}

static void testCooled()
{
  PpDirector d;
  ppDirectorInit(d);
  ev(d, PP_FEEDBACK_CAUGHT, 1000);
  ev(d, PP_FEEDBACK_CAUGHT, 2000);
  ev(d, PP_FEEDBACK_CAUGHT, 3000);
  CHECK(ppDirectorTick(d, true, 3000 + 74999).beat == kNoBeat);
  CHECK(ppDirectorStance(d) == PP_TS_L2);
  CHECK(ppDirectorTick(d, true, 3000 + 75000).beat == PP_TS_COOLED);
  CHECK(ppDirectorStance(d) == PP_TS_CALM);
  CHECK(ppDirectorTick(d, true, 3000 + 75100).beat == kNoBeat);
  // A fresh start.
  PpCue c = ev(d, PP_FEEDBACK_CAUGHT, 100000);
  CHECK(c.beat == PP_TS_STEP1 && c.catchCount == 1);
  // A flee right after a cool-off breaks nothing.
  ppDirectorTick(d, true, 100000 + 75000);
  CHECK(ev(d, PP_FEEDBACK_FLED, 100000 + 75001).beat == kNoBeat);
}

static void testUnseen()
{
  // Catches while the pet cannot show them still count. When it can, it shows the newest
  // step once.
  PpDirector d;
  ppDirectorInit(d);
  for (uint16_t n = 0; n < 5; ++n) {
    PpCue c = ev(d, PP_FEEDBACK_CAUGHT, 1000u * n, false);
    CHECK(c.beat == kNoBeat && c.catchMark && c.catchCount == n + 1);
    CHECK(ppDirectorTick(d, false, 1000u * n + 500).beat == kNoBeat);
  }
  CHECK(ppDirectorStance(d) == PP_TS_CALM);
  CHECK(ppDirectorTick(d, true, 6000).beat == PP_TS_STEP3);
  CHECK(ppDirectorStance(d) == PP_TS_L3);
  CHECK(ppDirectorTick(d, true, 6100).beat == kNoBeat);
  // The next catch does not step up again.
  CHECK(ev(d, PP_FEEDBACK_CAUGHT, 6200).beat == kNoBeat);
}

static void testUnseenBreakAndCool()
{
  PpDirector d;
  ppDirectorInit(d);
  for (uint16_t n = 0; n < 5; ++n) {
    ev(d, PP_FEEDBACK_CAUGHT, 1000u * n, false);
  }
  CHECK(ev(d, PP_FEEDBACK_FLED, 6000, false).beat == kNoBeat);
  CHECK(ppDirectorTick(d, true, 7000).beat == kNoBeat);
  CHECK(ppDirectorStance(d) == PP_TS_CALM);
  // Shown, then cooled while it could not be seen: calm, without the calm-down beat.
  ev(d, PP_FEEDBACK_CAUGHT, 10000);
  CHECK(ppDirectorStance(d) == PP_TS_L1);
  CHECK(ppDirectorTick(d, false, 10000 + 75000).beat == kNoBeat);
  CHECK(ppDirectorStance(d) == PP_TS_CALM);
  CHECK(ppDirectorTick(d, true, 10000 + 76000).beat == kNoBeat);
  // Shown, then broken while it could not be seen.
  ev(d, PP_FEEDBACK_CAUGHT, 200000);
  CHECK(ev(d, PP_FEEDBACK_FLED, 201000, false).beat == kNoBeat);
  CHECK(ppDirectorStance(d) == PP_TS_CALM);
}

static void testAlertFromCalm()
{
  PpDirector d;
  ppDirectorInit(d);
  CHECK(ev(d, PP_FEEDBACK_POKEMON_NEARBY, 0).bubble);
  CHECK(!ev(d, PP_FEEDBACK_POKEMON_NEARBY, 10000).bubble);
  CHECK(!ev(d, PP_FEEDBACK_POKEMON_NEARBY, 19999).bubble);
  CHECK(ev(d, PP_FEEDBACK_POKEMON_NEARBY, 20000).bubble);
  // Not seen: no bubble, and it does not use up the gap.
  CHECK(!ev(d, PP_FEEDBACK_POKEMON_NEARBY, 50000, false).bubble);
  CHECK(ev(d, PP_FEEDBACK_POKEMON_NEARBY, 50100).bubble);
  // A stance can turn the alert off.
  CHECK(!ev(d, PP_FEEDBACK_POKEMON_NEARBY, 90000, true, PP_TF_NO_ALERT).bubble);
  // During a streak: silent.
  ev(d, PP_FEEDBACK_CAUGHT, 100000);
  CHECK(!ev(d, PP_FEEDBACK_POKEMON_NEARBY, 130000).bubble);
  PpCue c = ev(d, PP_FEEDBACK_POKEMON_NEARBY, 130000);
  CHECK(c.beat == kNoBeat && !c.catchMark && !c.disk);
}

static void testSpin()
{
  PpDirector d;
  ppDirectorInit(d);
  PpCue c = ev(d, PP_FEEDBACK_POKESTOP_SPUN, 1000);
  CHECK(c.disk && c.berry && c.beat == PP_TS_SPIN_LOOK && c.beat2 == PP_TS_SPIN_GOT);
  // A row of stops: the disk and the berry each time, the pet once.
  c = ev(d, PP_FEEDBACK_POKESTOP_SPUN, 6000);
  CHECK(c.disk && c.berry && c.beat == kNoBeat && c.beat2 == kNoBeat);
  c = ev(d, PP_FEEDBACK_POKESTOP_SPUN, 20999);
  CHECK(c.beat == kNoBeat);
  // The pantry is full: no berry, a shake of the head.
  c = ev(d, PP_FEEDBACK_POKESTOP_SPUN, 21000, true, 0, false);
  CHECK(c.disk && !c.berry && c.beat == PP_TS_SPIN_LOOK && c.beat2 == PP_TS_SPIN_FULL);
  // Not seen, or a stance that sleeps through it: the disk only.
  c = ev(d, PP_FEEDBACK_POKESTOP_SPUN, 60000, false);
  CHECK(c.disk && c.beat == kNoBeat);
  c = ev(d, PP_FEEDBACK_POKESTOP_SPUN, 60100, true, PP_TF_NO_SPIN);
  CHECK(c.disk && c.berry && c.beat == kNoBeat);
  c = ev(d, PP_FEEDBACK_POKESTOP_SPUN, 60200);
  CHECK(c.beat == PP_TS_SPIN_LOOK);               // neither used up the gap
  // During a streak: the disk and the berry, no beat, and the streak is untouched.
  ev(d, PP_FEEDBACK_CAUGHT, 100000);
  ev(d, PP_FEEDBACK_CAUGHT, 101000);
  c = ev(d, PP_FEEDBACK_POKESTOP_SPUN, 130000);
  CHECK(c.disk && c.berry && c.beat == kNoBeat && !c.catchMark);
  CHECK(d.streak.count == 2 && ppDirectorStance(d) == PP_TS_L2);
}

static void testOtherEventsAreQuiet()
{
  PpDirector d;
  ppDirectorInit(d);
  for (PpFeedbackEvent e : {PP_FEEDBACK_SPIN_FAILED, PP_FEEDBACK_STOP_PASSED, PP_FEEDBACK_READY, PP_FEEDBACK_BALLS_EMPTY,
                            PP_FEEDBACK_STORAGE_FULL, PP_FEEDBACK_NONE}) {
    PpCue c = ev(d, e, 1000);
    CHECK(c.beat == kNoBeat && c.beat2 == kNoBeat && !c.bubble && !c.disk && !c.berry && !c.catchMark && !c.fleeMark);
  }
  // A disconnect ends everything silently.
  ev(d, PP_FEEDBACK_CAUGHT, 2000);
  ev(d, PP_FEEDBACK_CAUGHT, 3000);
  PpCue c = ev(d, PP_FEEDBACK_DISCONNECTED, 4000);
  CHECK(c.beat == kNoBeat && ppDirectorStance(d) == PP_TS_CALM && d.streak.count == 0);
  CHECK(ppDirectorTick(d, true, 5000).beat == kNoBeat);
}

static void testClockWrap()
{
  PpDirector d;
  ppDirectorInit(d);
  const uint32_t t0 = 0xFFFFF000u;
  CHECK(ev(d, PP_FEEDBACK_POKEMON_NEARBY, t0).bubble);
  CHECK(!ev(d, PP_FEEDBACK_POKEMON_NEARBY, t0 + 10000u).bubble);        // past the wrap
  CHECK(ev(d, PP_FEEDBACK_POKEMON_NEARBY, t0 + 20000u).bubble);
  CHECK(ev(d, PP_FEEDBACK_POKESTOP_SPUN, t0 + 21000u).beat == PP_TS_SPIN_LOOK);
  CHECK(ev(d, PP_FEEDBACK_POKESTOP_SPUN, t0 + 30000u).beat == kNoBeat);
  CHECK(ev(d, PP_FEEDBACK_POKESTOP_SPUN, t0 + 41000u).beat == PP_TS_SPIN_LOOK);
  PpDirector w;
  ppDirectorInit(w);
  ev(w, PP_FEEDBACK_CAUGHT, t0);
  CHECK(ppDirectorTick(w, true, t0 + 74999u).beat == kNoBeat);
  CHECK(ppDirectorTick(w, true, t0 + 75000u).beat == PP_TS_COOLED);
}

static void testReset()
{
  PpDirector d;
  ppDirectorInit(d);
  ev(d, PP_FEEDBACK_POKEMON_NEARBY, 0);
  for (uint16_t n = 0; n < 5; ++n) {
    ev(d, PP_FEEDBACK_CAUGHT, 1000u * n);
  }
  ppDirectorReset(d);
  CHECK(d.streak.count == 0 && ppDirectorStance(d) == PP_TS_CALM);
  CHECK(ppDirectorTick(d, true, 6000).beat == kNoBeat);
  CHECK(ev(d, PP_FEEDBACK_FLED, 6100).beat == kNoBeat);
  CHECK(ev(d, PP_FEEDBACK_POKEMON_NEARBY, 6200).bubble);          // the gaps are cleared too
}

// The streak went quiet with nothing ticking (a menu was up). The next catch is the first
// of a new streak: its own step-up, a pill of 1, and no calm-down beat for the old one.
static void testQuietWithoutTicks()
{
  PpDirector d;
  ppDirectorInit(d);
  for (uint16_t n = 0; n < 5; ++n) {
    ev(d, PP_FEEDBACK_CAUGHT, 1000u * n);
  }
  CHECK(ppDirectorStance(d) == PP_TS_L3);
  PpCue c = ev(d, PP_FEEDBACK_CAUGHT, 4000 + 80000);
  CHECK(c.beat == PP_TS_STEP1 && c.beat2 == kNoBeat && c.catchCount == 1);
  CHECK(ppDirectorStance(d) == PP_TS_L1);
  CHECK(ppDirectorTick(d, true, 4000 + 80100).beat == kNoBeat);
  // The same, unseen: it only counts.
  PpDirector u;
  ppDirectorInit(u);
  for (uint16_t n = 0; n < 5; ++n) {
    ev(u, PP_FEEDBACK_CAUGHT, 1000u * n);
  }
  c = ev(u, PP_FEEDBACK_CAUGHT, 4000 + 80000, false);
  CHECK(c.beat == kNoBeat && c.catchCount == 1);
  CHECK(ppDirectorStance(u) == PP_TS_CALM);
  CHECK(ppDirectorTick(u, true, 4000 + 80100).beat == PP_TS_STEP1);
}

int main()
{
  testQuietWithoutTicks();
  testTenCatches();
  testExtraHop();
  testBrokenSizes();
  testCooled();
  testUnseen();
  testUnseenBreakAndCool();
  testAlertFromCalm();
  testSpin();
  testOtherEventsAreQuiet();
  testClockWrap();
  testReset();
  if (failures == 0) {
    std::printf("gachi_director: all passed\n");
  }
  return failures == 0 ? 0 : 1;
}
