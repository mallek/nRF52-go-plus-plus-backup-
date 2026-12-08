// Host tests for pp_gachi_tracks: the role that plays for each streak state.
// Or all host tests: bash tests/run.sh

#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "pp_gachi_tracks.h"

static int failures = 0;

#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) {                                                     \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);      \
      ++failures;                                                      \
    }                                                                  \
  } while (0)

static uint32_t bits(std::initializer_list<PpAnimRole> roles)
{
  uint32_t m = 0;
  for (PpAnimRole r : roles) {
    m |= 1u << r;
  }
  return m;
}

static const uint32_t kAll = 0xFFFFFFFFu;

static void testDefaultWithEverything()
{
  const PpTrack* t = ppTrackFor("pmd", 4);
  PpTrackPlay p = ppTrackResolve(t, PP_TS_STEP1, kAll);
  CHECK(p.role == PP_ROLE_CHEER && p.times == 1);
  p = ppTrackResolve(t, PP_TS_STEP2, kAll);
  CHECK(p.role == PP_ROLE_JUMP && p.times == 2);
  p = ppTrackResolve(t, PP_TS_STEP3, kAll);
  CHECK(p.role == PP_ROLE_SHOWOFF && p.times == 1);
  p = ppTrackResolve(t, PP_TS_STEP4, kAll);
  CHECK(p.role == PP_ROLE_BIG && p.times == 1);
  CHECK(ppTrackResolve(t, PP_TS_EXTRA, kAll).role == PP_ROLE_JUMP);
  CHECK(ppTrackResolve(t, PP_TS_BROKEN_SMALL, kAll).role == PP_ROLE_SAD);
  CHECK(ppTrackResolve(t, PP_TS_BROKEN_BIG, kAll).role == PP_ROLE_SAD_BIG);
  CHECK(ppTrackResolve(t, PP_TS_BROKEN_FAINT, kAll).role == PP_ROLE_FAINT);
  CHECK(ppTrackResolve(t, PP_TS_COOLED, kAll).role == PP_ROLE_WAIT);
  CHECK(ppTrackResolve(t, PP_TS_SPIN_GOT, kAll).role == PP_ROLE_CHEER);
  CHECK(ppTrackResolve(t, PP_TS_SPIN_FULL, kAll).role == PP_ROLE_REFUSE);
  p = ppTrackResolve(t, PP_TS_SPIN_LOOK, kAll);
  CHECK(p.role == PP_ROLE_FIDGET && p.anim != nullptr && std::strcmp(p.anim, "LookUp") == 0);
  // Stances: strolls while calm and on the low steps, stands on the high ones.
  for (PpTrackState s : {PP_TS_CALM, PP_TS_L1, PP_TS_L2}) {
    p = ppTrackResolve(t, s, kAll);
    CHECK(p.role == PP_ROLE_IDLE && (p.flags & PP_TF_STAND) == 0);
  }
  for (PpTrackState s : {PP_TS_L3, PP_TS_L4}) {
    p = ppTrackResolve(t, s, kAll);
    CHECK(p.role == PP_ROLE_IDLE && (p.flags & PP_TF_STAND) != 0);
  }
  CHECK((ppTrackResolve(t, PP_TS_CALM, kAll).flags & (PP_TF_NO_ALERT | PP_TF_NO_SPIN)) == 0);
}

static void testDefaultFallsBack()
{
  const PpTrack* t = ppTrackFor("pmd", 4);
  const uint32_t hopOnly = bits({PP_ROLE_IDLE, PP_ROLE_WALK, PP_ROLE_JUMP});
  CHECK(ppTrackResolve(t, PP_TS_STEP1, hopOnly).role == PP_ROLE_NONE);
  PpTrackPlay p = ppTrackResolve(t, PP_TS_STEP2, hopOnly);
  CHECK(p.role == PP_ROLE_JUMP && p.times == 2);
  p = ppTrackResolve(t, PP_TS_STEP3, hopOnly);
  CHECK(p.role == PP_ROLE_JUMP && p.times == 1);
  p = ppTrackResolve(t, PP_TS_STEP4, hopOnly);
  CHECK(p.role == PP_ROLE_JUMP && p.times == 2);
  CHECK(ppTrackResolve(t, PP_TS_BROKEN_BIG, hopOnly).role == PP_ROLE_NONE);
  // A long sad when there is no faint, the short sad when there is no long one.
  const uint32_t sads = bits({PP_ROLE_IDLE, PP_ROLE_SAD, PP_ROLE_SAD_BIG});
  CHECK(ppTrackResolve(t, PP_TS_BROKEN_FAINT, sads).role == PP_ROLE_SAD_BIG);
  CHECK(ppTrackResolve(t, PP_TS_BROKEN_BIG, bits({PP_ROLE_IDLE, PP_ROLE_SAD})).role == PP_ROLE_SAD);
  CHECK(ppTrackResolve(t, PP_TS_STEP1, bits({PP_ROLE_IDLE, PP_ROLE_HAPPY})).role == PP_ROLE_HAPPY);
  // No head shake for a full pantry: the small slump.
  CHECK(ppTrackResolve(t, PP_TS_SPIN_FULL, bits({PP_ROLE_IDLE, PP_ROLE_SAD})).role == PP_ROLE_SAD);
  CHECK(ppTrackResolve(t, PP_TS_STEP4, bits({PP_ROLE_IDLE, PP_ROLE_SHOWOFF, PP_ROLE_JUMP})).role == PP_ROLE_SHOWOFF);
}

static void testNothingToShow()
{
  const PpTrack* t = ppTrackFor("pmd", 4);
  const uint32_t bare = bits({PP_ROLE_IDLE, PP_ROLE_WALK});
  for (uint8_t s = PP_TS_STEP1; s < PP_TS_COUNT; ++s) {
    CHECK(ppTrackResolve(t, static_cast<PpTrackState>(s), bare).role == PP_ROLE_NONE);
  }
  CHECK(ppTrackResolve(t, PP_TS_CALM, bare).role == PP_ROLE_IDLE);
  CHECK(ppTrackResolve(t, PP_TS_L4, bare).role == PP_ROLE_IDLE);
  // A broken streak with nothing sad to play asks for the plain flop; nothing else does.
  for (uint8_t s = PP_TS_CALM; s < PP_TS_COUNT; ++s) {
    const bool broken = s == PP_TS_BROKEN_SMALL || s == PP_TS_BROKEN_BIG || s == PP_TS_BROKEN_FAINT;
    CHECK(((ppTrackResolve(t, static_cast<PpTrackState>(s), bare).flags & PP_TF_FLOP) != 0) == broken);
    CHECK((ppTrackResolve(t, static_cast<PpTrackState>(s), kAll).flags & PP_TF_FLOP) == 0);
  }
  // A row that says "nothing" for a broken streak means it: no flop.
  CHECK(ppTrackResolve(ppTrackFor("pmd", 143), PP_TS_BROKEN_BIG, bare).flags == 0);
  // Out of range asks for nothing.
  CHECK(ppTrackResolve(t, PP_TS_COUNT, kAll).role == PP_ROLE_NONE);
  CHECK(ppTrackResolve(nullptr, PP_TS_STEP1, kAll).role == PP_ROLE_CHEER);
}

static void testOwnTrack()
{
  const PpTrack* own = ppTrackFor("pmd", 143);
  const PpTrack* def = ppTrackFor("pmd", 4);
  CHECK(own != nullptr && def != nullptr && own != def);
  CHECK(ppTrackFor("other", 143) == def);
  CHECK(ppTrackFor(nullptr, 0) == def);
  CHECK(ppTrackFor("", 143) == def);
  const uint32_t had = bits({PP_ROLE_IDLE, PP_ROLE_WALK, PP_ROLE_SLEEP, PP_ROLE_WAKE, PP_ROLE_JUMP, PP_ROLE_HAPPY});
  PpTrackPlay p = ppTrackResolve(own, PP_TS_CALM, had);
  CHECK(p.role == PP_ROLE_SLEEP);
  CHECK(p.flags == (PP_TF_STAND | PP_TF_NO_ALERT | PP_TF_NO_SPIN));
  CHECK(ppTrackResolve(own, PP_TS_STEP1, had).role == PP_ROLE_WAKE);
  p = ppTrackResolve(own, PP_TS_L1, had);
  CHECK(p.role == PP_ROLE_SLEEP && (p.flags & PP_TF_STAND) != 0);
  CHECK(ppTrackResolve(own, PP_TS_STEP2, had).role == PP_ROLE_WAKE);
  p = ppTrackResolve(own, PP_TS_L2, had);
  CHECK(p.role == PP_ROLE_IDLE && (p.flags & PP_TF_STAND) != 0);
  CHECK(ppTrackResolve(own, PP_TS_STEP3, had).role == PP_ROLE_NONE);
  p = ppTrackResolve(own, PP_TS_L3, had);
  CHECK(p.role == PP_ROLE_IDLE && (p.flags & PP_TF_STAND) == 0);
  p = ppTrackResolve(own, PP_TS_STEP4, had);
  CHECK(p.role == PP_ROLE_JUMP && p.times == 2);
  p = ppTrackResolve(own, PP_TS_L4, had);
  CHECK(p.role == PP_ROLE_IDLE && (p.flags & PP_TF_STAND) != 0);
  for (PpTrackState s : {PP_TS_BROKEN_SMALL, PP_TS_BROKEN_BIG, PP_TS_BROKEN_FAINT, PP_TS_COOLED}) {
    CHECK(ppTrackResolve(own, s, kAll).role == PP_ROLE_NONE);
  }
  // What the row does not set is the default's.
  CHECK(ppTrackResolve(own, PP_TS_SPIN_GOT, had).role == ppTrackResolve(def, PP_TS_SPIN_GOT, had).role);
  CHECK(ppTrackResolve(own, PP_TS_EXTRA, had).role == PP_ROLE_JUMP);
  // Nothing to wake with: it sleeps through the first catches without a hop in its sleep,
  // and is simply up at the second.
  const uint32_t noWake = had & ~(1u << PP_ROLE_WAKE);
  CHECK(ppTrackResolve(own, PP_TS_STEP1, noWake).role == PP_ROLE_NONE);
  CHECK(ppTrackResolve(own, PP_TS_STEP2, noWake).role == PP_ROLE_NONE);
  CHECK(ppTrackResolve(own, PP_TS_L2, noWake).role == PP_ROLE_IDLE);
  // A role the row names but the pet lacks: the default for that state.
  const uint32_t noSleep = had & ~(1u << PP_ROLE_SLEEP);
  p = ppTrackResolve(own, PP_TS_CALM, noSleep);
  CHECK(p.role == PP_ROLE_IDLE && p.flags == 0);
}

int main()
{
  testDefaultWithEverything();
  testDefaultFallsBack();
  testNothingToShow();
  testOwnTrack();
  if (failures == 0) {
    std::printf("gachi_tracks: all passed\n");
  }
  return failures == 0 ? 0 : 1;
}
