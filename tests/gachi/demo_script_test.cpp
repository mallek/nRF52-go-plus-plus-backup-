// Host tests for pp_demo_script: the scripted demo is sorted, has what it should, and
// drives the director through every step of the streak.
// Or all host tests: bash tests/run.sh

#include <cstdio>
#include <initializer_list>
#include <vector>

#include "pp_demo_script.h"
#include "pp_gachi_director.h"

static int failures = 0;

#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) {                                                     \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);      \
      ++failures;                                                      \
    }                                                                  \
  } while (0)

static uint16_t countOf(PpFeedbackEvent e)
{
  uint16_t n = 0;
  for (uint16_t i = 0; i < ppDemoStepCount(); ++i) {
    if (ppDemoStepAt(i).event == e) {
      ++n;
    }
  }
  return n;
}

static void testShape()
{
  const uint16_t n = ppDemoStepCount();
  CHECK(n >= 2);
  CHECK(PP_DEMO_SEED == 0x5EED1234u);
  CHECK(ppDemoStepAt(0).atMs >= 3000);
  for (uint16_t i = 1; i < n; ++i) {
    CHECK(ppDemoStepAt(i).atMs >= ppDemoStepAt(i - 1).atMs);
  }
  CHECK(countOf(PP_FEEDBACK_CAUGHT) == 10);
  CHECK(countOf(PP_FEEDBACK_POKESTOP_SPUN) == 2);
  CHECK(countOf(PP_FEEDBACK_FLED) == 1);
  CHECK(countOf(PP_FEEDBACK_POKEMON_NEARBY) == 2);
  CHECK(countOf(PP_FEEDBACK_DISCONNECTED) == 1);
  CHECK(countOf(PP_FEEDBACK_READY) == 1);
  // Both spins have room for the berry.
  for (uint16_t i = 0; i < n; ++i) {
    if (ppDemoStepAt(i).event == PP_FEEDBACK_POKESTOP_SPUN) {
      CHECK(ppDemoStepAt(i).berry);
    }
  }
  // The link drops, then comes back, and the last step is the end: no event, about 75 s.
  uint16_t off = 0, on = 0;
  for (uint16_t i = 0; i < n; ++i) {
    if (ppDemoStepAt(i).event == PP_FEEDBACK_DISCONNECTED) {
      off = i;
    }
    if (ppDemoStepAt(i).event == PP_FEEDBACK_READY) {
      on = i;
    }
  }
  CHECK(off < on && ppDemoStepAt(on).atMs - ppDemoStepAt(off).atMs >= 4000);
  CHECK(ppDemoStepAt(n - 1).event == PP_FEEDBACK_NONE);
  CHECK(countOf(PP_FEEDBACK_NONE) == 1);
  CHECK(ppDemoStepAt(n - 1).atMs >= 70000 && ppDemoStepAt(n - 1).atMs <= 80000);
  // Past the end: the end.
  CHECK(ppDemoStepAt(n + 5).event == PP_FEEDBACK_NONE);
}

static void testDrivesTheDirector()
{
  PpDirector d;
  ppDirectorInit(d);
  std::vector<uint8_t> beats;
  uint16_t bubbles = 0, disks = 0;
  uint16_t next = 0;
  const uint32_t end = ppDemoStepAt(ppDemoStepCount() - 1).atMs;
  for (uint32_t t = 0; t <= end; t += 100) {
    while (next < ppDemoStepCount() && ppDemoStepAt(next).atMs <= t) {
      const PpDemoStep& s = ppDemoStepAt(next++);
      if (s.event == PP_FEEDBACK_NONE) {
        continue;
      }
      PpCue c = ppDirectorOnEvent(d, s.event, s.berry, true, 0, t);
      for (uint8_t b : {c.beat, c.beat2}) {
        if (b != PP_TS_COUNT) {
          beats.push_back(b);
        }
      }
      bubbles += c.bubble ? 1 : 0;
      disks += c.disk ? 1 : 0;
    }
    PpCue c = ppDirectorTick(d, true, t);
    if (c.beat != PP_TS_COUNT) {
      beats.push_back(c.beat);
    }
  }
  // The whole ladder, a long streak lost, a spin from calm, and the start of a new streak.
  const std::vector<uint8_t> want = {PP_TS_STEP1, PP_TS_STEP2, PP_TS_STEP3, PP_TS_STEP4, PP_TS_BROKEN_FAINT,
                                     PP_TS_SPIN_LOOK, PP_TS_SPIN_GOT, PP_TS_STEP1, PP_TS_STEP2};
  CHECK(beats == want);
  CHECK(bubbles == 2);
  CHECK(disks == 2);
  CHECK(d.streak.count == 0);       // the disconnect ended it
}

int main()
{
  testShape();
  testDrivesTheDirector();
  if (failures == 0) {
    std::printf("demo_script: all passed\n");
  }
  return failures == 0 ? 0 : 1;
}
