// Host tests for pp_stage_marks: the small event marks and the reaction cooldown.
// Or all host tests: bash tests/run.sh

#include <cstdio>

#include "pp_stage_marks.h"

static int failures = 0;

#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) {                                                     \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);      \
      ++failures;                                                      \
    }                                                                  \
  } while (0)

static uint8_t frame(const PpMarks& m, PpMarkKind k, uint32_t now, bool anims = true)
{
  return ppMarkView(m, k, anims, now).frame;
}

static void testCatchPopsInThenHolds()
{
  PpMarks m;
  ppMarksInit(m);
  CHECK(frame(m, PP_MARK_CATCH, 0) == PP_MARK_GONE);
  ppMarksAdd(m, PP_MARK_CATCH, -20, true, 1000);
  CHECK(frame(m, PP_MARK_CATCH, 1000) == 0);
  CHECK(frame(m, PP_MARK_CATCH, 1079) == 0);
  CHECK(frame(m, PP_MARK_CATCH, 1080) == 1);
  CHECK(frame(m, PP_MARK_CATCH, 1160) == 2);
  CHECK(frame(m, PP_MARK_CATCH, 1240) == 3);
  CHECK(frame(m, PP_MARK_CATCH, 4999) == 3);
  CHECK(frame(m, PP_MARK_CATCH, 5000) == PP_MARK_GONE);
  PpMarkView v = ppMarkView(m, PP_MARK_CATCH, true, 1500);
  CHECK(v.count == 1);
  CHECK(v.dx == -20);
}

static void testRepeatAddsThePillAndRestartsTheHold()
{
  PpMarks m;
  ppMarksInit(m);
  ppMarksAdd(m, PP_MARK_CATCH, -20, true, 1000);
  ppMarksAdd(m, PP_MARK_CATCH, 30, true, 2500);
  PpMarkView v = ppMarkView(m, PP_MARK_CATCH, true, 2500);
  // No pop-in again: it stays held, where it first spawned.
  CHECK(v.frame == 3);
  CHECK(v.count == 2);
  CHECK(v.dx == -20);
  CHECK(frame(m, PP_MARK_CATCH, 6499) == 3);
  CHECK(frame(m, PP_MARK_CATCH, 6500) == PP_MARK_GONE);
  for (uint32_t i = 0; i < 120; ++i) {
    ppMarksAdd(m, PP_MARK_CATCH, 0, true, 3000 + i);
  }
  CHECK(PP_MARK_COUNT_MAX == 99);
  CHECK(ppMarkView(m, PP_MARK_CATCH, true, 3200).count == PP_MARK_COUNT_MAX);
  // After it has gone, a catch in the same run pops in fresh at the new spot and keeps
  // the run's count.
  ppMarksAdd(m, PP_MARK_CATCH, 40, true, 9000);
  v = ppMarkView(m, PP_MARK_CATCH, true, 9000);
  CHECK(v.frame == 0);
  CHECK(v.count == PP_MARK_COUNT_MAX);
  CHECK(v.dx == 40);
  // A quiet spell ends the run: the next one is x1 again.
  ppMarksAdd(m, PP_MARK_CATCH, 0, true, 9000 + PP_MARK_RUN_MS);
  CHECK(ppMarkView(m, PP_MARK_CATCH, true, 9000 + PP_MARK_RUN_MS).count == 1);
}

static void testRunCountsSpacedCatches()
{
  PpMarks m;
  ppMarksInit(m);
  // Catches 12 s apart: each pops in on its own, and the pill counts the run.
  ppMarksAdd(m, PP_MARK_CATCH, 0, true, 0);
  ppMarksAdd(m, PP_MARK_CATCH, 0, true, 12000);
  PpMarkView v = ppMarkView(m, PP_MARK_CATCH, true, 12000);
  CHECK(v.frame == 0);
  CHECK(v.count == 2);
  ppMarksAdd(m, PP_MARK_CATCH, 0, true, 24000);
  CHECK(ppMarkView(m, PP_MARK_CATCH, true, 24500).count == 3);
  // Spins keep their own run.
  ppMarksAdd(m, PP_MARK_SPIN, 0, true, 25000);
  CHECK(ppMarkView(m, PP_MARK_SPIN, true, 25000).count == 1);
}

static void testFleeReplaysWithNoHold()
{
  PpMarks m;
  ppMarksInit(m);
  ppMarksAdd(m, PP_MARK_FLEE, 10, true, 0);
  CHECK(frame(m, PP_MARK_FLEE, 0) == 0);
  // The full puff lingers, then goes to outline and dots.
  CHECK(frame(m, PP_MARK_FLEE, 80) == 1);
  CHECK(frame(m, PP_MARK_FLEE, 719) == 1);
  CHECK(frame(m, PP_MARK_FLEE, 720) == 2);
  CHECK(frame(m, PP_MARK_FLEE, 800) == 3);
  CHECK(frame(m, PP_MARK_FLEE, 880) == PP_MARK_GONE);
  ppMarksAdd(m, PP_MARK_FLEE, 10, true, 100);
  ppMarksAdd(m, PP_MARK_FLEE, 50, true, 200);
  CHECK(frame(m, PP_MARK_FLEE, 200) == 0);
  CHECK(ppMarkView(m, PP_MARK_FLEE, true, 200).count == 1);
  CHECK(ppMarkView(m, PP_MARK_FLEE, true, 200).dx == 10);
}

static void testSpinKinds()
{
  PpMarks m;
  ppMarksInit(m);
  ppMarksAdd(m, PP_MARK_SPIN, 0, true, 0);
  CHECK(frame(m, PP_MARK_SPIN, 160) == 2);   // lands, squashed
  CHECK(frame(m, PP_MARK_SPIN, 240) == 3);   // rests
  CHECK(frame(m, PP_MARK_SPIN, 3999) == 3);
  CHECK(frame(m, PP_MARK_SPIN, 4000) == PP_MARK_GONE);
  ppMarksAdd(m, PP_MARK_SPIN_DOWN, 0, true, 0);
  CHECK(frame(m, PP_MARK_SPIN_DOWN, 160) == 2);
  CHECK(frame(m, PP_MARK_SPIN_DOWN, 240) == PP_MARK_GONE);
  ppMarksAdd(m, PP_MARK_SPIN_HOLLOW, 0, true, 0);
  CHECK(frame(m, PP_MARK_SPIN_HOLLOW, 0) == 0);
  CHECK(frame(m, PP_MARK_SPIN_HOLLOW, 80) == 1);
  CHECK(frame(m, PP_MARK_SPIN_HOLLOW, 999) == 1);
  CHECK(frame(m, PP_MARK_SPIN_HOLLOW, 1000) == PP_MARK_GONE);
  // A hollow berry never shows a count.
  ppMarksAdd(m, PP_MARK_SPIN_HOLLOW, 0, true, 2000);
  ppMarksAdd(m, PP_MARK_SPIN_HOLLOW, 0, true, 2100);
  CHECK(ppMarkView(m, PP_MARK_SPIN_HOLLOW, true, 2100).count == 1);
}

static void testDisk()
{
  // A spin's disk: pops in, spins about a second, fades. 1.6 s in all, no count.
  PpMarks m;
  ppMarksInit(m);
  ppMarksAdd(m, PP_MARK_DISK, 30, true, 0);
  CHECK(frame(m, PP_MARK_DISK, 0) == 0);
  CHECK(frame(m, PP_MARK_DISK, 80) == 1);
  CHECK(frame(m, PP_MARK_DISK, 160) == 2);
  CHECK(frame(m, PP_MARK_DISK, 1599) == 19);
  CHECK(frame(m, PP_MARK_DISK, 1600) == PP_MARK_GONE);
  CHECK(ppMarkView(m, PP_MARK_DISK, true, 100).count == 1);
  CHECK(ppMarkView(m, PP_MARK_DISK, true, 100).dx == 30);
  // Another spin while it is up keeps it spinning: no second pop-in, and its time restarts.
  ppMarksAdd(m, PP_MARK_DISK, 30, true, 5000);
  ppMarksAdd(m, PP_MARK_DISK, -60, true, 5800);
  CHECK(frame(m, PP_MARK_DISK, 5800) == 2);
  CHECK(ppMarkView(m, PP_MARK_DISK, true, 5800).dx == 30);      // it stays where it was
  CHECK(frame(m, PP_MARK_DISK, 5800 + 1440 - 1) == 19);
  CHECK(frame(m, PP_MARK_DISK, 5800 + 1440) == PP_MARK_GONE);
  // After it has gone the next one pops in.
  ppMarksAdd(m, PP_MARK_DISK, 0, true, 9000);
  CHECK(frame(m, PP_MARK_DISK, 9000) == 0);
  // With animations off it is one still picture.
  PpMarks still;
  ppMarksInit(still);
  ppMarksAdd(still, PP_MARK_DISK, 0, false, 0);
  CHECK(frame(still, PP_MARK_DISK, 0, false) == frame(still, PP_MARK_DISK, 3000, false));
  CHECK(frame(still, PP_MARK_DISK, 0, false) != PP_MARK_GONE);
  CHECK(frame(still, PP_MARK_DISK, PP_MARK_HOLD_MS, false) == PP_MARK_GONE);
}

static void testGivenCount()
{
  // The caller can say the count: the catch streak, which a flee resets and a run does not.
  PpMarks m;
  ppMarksInit(m);
  ppMarksAddCount(m, PP_MARK_CATCH, 0, 37, true, 0);
  CHECK(ppMarkView(m, PP_MARK_CATCH, true, 100).count == 37);
  ppMarksAddCount(m, PP_MARK_CATCH, 0, 38, true, 500);        // still showing: same mark, new count
  CHECK(ppMarkView(m, PP_MARK_CATCH, true, 600).count == 38);
  CHECK(frame(m, PP_MARK_CATCH, 600) == 3);
  ppMarksAddCount(m, PP_MARK_CATCH, 0, 200, true, 700);
  CHECK(ppMarkView(m, PP_MARK_CATCH, true, 800).count == 99);
  ppMarksAddCount(m, PP_MARK_CATCH, 0, 0, true, 900);
  CHECK(ppMarkView(m, PP_MARK_CATCH, true, 1000).count == 1);
  // A fresh streak after the mark has gone starts at what it is told, not at the old run.
  ppMarksAddCount(m, PP_MARK_CATCH, 0, 1, true, 10000);
  CHECK(ppMarkView(m, PP_MARK_CATCH, true, 10000).count == 1);
  CHECK(frame(m, PP_MARK_CATCH, 10000) == 0);
}

static void testAnimationsOffIsAStillPicture()
{
  PpMarks m;
  ppMarksInit(m);
  ppMarksAdd(m, PP_MARK_CATCH, 0, false, 0);
  ppMarksAdd(m, PP_MARK_FLEE, 0, false, 0);
  CHECK(frame(m, PP_MARK_CATCH, 0, false) == 3);
  CHECK(frame(m, PP_MARK_FLEE, 0, false) == 1);
  CHECK(frame(m, PP_MARK_FLEE, 3999, false) == 1);
  CHECK(frame(m, PP_MARK_FLEE, 4000, false) == PP_MARK_GONE);
}

static void testExpireForgets()
{
  PpMarks m;
  ppMarksInit(m);
  ppMarksAdd(m, PP_MARK_CATCH, 0, true, 0);
  ppMarksExpire(m, true, 1000);
  CHECK(m.m[PP_MARK_CATCH].live);
  ppMarksExpire(m, true, 4000);
  CHECK(!m.m[PP_MARK_CATCH].live);
  // Long after, near a wrap, it stays gone.
  CHECK(frame(m, PP_MARK_CATCH, 0xFFFFFFF0u) == PP_MARK_GONE);
}

static void testFirstCatchReactsThenCooldown()
{
  PpReactGate g;
  ppReactGateInit(g);
  CHECK(ppReactGateOnEvent(g, PP_FEEDBACK_CAUGHT, true, 1000) == PP_REACT_HAPPY);
  // Inside the cooldown: marks only.
  CHECK(ppReactGateOnEvent(g, PP_FEEDBACK_CAUGHT, true, 2000) == PP_REACT_NONE);
  CHECK(ppReactGateOnEvent(g, PP_FEEDBACK_POKEMON_NEARBY, true, 3000) == PP_REACT_NONE);
  // After it, the next catch reacts again.
  CHECK(ppReactGateOnEvent(g, PP_FEEDBACK_CAUGHT, true, 1000 + PP_REACT_COOLDOWN_MS) == PP_REACT_HAPPY);
}

static void testNearbyIsTheBubbleAndStartsTheCooldown()
{
  PpReactGate g;
  ppReactGateInit(g);
  CHECK(ppReactGateOnEvent(g, PP_FEEDBACK_POKEMON_NEARBY, true, 0) == PP_REACT_BUBBLE);
  CHECK(ppReactGateOnEvent(g, PP_FEEDBACK_CAUGHT, true, 3000) == PP_REACT_NONE);
}

static void testFleeNeverReacts()
{
  PpReactGate g;
  ppReactGateInit(g);
  CHECK(ppReactGateOnEvent(g, PP_FEEDBACK_FLED, true, 0) == PP_REACT_NONE);
  CHECK(ppReactGateOnEvent(g, PP_FEEDBACK_FLED, true, 100000) == PP_REACT_NONE);
  // A burst of only flees is forgotten, never summed up.
  CHECK(ppReactGateTick(g, true, 200000) == PP_REACT_NONE);
  CHECK(!g.burst);
}

static void testBurstSummary()
{
  PpReactGate g;
  ppReactGateInit(g);
  CHECK(ppReactGateOnEvent(g, PP_FEEDBACK_CAUGHT, true, 0) == PP_REACT_HAPPY);
  ppReactGateOnEvent(g, PP_FEEDBACK_CAUGHT, true, 5000);
  ppReactGateOnEvent(g, PP_FEEDBACK_FLED, true, 6000);
  ppReactGateOnEvent(g, PP_FEEDBACK_CAUGHT, true, 18000);
  // Still cooling, and not quiet long enough.
  CHECK(ppReactGateTick(g, true, 19000) == PP_REACT_NONE);
  CHECK(ppReactGateTick(g, true, 21000) == PP_REACT_NONE);
  CHECK(ppReactGateTick(g, true, 18000 + PP_BURST_QUIET_MS) == PP_REACT_HAPPY);
  // Once only.
  CHECK(ppReactGateTick(g, true, 60000) == PP_REACT_NONE);
}

static void testDarkBurstWaitsForTheScreen()
{
  PpReactGate g;
  ppReactGateInit(g);
  // A dark screen cannot play: the catches count toward the burst.
  CHECK(ppReactGateOnEvent(g, PP_FEEDBACK_CAUGHT, false, 0) == PP_REACT_NONE);
  CHECK(ppReactGateOnEvent(g, PP_FEEDBACK_CAUGHT, false, 1000) == PP_REACT_NONE);
  CHECK(ppReactGateTick(g, false, 60000) == PP_REACT_NONE);
  CHECK(g.burst);
  // Lit: one summary.
  CHECK(ppReactGateTick(g, true, 61000) == PP_REACT_HAPPY);
  CHECK(!g.burst);
}

static void testMostlyFleesIsNoSummary()
{
  PpReactGate g;
  ppReactGateInit(g);
  ppReactGateOnEvent(g, PP_FEEDBACK_CAUGHT, false, 0);
  ppReactGateOnEvent(g, PP_FEEDBACK_FLED, false, 100);
  CHECK(ppReactGateTick(g, true, 10000) == PP_REACT_NONE);
  CHECK(!g.burst);
}

int main()
{
  testCatchPopsInThenHolds();
  testRepeatAddsThePillAndRestartsTheHold();
  testRunCountsSpacedCatches();
  testFleeReplaysWithNoHold();
  testSpinKinds();
  testDisk();
  testGivenCount();
  testAnimationsOffIsAStillPicture();
  testExpireForgets();
  testFirstCatchReactsThenCooldown();
  testNearbyIsTheBubbleAndStartsTheCooldown();
  testFleeNeverReacts();
  testBurstSummary();
  testDarkBurstWaitsForTheScreen();
  testMostlyFleesIsNoSummary();
  if (failures == 0) {
    std::printf("stage marks: all passed\n");
    return 0;
  }
  std::printf("stage marks: %d failed\n", failures);
  return 1;
}
