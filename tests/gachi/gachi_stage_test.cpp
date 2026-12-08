// Host tests for pp_gachi_stage. Build + run from this folder (WSL or any g++):
//   g++ -std=c++17 -Wall -Wextra -Werror -I../../code/nrf_emulator/pgpemu_xiao
//       gachi_stage_test.cpp ../../code/nrf_emulator/pgpemu_xiao/pp_gachi_stage.cpp -o t
//   ./t
// Or all host tests: bash tests/run.sh

#include <cstdio>
#include <initializer_list>

#include "pp_gachi_stage.h"

static int failures = 0;

#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) {                                                     \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);      \
      ++failures;                                                      \
    }                                                                  \
  } while (0)

static const uint16_t kIdleMs[4] = {200, 100, 100, 100};
static const uint16_t kHopMs[10] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
static const uint16_t kSleepMs[2] = {500, 600};
static const uint16_t kEatMs[4] = {100, 100, 100, 100};
static const uint16_t kWalkMs[4] = {100, 100, 100, 100};

static PpStageTimings fixture()
{
  PpStageTimings t = {};
  t.anim[PP_SANIM_IDLE] = {4, kIdleMs};
  t.anim[PP_SANIM_HOP] = {10, kHopMs};
  t.anim[PP_SANIM_SLEEP] = {2, kSleepMs};
  t.anim[PP_SANIM_EAT] = {4, kEatMs};
  t.anim[PP_SANIM_WALK] = {4, kWalkMs};
  return t;
}

static const PpStageTimings T = fixture();

static PpStagePose at(PpStage& st, uint32_t now)
{
  PpStagePose p = {};
  ppStagePose(st, T, now, p);
  return p;
}

static void idleStage(PpStage& st, uint32_t t0)
{
  ppStageInit(st, t0);
  ppStageSetBase(st, PP_STAGE_IDLE, t0);
}

static void testInitIsEmpty()
{
  PpStage st;
  ppStageInit(st, 1000);
  PpStagePose p = {};
  CHECK(ppStagePose(st, T, 1000, p));
  CHECK(p.emptyBall);
  CHECK(p.scene == PP_SCENE_MEADOW);
  CHECK(p.symbol == PP_SYM_NONE);
  CHECK(!ppStagePose(st, T, 1010, p));
  CHECK(!ppStageBusy(st, 1010));
}

static void testIdleLoops()
{
  // A pet that has just become idle stands still at the centre first.
  PpStage st;
  idleStage(st, 1000);
  PpStagePose p = at(st, 1000);
  CHECK(p.anim == PP_SANIM_IDLE && p.frame == 0 && p.dx == 0 && p.dy == 0);
  CHECK(p.scene == PP_SCENE_MEADOW && !p.emptyBall && !p.prop);
  p = at(st, 1500);
  CHECK(p.anim == PP_SANIM_IDLE && p.frame == 0 && p.dx == 0);
}

static void testChangedOnlyOnChange()
{
  PpStage st;
  idleStage(st, 0);
  PpStagePose p;
  CHECK(ppStagePose(st, T, 0, p));
  CHECK(!ppStagePose(st, T, 50, p));
  CHECK(!ppStagePose(st, T, 300, p));
}

static void testAsleepPose()
{
  PpStage st;
  ppStageInit(st, 0);
  ppStageSetBase(st, PP_STAGE_ASLEEP, 0);
  CHECK(at(st, 0).anim == PP_SANIM_SLEEP);
  CHECK(at(st, 0).frame == 0);
  CHECK(at(st, 499).frame == 0);
  CHECK(at(st, 500).frame == 1);
  CHECK(at(st, 1099).frame == 1);
  CHECK(at(st, 1100).frame == 0);
  PpStagePose p = at(st, 0);
  CHECK(p.scene == PP_SCENE_MEADOW_NIGHT);
  CHECK(p.symbol == PP_SYM_ZZZ);
  CHECK(p.symbolProgress == 0);
  CHECK(at(st, 1500).symbolProgress == 500);
  CHECK(at(st, 2997).symbolProgress == 999);
  CHECK(at(st, 3000).symbolProgress == 0);
}

static void testAnimationsOffIsStill()
{
  PpStage st;
  idleStage(st, 0);
  ppStageSetAnimations(st, false);
  PpStagePose p = {};
  CHECK(ppStagePose(st, T, 0, p));
  CHECK(p.anim == PP_SANIM_IDLE && p.frame == 0 && p.symbol == PP_SYM_NONE);
  CHECK(p.scene == PP_SCENE_MEADOW);
  for (uint32_t t = 100; t <= 10000; t += 100) {
    CHECK(!ppStagePose(st, T, t, p));
  }
  ppStageReact(st, PP_REACT_HAPPY, 10000);
  CHECK(!ppStageBusy(st, 10001));
  CHECK(!ppStagePose(st, T, 10001, p));
  ppStageStartPlay(st, PP_SCENE_BEACH, 10000);
  CHECK(!ppStageBusy(st, 10001));
  CHECK(!ppStagePose(st, T, 10001, p));

  ppStageSetBase(st, PP_STAGE_ASLEEP, 11000);
  CHECK(ppStagePose(st, T, 11000, p));
  CHECK(p.anim == PP_SANIM_IDLE && p.frame == 0 && p.symbol == PP_SYM_NONE);
  CHECK(p.scene == PP_SCENE_MEADOW_NIGHT);
  for (uint32_t t = 11100; t <= 21000; t += 100) {
    CHECK(!ppStagePose(st, T, t, p));
  }
}

static void testReactionLengths()
{
  CHECK(ppStageReactionMs(PP_REACT_HAPPY) == 1500);
  CHECK(ppStageReactionMs(PP_REACT_FLOP) == 2000);
  CHECK(ppStageReactionMs(PP_REACT_BERRY) == 1400);
  CHECK(ppStageReactionMs(PP_REACT_BERRY_FULL) == 1400);
  CHECK(ppStageReactionMs(PP_REACT_ALERT) == 1000);
  CHECK(ppStageReactionMs(PP_REACT_WAKE) == 800);
  CHECK(ppStageReactionMs(PP_REACT_NONE) == 0);
}

static void testHappyThenBackToIdle()
{
  PpStage st;
  idleStage(st, 0);
  ppStageReact(st, PP_REACT_HAPPY, 1000);
  PpStagePose p = at(st, 1000);
  CHECK(p.anim == PP_SANIM_HOP && p.symbol == PP_SYM_HEARTS && p.symbolProgress == 0);
  CHECK(ppStageBusy(st, 1000));
  p = at(st, 2499);
  CHECK(p.anim == PP_SANIM_HOP && p.symbol == PP_SYM_HEARTS);
  CHECK(p.symbolProgress == 999);
  CHECK(ppStageBusy(st, 2499));
  p = at(st, 2500);
  CHECK(p.anim == PP_SANIM_IDLE && p.symbol == PP_SYM_NONE);
  CHECK(!ppStageBusy(st, 2500));
  // hop frames loop: 50 ms each
  CHECK(at(st, 1000).frame == 0);
  ppStageReact(st, PP_REACT_HAPPY, 5000);
  CHECK(at(st, 5120).frame == 2);
}

static void testReactionReplaces()
{
  PpStage st;
  idleStage(st, 0);
  ppStageReact(st, PP_REACT_HAPPY, 1000);
  ppStageReact(st, PP_REACT_FLOP, 1300);
  PpStagePose p = at(st, 1300);
  CHECK(p.symbol == PP_SYM_NONE && !p.tipped && p.anim == PP_SANIM_IDLE);
  p = at(st, 1300 + 300);
  CHECK(p.tipped);
  p = at(st, 1300 + 400);
  CHECK(p.symbol == PP_SYM_STARS);
  p = at(st, 1300 + 2000);
  CHECK(!p.tipped && p.symbol == PP_SYM_NONE);
  CHECK(!ppStageBusy(st, 1300 + 2000));
  // Happy would have ended at 2500; Flop is still playing then
  CHECK(ppStageBusy(st, 2600));
  CHECK(at(st, 2600).symbol == PP_SYM_STARS);
}

static void testFlopTips()
{
  PpStage st;
  idleStage(st, 0);
  ppStageReact(st, PP_REACT_FLOP, 1000);
  CHECK(!at(st, 1299).tipped);
  CHECK(at(st, 1300).tipped);
  CHECK(at(st, 1699).tipped);
  CHECK(at(st, 2699).tipped);
  CHECK(!at(st, 2700).tipped);
  CHECK(at(st, 1299).dy == 0);
  CHECK(at(st, 1300).dy == -6);
  CHECK(at(st, 1499).dy == -6);
  CHECK(at(st, 1500).dy == 0);
  CHECK(at(st, 1399).symbol == PP_SYM_NONE);
  CHECK(at(st, 1400).symbol == PP_SYM_STARS);
  CHECK(at(st, 1400).symbolProgress == 200);
  CHECK(at(st, 1500).frame == 0 && at(st, 1500).anim == PP_SANIM_IDLE);
  CHECK(at(st, 1999).frame == 0);
}

static void testBerryHopsAfterDrop()
{
  PpStage st;
  idleStage(st, 0);
  ppStageReact(st, PP_REACT_BERRY, 1000);
  CHECK(at(st, 1000).anim == PP_SANIM_IDLE);
  CHECK(at(st, 1599).anim == PP_SANIM_IDLE);
  CHECK(at(st, 1600).anim == PP_SANIM_HOP);
  CHECK(at(st, 1600).frame == 0);
  CHECK(at(st, 1650).frame == 1);
  CHECK(at(st, 1000).symbol == PP_SYM_BERRY);
  CHECK(at(st, 1599).symbol == PP_SYM_BERRY);
  CHECK(at(st, 2399).symbol == PP_SYM_BERRY);
  CHECK(at(st, 2400).symbol == PP_SYM_NONE);
}

static void testBerryFull()
{
  PpStage st;
  idleStage(st, 0);
  ppStageReact(st, PP_REACT_BERRY_FULL, 1000);
  for (uint32_t t = 1000; t < 2400; t += 50) {
    PpStagePose p = at(st, t);
    CHECK(p.anim == PP_SANIM_IDLE);
    CHECK(p.symbol == PP_SYM_BERRY_BOUNCE);
  }
  CHECK(at(st, 1700).symbolProgress == 500);
}

static void testAlert()
{
  PpStage st;
  idleStage(st, 0);
  ppStageReact(st, PP_REACT_ALERT, 1000);
  CHECK(at(st, 1000).dy == -8);
  CHECK(at(st, 1249).dy == -8);
  CHECK(at(st, 1250).dy == 0);
  CHECK(at(st, 1500).symbol == PP_SYM_ALERT);
  CHECK(at(st, 1999).symbol == PP_SYM_ALERT);
  CHECK(at(st, 1250).frame == 0);
  CHECK(at(st, 1800).frame == 0);
  CHECK(at(st, 1800).anim == PP_SANIM_IDLE);
  CHECK(at(st, 2000).symbol == PP_SYM_NONE);
}

static void testWakeSetsIdle()
{
  PpStage st;
  ppStageInit(st, 0);
  ppStageSetBase(st, PP_STAGE_ASLEEP, 0);
  ppStageReact(st, PP_REACT_WAKE, 1000);
  CHECK(st.base == PP_STAGE_IDLE);
  PpStagePose p = at(st, 1000);
  CHECK(p.scene == PP_SCENE_MEADOW);
  CHECK(p.anim == PP_SANIM_HOP);
  CHECK(p.symbol == PP_SYM_NONE);
  CHECK(at(st, 1799).anim == PP_SANIM_HOP);
  CHECK(ppStageBusy(st, 1799));
  CHECK(at(st, 1800).anim == PP_SANIM_IDLE);
  CHECK(!ppStageBusy(st, 1800));
}

static void testWakeBriefDozesOff()
{
  // A sleeping pet woken for an action hops in daylight, then sleeps again by itself.
  PpStage st;
  ppStageInit(st, 0);
  ppStageSetBase(st, PP_STAGE_ASLEEP, 0);
  ppStageWakeBrief(st, 1000);
  CHECK(st.base == PP_STAGE_ASLEEP);
  PpStagePose p = at(st, 1000);
  CHECK(p.scene == PP_SCENE_MEADOW);
  CHECK(p.anim == PP_SANIM_HOP);
  CHECK(ppStageBusy(st, 1799));
  p = at(st, 1800);
  CHECK(p.anim == PP_SANIM_SLEEP && p.symbol == PP_SYM_ZZZ);
  CHECK(p.scene == PP_SCENE_MEADOW_NIGHT);
  // Only a sleeping pet: an awake one, an empty stage or Animations off do nothing.
  idleStage(st, 0);
  ppStageWakeBrief(st, 1000);
  CHECK(!ppStageBusy(st, 1000));
  ppStageInit(st, 0);
  ppStageWakeBrief(st, 1000);
  CHECK(!ppStageBusy(st, 1000));
  ppStageSetBase(st, PP_STAGE_ASLEEP, 0);
  ppStageSetAnimations(st, false);
  ppStageWakeBrief(st, 1000);
  CHECK(!ppStageBusy(st, 1000));
}

static void testMarksOnThePose()
{
  PpStage st;
  ppStageInit(st, 0);
  // No pet: no mark.
  ppStageMark(st, PP_MARK_CATCH, 0);
  CHECK(at(st, 0).marks[PP_MARK_CATCH].frame == PP_MARK_GONE);
  ppStageSetBase(st, PP_STAGE_IDLE, 0);
  ppStageMark(st, PP_MARK_CATCH, 1000);
  PpStagePose p = at(st, 1000);
  CHECK(p.marks[PP_MARK_CATCH].frame == 0);
  CHECK(p.marks[PP_MARK_FLEE].frame == PP_MARK_GONE);
  // The pet keeps doing what it was doing: no reaction, no symbol.
  CHECK(!ppStageBusy(st, 1000));
  CHECK(p.symbol == PP_SYM_NONE);
  // A new pop-in frame is a new pose.
  PpStagePose q = {};
  ppStagePose(st, T, 1050, q);
  CHECK(ppStagePose(st, T, 1100, q));
  CHECK(q.marks[PP_MARK_CATCH].frame == 1);
  // Gone after the hold.
  CHECK(at(st, 1000 + PP_MARK_HOLD_MS).marks[PP_MARK_CATCH].frame == PP_MARK_GONE);
  // Asleep, or in a play scene, marks are not shown.
  ppStageMark(st, PP_MARK_SPIN, 6000);
  ppStageSetBase(st, PP_STAGE_ASLEEP, 6000);
  CHECK(at(st, 6100).marks[PP_MARK_SPIN].frame == PP_MARK_GONE);
  ppStageSetBase(st, PP_STAGE_IDLE, 6200);
  CHECK(at(st, 6300).marks[PP_MARK_SPIN].frame != PP_MARK_GONE);
  ppStageStartPlay(st, PP_SCENE_BEACH, 6400);
  CHECK(at(st, 6500).marks[PP_MARK_SPIN].frame == PP_MARK_GONE);
}

static void testMarkWithAGivenCount()
{
  PpStage st;
  idleStage(st, 1000);
  ppStageMarkCount(st, PP_MARK_CATCH, 37, 2000);
  CHECK(at(st, 2300).marks[PP_MARK_CATCH].count == 37);
  ppStageMark(st, PP_MARK_DISK, 2000);
  CHECK(at(st, 2300).marks[PP_MARK_DISK].frame != PP_MARK_GONE);
  CHECK(at(st, 3700).marks[PP_MARK_DISK].frame == PP_MARK_GONE);
  PpStage empty;
  ppStageInit(empty, 0);
  ppStageMarkCount(empty, PP_MARK_CATCH, 5, 100);
  CHECK(at(empty, 200).marks[PP_MARK_CATCH].frame == PP_MARK_GONE);
}

static void testBubbleReaction()
{
  PpStage st;
  ppStageInit(st, 0);
  ppStageSetBase(st, PP_STAGE_IDLE, 0);
  ppStageReact(st, PP_REACT_BUBBLE, 1000);
  CHECK(at(st, 1100).symbol == PP_SYM_BUBBLE);
  CHECK(ppStageBusy(st, 1000 + 1600));
  CHECK(!ppStageBusy(st, 1000 + 1660));
}

static void testSignBase()
{
  CHECK(ppStageBaseFor(true, true, true) == PP_STAGE_SIGN);
  CHECK(ppStageBaseFor(true, false, true) == PP_STAGE_ASLEEP);   // no phone: asleep wins
  CHECK(ppStageBaseFor(false, true, true) == PP_STAGE_EMPTY);
  PpStage st;
  ppStageInit(st, 0);
  ppStageSetSign(st, PP_SIGN_BOX_FULL);
  ppStageSetBase(st, PP_STAGE_SIGN, 0);
  // Stopped by the sign in the home scene: no walk, the still frame, the sign on the pose.
  for (uint32_t t = 0; t < 20000; t += 250) {
    PpStagePose p = at(st, t);
    CHECK(p.sign == PP_SIGN_BOX_FULL);
    CHECK(p.scene == PP_SCENE_MEADOW);
    CHECK(p.dx == 0 && p.dy == 0);
    CHECK(p.anim == PP_SANIM_IDLE);
    CHECK(p.symbol == PP_SYM_NONE);
  }
  // The sign changes with the condition and redraws.
  PpStagePose p = {};
  ppStagePose(st, T, 20000, p);
  ppStageSetSign(st, PP_SIGN_NO_BALLS);
  CHECK(ppStagePose(st, T, 20000, p));
  CHECK(p.sign == PP_SIGN_NO_BALLS);
  // Reactions still play by the sign, and it stays up under them.
  ppStageReact(st, PP_REACT_HAPPY, 21000);
  CHECK(at(st, 21100).sign == PP_SIGN_NO_BALLS);
  CHECK(ppStageBusy(st, 21100));
  // Play takes the pet to a play scene: no sign there.
  ppStageStartPlay(st, PP_SCENE_BEACH, 30000);
  CHECK(at(st, 30100).sign == PP_SIGN_NONE);
  // Other bases never carry the sign.
  ppStageCancel(st);
  ppStageSetBase(st, PP_STAGE_IDLE, 40000);
  CHECK(at(st, 40000).sign == PP_SIGN_NONE);
  ppStageSetBase(st, PP_STAGE_ASLEEP, 41000);
  CHECK(at(st, 41000).sign == PP_SIGN_NONE);
}

static void testNoReactionWhenEmpty()
{
  PpStage st;
  ppStageInit(st, 0);
  ppStageReact(st, PP_REACT_HAPPY, 20);
  PpStagePose p = {};
  CHECK(ppStagePose(st, T, 10, p));
  CHECK(!ppStagePose(st, T, 30, p));
  CHECK(p.emptyBall);
  CHECK(!ppStageBusy(st, 30));
  ppStageReact(st, PP_REACT_WAKE, 40);
  CHECK(st.base == PP_STAGE_EMPTY);
}

static void testBaseChangeDropsReaction()
{
  PpStage st;
  idleStage(st, 0);
  ppStageReact(st, PP_REACT_HAPPY, 1000);
  ppStageSetBase(st, PP_STAGE_ASLEEP, 1100);
  PpStagePose p = at(st, 1100);
  CHECK(p.anim == PP_SANIM_SLEEP && p.symbol == PP_SYM_ZZZ);
  CHECK(!ppStageBusy(st, 1100));
}

static void testPlayWalk()
{
  // Play is a chase: a prop moves through the scene and the pet runs after it.
  PpStage st;
  idleStage(st, 0);
  ppStageStartPlay(st, PP_SCENE_BEACH, 1000);
  PpStagePose p = at(st, 1000);
  CHECK(p.scene == PP_SCENE_BEACH && p.prop && p.propKind == PP_PROP_BALL);
  bool sawLeft = false, sawRight = false, sawWalk = false;
  for (uint32_t e = 0; e <= 5000; e += 50) {
    p = at(st, 1000 + e);
    CHECK(p.prop && p.scene == PP_SCENE_BEACH);
    CHECK(p.dx >= -70 && p.dx <= 70);
    CHECK(p.propX >= -60 && p.propX <= 60);
    CHECK(p.propY < 0);
    if (e < 4200) {
      CHECK(p.symbol == PP_SYM_NONE);
      CHECK(p.anim == PP_SANIM_WALK || (p.anim == PP_SANIM_IDLE && p.frame == 0));
      if (p.anim == PP_SANIM_WALK) {
        sawWalk = true;
        if (p.mirror) {
          sawLeft = true;
        } else {
          sawRight = true;
        }
      }
    } else {
      CHECK(p.anim == PP_SANIM_HOP);
    }
  }
  CHECK(sawWalk && sawLeft && sawRight);
  // By the time it jumps, the pet has caught up with the prop.
  p = at(st, 1000 + 4200);
  int gap = p.dx - p.propX;
  CHECK(gap >= -16 && gap <= 16);
  CHECK(at(st, 1000 + 4600).symbol == PP_SYM_HEARTS);
  CHECK(!ppStageMomentDone(st, 1000 + 4999));
  CHECK(ppStageMomentDone(st, 1000 + 5000));
  CHECK(ppStageBusy(st, 1000 + 4999));
  // holds its last pose until cancelled
  PpStagePose last = at(st, 1000 + 5000);
  p = at(st, 1000 + 9000);
  CHECK(p.dx == last.dx && p.scene == PP_SCENE_BEACH && p.prop);
}

static void testChaseProps()
{
  PpStage st;
  idleStage(st, 0);
  CHECK(ppStagePropFor(PP_SCENE_MEADOW) == PP_PROP_BUTTERFLY);
  CHECK(ppStagePropFor(PP_SCENE_BEACH) == PP_PROP_BALL);
  CHECK(ppStagePropFor(PP_SCENE_FOREST) == PP_PROP_LEAF);
  CHECK(ppStagePropFor(PP_SCENE_CAMP_NIGHT) == PP_PROP_FIREFLY);
  ppStageStartPlay(st, PP_SCENE_CAMP_NIGHT, 100);
  CHECK(at(st, 200).propKind == PP_PROP_FIREFLY);
  // The same moment of a chase always looks the same.
  PpStage a, b;
  idleStage(a, 0);
  idleStage(b, 500);
  ppStageStartPlay(a, PP_SCENE_MEADOW, 1000);
  ppStageStartPlay(b, PP_SCENE_MEADOW, 9000);
  for (uint32_t e = 0; e <= 5000; e += 250) {
    PpStagePose pa = at(a, 1000 + e), pb = at(b, 9000 + e);
    CHECK(pa.dx == pb.dx && pa.propX == pb.propX && pa.propY == pb.propY && pa.anim == pb.anim && pa.mirror == pb.mirror);
  }
  // No prop outside play.
  ppStageCancel(a);
  CHECK(!at(a, 20000).prop);
}

static void testHomeScene()
{
  // The scene the pet last played in becomes its home scene.
  PpStage st;
  idleStage(st, 0);
  CHECK(at(st, 0).scene == PP_SCENE_MEADOW);
  ppStageSetHomeScene(st, PP_SCENE_BEACH);
  PpStagePose p = {};
  CHECK(ppStagePose(st, T, 10, p));
  CHECK(p.scene == PP_SCENE_BEACH);
  ppStageReact(st, PP_REACT_HAPPY, 100);
  CHECK(at(st, 200).scene == PP_SCENE_BEACH);
  // Asleep it is night: the night meadow, or the camp when the camp is home.
  ppStageSetBase(st, PP_STAGE_ASLEEP, 5000);
  CHECK(at(st, 5000).scene == PP_SCENE_MEADOW_NIGHT);
  ppStageReact(st, PP_REACT_WAKE, 6000);
  CHECK(at(st, 6100).scene == PP_SCENE_BEACH);
  ppStageSetHomeScene(st, PP_SCENE_CAMP_NIGHT);
  CHECK(at(st, 9000).scene == PP_SCENE_CAMP_NIGHT);
  ppStageSetBase(st, PP_STAGE_ASLEEP, 10000);
  CHECK(at(st, 10000).scene == PP_SCENE_CAMP_NIGHT);
  // Only the four play scenes can be home.
  ppStageSetHomeScene(st, PP_SCENE_FOREST);
  ppStageSetHomeScene(st, PP_SCENE_MEADOW_NIGHT);
  ppStageSetHomeScene(st, PP_SCENE_COUNT);
  ppStageSetBase(st, PP_STAGE_IDLE, 11000);
  CHECK(at(st, 11000).scene == PP_SCENE_FOREST);
  // With no pet the ball sits on the meadow.
  ppStageSetBase(st, PP_STAGE_EMPTY, 12000);
  CHECK(at(st, 12000).scene == PP_SCENE_MEADOW);
}

static void testWanderStaysOnStage()
{
  PpStage st;
  idleStage(st, 1000);
  st.rng = 12345;
  bool sawWalk = false, sawStill = false, sawBob = false, sawLeft = false, sawRight = false;
  int16_t prevDx = 0;
  bool first = true;
  for (uint32_t t = 1000; t < 1000 + 300000; t += 50) {
    PpStagePose p = at(st, t);
    CHECK(p.dx >= -PP_STAGE_WALK_SPAN && p.dx <= PP_STAGE_WALK_SPAN);
    CHECK(p.dy == 0 && !p.tipped && p.symbol == PP_SYM_NONE && !p.prop);
    CHECK(p.anim == PP_SANIM_IDLE || p.anim == PP_SANIM_WALK);
    if (p.anim == PP_SANIM_WALK) {
      sawWalk = true;
      if (!first && p.dx > prevDx) {
        CHECK(!p.mirror);
        sawRight = true;
      }
      if (!first && p.dx < prevDx) {
        CHECK(p.mirror);
        sawLeft = true;
      }
    } else {
      if (p.frame == 0) {
        sawStill = true;
      } else {
        sawBob = true;
      }
    }
    prevDx = p.dx;
    first = false;
  }
  CHECK(sawWalk && sawStill && sawBob && sawLeft && sawRight);
}

static void testWanderDeterministic()
{
  PpStage a, b;
  idleStage(a, 1000);
  idleStage(b, 1000);
  a.rng = 777;
  b.rng = 777;
  for (uint32_t t = 1000; t < 61000; t += 100) {
    PpStagePose pa = at(a, t), pb = at(b, t);
    CHECK(pa.dx == pb.dx && pa.anim == pb.anim && pa.frame == pb.frame && pa.mirror == pb.mirror);
  }
}

static void testNudgeStartsWalking()
{
  PpStage st;
  idleStage(st, 1000);
  st.rng = 99;
  ppStageNudge(st, 5000);
  PpStagePose p = at(st, 5200);
  CHECK(p.anim == PP_SANIM_WALK);
  // Nudging an empty, asleep, still or busy stage does nothing harmful.
  PpStage e;
  ppStageInit(e, 0);
  ppStageNudge(e, 100);
  CHECK(at(e, 200).emptyBall);
  PpStage off;
  idleStage(off, 0);
  ppStageSetAnimations(off, false);
  ppStageNudge(off, 100);
  p = at(off, 500);
  CHECK(p.anim == PP_SANIM_IDLE && p.frame == 0 && p.dx == 0);
}

static void testReactionKeepsSpot()
{
  PpStage st;
  idleStage(st, 1000);
  st.rng = 4242;
  uint32_t t = 1000;
  PpStagePose p = at(st, t);
  while (t < 120000 && p.dx == 0) {
    t += 50;
    p = at(st, t);
  }
  CHECK(p.dx != 0);
  int16_t spot = p.dx;
  ppStageReact(st, PP_REACT_HAPPY, t);
  for (uint32_t e = 0; e < 1500; e += 100) {
    p = at(st, t + e);
    CHECK(p.dx == spot && p.anim == PP_SANIM_HOP);
  }
  // After the reaction it carries on from where it stood.
  p = at(st, t + 1500);
  CHECK(p.dx == spot && p.anim == PP_SANIM_IDLE);
}

static void testPlayIgnoresReactions()
{
  PpStage st;
  idleStage(st, 0);
  ppStageStartPlay(st, PP_SCENE_FOREST, 1000);
  ppStageReact(st, PP_REACT_HAPPY, 1500);
  PpStagePose p = at(st, 1600);
  CHECK(p.prop && p.symbol == PP_SYM_NONE && p.scene == PP_SCENE_FOREST && p.anim != PP_SANIM_HOP);
}

static void testEvolveFlicker()
{
  PpStage st;
  idleStage(st, 0);
  ppStageStartEvolve(st, 1000);
  CHECK(at(st, 1000).oldForm);
  CHECK(at(st, 1249).oldForm);
  CHECK(!at(st, 1250).oldForm);
  CHECK(at(st, 1500).oldForm);
  CHECK(!at(st, 1000 + 1250).oldForm);
  CHECK(at(st, 1000 + 1500).oldForm);
  CHECK(!at(st, 1000 + 1625).oldForm);
  CHECK(at(st, 1000 + 1750).oldForm);
  CHECK(!at(st, 1000 + 1875).oldForm);
  for (uint32_t e = 2000; e <= 2500; e += 25) {
    CHECK(!at(st, 1000 + e).oldForm);
  }
  PpStagePose p = at(st, 1000);
  CHECK(p.anim == PP_SANIM_IDLE && p.frame == 0 && p.scene == PP_SCENE_MEADOW);
  CHECK(!ppStageMomentDone(st, 1000 + 2499));
  CHECK(ppStageMomentDone(st, 1000 + 2500));
}

static void testCancel()
{
  PpStage st;
  idleStage(st, 0);
  ppStageStartPlay(st, PP_SCENE_BEACH, 1000);
  CHECK(at(st, 1500).anim == PP_SANIM_WALK);
  ppStageCancel(st);
  PpStagePose p = {};
  CHECK(ppStagePose(st, T, 1500, p));
  // Back to the wander on the home scene: no prop, standing or walking.
  CHECK(!p.prop && p.scene == PP_SCENE_MEADOW && (p.anim == PP_SANIM_IDLE || p.anim == PP_SANIM_WALK));
  CHECK(!ppStageMomentDone(st, 9000));
  CHECK(!ppStageBusy(st, 1500));
}

static void testMissingAnimationFallsBack()
{
  PpStageTimings noHop = fixture();
  noHop.anim[PP_SANIM_HOP].frames = 0;
  PpStage st;
  idleStage(st, 0);
  ppStageReact(st, PP_REACT_HAPPY, 1000);
  PpStagePose p = {};
  ppStagePose(st, noHop, 1300, p);
  CHECK(p.anim == PP_SANIM_IDLE && p.frame == 0 && p.dy == -9);   // the code-made hop replaces the idle loop
  CHECK(p.symbol == PP_SYM_HEARTS);

  PpStageTimings none = {};
  PpStage s2;
  idleStage(s2, 0);
  ppStageReact(s2, PP_REACT_HAPPY, 1000);
  ppStagePose(s2, none, 1300, p);
  CHECK(p.anim == PP_SANIM_IDLE && p.frame == 0);
  ppStageStartPlay(s2, PP_SCENE_BEACH, 1000);
  ppStagePose(s2, none, 1300, p);
  CHECK(p.frame == 0);

  PpStageTimings nullMs = fixture();
  nullMs.anim[PP_SANIM_SLEEP].ms = nullptr;
  PpStage s3;
  ppStageInit(s3, 0);
  ppStageSetBase(s3, PP_STAGE_ASLEEP, 0);
  ppStagePose(s3, nullMs, 700, p);
  CHECK(p.anim == PP_SANIM_IDLE && p.frame == 1);

  PpStageTimings zeroTotal = fixture();
  static const uint16_t zeros[2] = {0, 0};
  zeroTotal.anim[PP_SANIM_SLEEP] = {2, zeros};
  ppStagePose(s3, zeroTotal, 700, p);
  CHECK(p.anim == PP_SANIM_IDLE);
}

static void testAcrossWrap()
{
  // The wander keeps going, in bounds, across the millis() wrap.
  PpStage st;
  idleStage(st, 0xFFFFFF00u);
  st.rng = 31337;
  bool sawWalk = false;
  for (uint32_t e = 0; e < 60000; e += 50) {
    PpStagePose p = at(st, 0xFFFFFF00u + e);
    CHECK(p.dx >= -PP_STAGE_WALK_SPAN && p.dx <= PP_STAGE_WALK_SPAN);
    if (p.anim == PP_SANIM_WALK) {
      sawWalk = true;
    }
  }
  CHECK(sawWalk);

  PpStage s2;
  idleStage(s2, 0xFFFFFD00u);
  ppStageReact(s2, PP_REACT_HAPPY, 0xFFFFFE00u);
  CHECK(ppStageBusy(s2, 0xFFFFFE00u));
  CHECK(at(s2, 0xFFFFFE00u + 10).anim == PP_SANIM_HOP);
  CHECK(ppStageBusy(s2, 0xFFFFFE00u + 1499));
  CHECK(at(s2, 0xFFFFFE00u + 1499).anim == PP_SANIM_HOP);
  CHECK(!ppStageBusy(s2, 0xFFFFFE00u + 1500));
  CHECK(at(s2, 0xFFFFFE00u + 1500).anim == PP_SANIM_IDLE);
}

static void testStaleReactionNeverShows()
{
  PpStage st;
  idleStage(st, 0);
  ppStageReact(st, PP_REACT_HAPPY, 1000);
  PpStagePose p = at(st, 61000);
  CHECK(p.anim == PP_SANIM_IDLE && p.symbol == PP_SYM_NONE);
  CHECK(!ppStageBusy(st, 61000));
}

static void testBaseFor()
{
  CHECK(ppStageBaseFor(false, false) == PP_STAGE_EMPTY);
  CHECK(ppStageBaseFor(false, true) == PP_STAGE_EMPTY);
  CHECK(ppStageBaseFor(true, false) == PP_STAGE_ASLEEP);
  CHECK(ppStageBaseFor(true, true) == PP_STAGE_IDLE);
}

static void testGoReadyFollowsReadyAndDisconnect()
{
  bool ready = false;
  // The raw connect does not wake the pet; only READY does.
  ready = ppStageGoReadyAfter(ready, PP_FEEDBACK_CONNECTED);
  CHECK(!ready);
  ready = ppStageGoReadyAfter(ready, PP_FEEDBACK_READY);
  CHECK(ready);
  ready = ppStageGoReadyAfter(ready, PP_FEEDBACK_CAUGHT);
  CHECK(ready);
  ready = ppStageGoReadyAfter(ready, PP_FEEDBACK_CONNECTED);
  CHECK(ready);
  ready = ppStageGoReadyAfter(ready, PP_FEEDBACK_DISCONNECTED);
  CHECK(!ready);
  ready = ppStageGoReadyAfter(ready, PP_FEEDBACK_POKESTOP_SPUN);
  CHECK(!ready);
  ready = ppStageGoReadyAfter(ready, PP_FEEDBACK_CONNECTED);
  CHECK(!ready);
}

static void testLoopFrame()
{
  const PpAnimTiming idle = {4, kIdleMs};   // 200, 100, 100, 100: 500 ms a loop
  CHECK(ppStageLoopFrame(idle, 0) == 0);
  CHECK(ppStageLoopFrame(idle, 199) == 0);
  CHECK(ppStageLoopFrame(idle, 200) == 1);
  CHECK(ppStageLoopFrame(idle, 299) == 1);
  CHECK(ppStageLoopFrame(idle, 300) == 2);
  CHECK(ppStageLoopFrame(idle, 499) == 3);
  CHECK(ppStageLoopFrame(idle, 500) == 0);
  CHECK(ppStageLoopFrame(idle, 700) == 1);
  CHECK(ppStageLoopFrame(idle, 0xffffffffu) == ppStageLoopFrame(idle, 0xffffffffu % 500));
  // Nothing usable: frame 0, never an index past the end.
  const PpAnimTiming none = {0, nullptr};
  CHECK(ppStageLoopFrame(none, 1234) == 0);
  const PpAnimTiming noTimes = {3, nullptr};
  CHECK(ppStageLoopFrame(noTimes, 1234) == 0);
  static const uint16_t kZero[2] = {0, 0};
  const PpAnimTiming zero = {2, kZero};
  CHECK(ppStageLoopFrame(zero, 1234) == 0);
}

static void testPlaySceneSpreads()
{
  uint32_t counts[PP_SCENE_PLAY_COUNT] = {};
  bool inRange = true;
  for (uint32_t seed = 0; seed < 10000; ++seed) {
    PpStageScene s = ppStagePlayScene(seed);
    if (s >= PP_SCENE_PLAY_COUNT) {
      inRange = false;
      continue;
    }
    ++counts[s];
  }
  CHECK(inRange);
  for (uint8_t i = 0; i < PP_SCENE_PLAY_COUNT; ++i) {
    CHECK(counts[i] > 2000 && counts[i] < 3000);
  }
  // Seeds that step like a coarse microsecond clock (about 977 us a tick) still reach all four.
  uint32_t coarse[PP_SCENE_PLAY_COUNT] = {};
  for (uint32_t tick = 0; tick < 400; ++tick) {
    PpStageScene s = ppStagePlayScene(tick * 977u);
    if (s < PP_SCENE_PLAY_COUNT) {
      ++coarse[s];
    }
  }
  for (uint8_t i = 0; i < PP_SCENE_PLAY_COUNT; ++i) {
    CHECK(coarse[i] > 50);
  }
  // The same seed gives the same scene: the pick is a pure function, not a game roll.
  CHECK(ppStagePlayScene(123456u) == ppStagePlayScene(123456u));
}

static const uint16_t kThinIdleMs[2] = {500, 500};

static PpStageTimings idleOnlyTimings()
{
  PpStageTimings t = {};
  t.anim[PP_SANIM_IDLE] = {2, kThinIdleMs};
  return t;
}

static PpStagePose atT(PpStage& st, const PpStageTimings& tm, uint32_t now)
{
  PpStagePose p = {};
  ppStagePose(st, tm, now, p);
  return p;
}

static void testCodeHopWhenThereAreNoHopFrames()
{
  const PpStageTimings tm = idleOnlyTimings();
  PpStage st;
  idleStage(st, 0);
  ppStageReact(st, PP_REACT_HAPPY, 1000);
  PpStagePose p = atT(st, tm, 1000);
  CHECK(p.anim == PP_SANIM_IDLE);
  CHECK(p.frame == 0);
  CHECK(p.dy == 0);
  CHECK(p.symbol == PP_SYM_HEARTS);
  p = atT(st, tm, 1100);
  CHECK(p.dy == -9 && p.anim == PP_SANIM_IDLE && p.frame == 0 && p.symbol == PP_SYM_HEARTS);
  p = atT(st, tm, 1200);
  CHECK(p.dy == -12 && p.symbol == PP_SYM_HEARTS);
  p = atT(st, tm, 1300);
  CHECK(p.dy == -9 && p.symbol == PP_SYM_HEARTS);
  p = atT(st, tm, 1400);
  CHECK(p.dy == 0 && p.symbol == PP_SYM_HEARTS);
  p = atT(st, tm, 1600);
  CHECK(p.dy == -12 && p.frame == 0 && p.symbol == PP_SYM_HEARTS);
}

static void testWakeBerryAndChaseAlsoHop()
{
  const PpStageTimings tm = idleOnlyTimings();
  PpStage st;
  idleStage(st, 0);
  ppStageReact(st, PP_REACT_WAKE, 1000);
  CHECK(atT(st, tm, 1200).dy == -12);

  idleStage(st, 0);
  ppStageReact(st, PP_REACT_BERRY, 1000);
  CHECK(atT(st, tm, 1500).dy == 0);
  CHECK(atT(st, tm, 1800).dy == -12);

  idleStage(st, 0);
  ppStageStartPlay(st, PP_SCENE_MEADOW, 1000);
  const PpStagePose p = atT(st, tm, 5400);
  CHECK(p.dy == -12);
  CHECK(p.anim == PP_SANIM_IDLE && p.frame == 0);
  CHECK(p.symbol == PP_SYM_HEARTS);
}

static void testPetWithHopFramesIsUnchanged()
{
  static const uint16_t kHop4[4] = {120, 120, 120, 120};
  PpStageTimings tm = idleOnlyTimings();
  tm.anim[PP_SANIM_HOP] = {4, kHop4};
  PpStage st;
  idleStage(st, 0);
  ppStageReact(st, PP_REACT_HAPPY, 1000);
  const PpStagePose p = atT(st, tm, 1200);
  CHECK(p.anim == PP_SANIM_HOP);
  CHECK(p.dy == 0);
  CHECK(p.frame == 1);
}

static void testCodeHopReportsChanges()
{
  const PpStageTimings tm = idleOnlyTimings();
  PpStage st;
  idleStage(st, 0);
  ppStageReact(st, PP_REACT_HAPPY, 1000);
  PpStagePose p = {};
  ppStagePose(st, tm, 1000, p);
  CHECK(ppStagePose(st, tm, 1100, p));
  CHECK(p.dy == -9);
  CHECK(ppStagePose(st, tm, 1200, p));
  CHECK(p.dy == -12);
}

// ---- the tall screen's places, cards and evolve

static void tallStage(PpStage& st, uint32_t t0, uint8_t location)
{
  idleStage(st, t0);
  ppStageSetHomeLocation(st, location);
}

static void testNoLocationOnTheClue()
{
  PpStage st;
  idleStage(st, 1000);
  PpStagePose p = at(st, 1000);
  CHECK(p.location == PP_STAGE_NO_LOCATION);
  CHECK(!p.night && !p.pill && !p.silhouette && p.dots == PP_STAGE_NO_DOTS);
  ppStageSetBase(st, PP_STAGE_ASLEEP, 1100);
  p = at(st, 1200);
  CHECK(!p.night);   // the CLUE's night is its scene
  ppStageShowPill(st, 1300);
  CHECK(!at(st, 1400).pill);
}

static void testLocationAndNight()
{
  PpStage st;
  tallStage(st, 1000, 4);
  PpStagePose p = at(st, 1000);
  CHECK(p.location == 4 && !p.night);
  ppStageSetBase(st, PP_STAGE_ASLEEP, 1100);
  p = at(st, 1200);
  CHECK(p.location == 4 && p.night);
  // The wake hop is by day.
  ppStageWakeBrief(st, 1300);
  CHECK(!at(st, 1400).night);
  CHECK(at(st, 1300 + ppStageReactionMs(PP_REACT_WAKE) + 10).night);
  // No pet: the meadow, never night.
  ppStageSetBase(st, PP_STAGE_EMPTY, 5000);
  p = at(st, 5000);
  CHECK(p.emptyBall && p.location == 0 && !p.night);
}

static void testPillShowsForAWhile()
{
  PpStage st;
  tallStage(st, 1000, 2);
  ppStageShowPill(st, 1000);
  CHECK(at(st, 1000).pill);
  CHECK(at(st, 1000 + PP_STAGE_PILL_MS - 1).pill);
  PpStagePose p = {};
  CHECK(ppStagePose(st, T, 1000 + PP_STAGE_PILL_MS, p));   // it going away is a change
  CHECK(!p.pill);
  // Not at night, and not while a card shows.
  ppStageSetBase(st, PP_STAGE_ASLEEP, 4000);
  ppStageShowPill(st, 4000);
  CHECK(!at(st, 4100).pill);
  ppStageSetBase(st, PP_STAGE_IDLE, 5000);
  ppStageShowPill(st, 5000);
  ppStageShowCard(st, PP_SCARD_STILL, 5000);
  CHECK(!at(st, 5100).pill);
}

static void testPlayAtLocation()
{
  PpStage st;
  tallStage(st, 1000, 0);
  ppStageSetBase(st, PP_STAGE_ASLEEP, 1000);
  ppStageStartPlayAt(st, 7, 2000);
  PpStagePose p = at(st, 2500);
  CHECK(p.location == 7 && p.prop && !p.night);
  CHECK(!ppStageMomentDone(st, 2000 + PP_STAGE_PLAY_MS - 1));
  CHECK(ppStageMomentDone(st, 2000 + PP_STAGE_PLAY_MS));
}

static void testCardPoses()
{
  PpStage st;
  tallStage(st, 1000, 3);
  ppStageShowCard(st, PP_SCARD_EAT, 2000);
  CHECK(st.moment == PP_MOMENT_CARD);
  PpStagePose p = at(st, 2150);
  CHECK(p.anim == PP_SANIM_EAT && p.symbol == PP_SYM_BERRY_HELD && p.dx == 0);
  // A card never ends by itself, and holds off reactions.
  CHECK(!ppStageMomentDone(st, 2000 + 600000));
  CHECK(ppStageBusy(st, 2000 + 600000));
  ppStageReact(st, PP_REACT_HAPPY, 2200);
  CHECK(st.reaction == PP_REACT_NONE);
  // Refuse: a wiggle, then still.
  ppStageShowCard(st, PP_SCARD_REFUSE, 3000);
  CHECK(at(st, 3000).dx == 12 && at(st, 3150).dx == -12 && at(st, 4000).dx == 0);
  // Arrive: from the left edge to the middle.
  ppStageShowCard(st, PP_SCARD_ARRIVE, 5000);
  p = at(st, 5000);
  CHECK(p.dx == -PP_STAGE_WALK_SPAN && p.anim == PP_SANIM_WALK);
  CHECK(at(st, 5000 + PP_STAGE_CARD_WALK_MS / 2).dx < 0);
  CHECK(at(st, 5000 + PP_STAGE_CARD_WALK_MS + 10).dx == 0);
  // Retire: off to the right, the pet that left drawn as the old form, with no pet now.
  ppStageSetBase(st, PP_STAGE_EMPTY, 6000);
  ppStageShowCard(st, PP_SCARD_RETIRE, 6000);
  p = at(st, 6000 + PP_STAGE_CARD_WALK_MS + 10);
  CHECK(!p.emptyBall && p.oldForm && p.dx == PP_STAGE_WALK_SPAN);
  // Evolved: sparkles. Cancel ends the card.
  ppStageSetBase(st, PP_STAGE_IDLE, 7000);
  ppStageShowCard(st, PP_SCARD_EVOLVED, 7000);
  CHECK(at(st, 7100).symbol == PP_SYM_SPARKLES);
  ppStageCancel(st);
  CHECK(st.moment == PP_MOMENT_NONE && st.card == PP_SCARD_NONE);
  // Animations off: still shown, at the card's resting spot.
  ppStageSetAnimations(st, false);
  ppStageShowCard(st, PP_SCARD_RETIRE, 8000);
  p = at(st, 8000);
  CHECK(p.dx == PP_STAGE_WALK_SPAN && p.frame == 0);
}

static void testTallEvolve()
{
  PpStage st;
  tallStage(st, 1000, 0);
  ppStageStartEvolve(st, 2000);
  CHECK(st.longEvolve);
  PpStagePose p = at(st, 2000);
  CHECK(p.dots == 0 && p.oldForm && !p.silhouette);
  CHECK(at(st, 2000 + PP_MARK_FRAME_MS * 3).dots == 3);
  // The silhouette: old first, swapping, ending on the new form.
  p = at(st, 2000 + PP_STAGE_EVOLVE_CHARGE_MS);
  CHECK(p.silhouette && p.oldForm && p.dots == PP_STAGE_NO_DOTS);
  CHECK(!at(st, 2000 + PP_STAGE_EVOLVE_CHARGE_MS + 400).oldForm);
  CHECK(at(st, 2000 + PP_STAGE_EVOLVE_CHARGE_MS + 720).oldForm);
  p = at(st, 2000 + PP_STAGE_TALL_EVOLVE_MS - 1);
  CHECK(p.silhouette && !p.oldForm);
  CHECK(!ppStageMomentDone(st, 2000 + PP_STAGE_TALL_EVOLVE_MS - 1));
  CHECK(ppStageMomentDone(st, 2000 + PP_STAGE_TALL_EVOLVE_MS));
  // The CLUE keeps its short flicker.
  PpStage clue;
  idleStage(clue, 1000);
  ppStageStartEvolve(clue, 2000);
  CHECK(!clue.longEvolve);
  CHECK(ppStageMomentDone(clue, 2000 + PP_STAGE_EVOLVE_MS));
}

static void testNextLocation()
{
  // Never the current place, every other one reachable, in range.
  for (uint8_t cur = 0; cur < 10; ++cur) {
    bool seen[10] = {};
    for (uint32_t seed = 0; seed < 2000; ++seed) {
      uint8_t n = ppStageNextLocation(cur, 10, seed);
      CHECK(n < 10);
      CHECK(n != cur);
      seen[n < 10 ? n : 0] = true;
    }
    for (uint8_t i = 0; i < 10; ++i) {
      CHECK(seen[i] == (i != cur));
    }
  }
  CHECK(ppStageNextLocation(200, 10, 12345) < 10);
  CHECK(ppStageNextLocation(0, 1, 99) == 0);
}

// ---- rich art: roles --------------------------------------------------------------------

static const uint16_t kRIdle[3] = {300, 300, 300};
static const uint16_t kRWalk[4] = {100, 100, 100, 100};
static const uint16_t kRJump[5] = {80, 80, 80, 80, 80};
static const uint16_t kRFidget[6] = {100, 100, 100, 100, 100, 100};
static const uint16_t kRHappy[4] = {150, 150, 150, 150};
static const uint16_t kRFaint[3] = {200, 200, 200};
static const uint16_t kRWait[2] = {400, 400};
static const uint16_t kRSleep[2] = {700, 700};
static const uint16_t kRAlert[2] = {200, 200};

static PpStageTimings richFixture()
{
  PpStageTimings t = fixture();
  t.role[PP_ROLE_IDLE] = {3, kRIdle};
  t.role[PP_ROLE_WALK] = {4, kRWalk};
  t.role[PP_ROLE_JUMP] = {5, kRJump};
  t.role[PP_ROLE_FIDGET] = {6, kRFidget};
  t.role[PP_ROLE_HAPPY] = {4, kRHappy};
  t.role[PP_ROLE_FAINT] = {3, kRFaint};
  t.role[PP_ROLE_WAIT] = {2, kRWait};
  t.role[PP_ROLE_SLEEP] = {2, kRSleep};
  t.role[PP_ROLE_ALERT] = {2, kRAlert};
  return t;
}

static const PpStageTimings RT = richFixture();
static const uint32_t OLD_WANDER_HASH = 3372343683u;

static PpStagePose rat(PpStage& st, uint32_t now)
{
  PpStagePose p = {};
  ppStagePose(st, RT, now, p);
  return p;
}

static void testNoRolesWithoutRichArt()
{
  // The plain fixture has no role timings: no pose ever names a role or a facing.
  PpStage st;
  idleStage(st, 1000);
  for (uint32_t t = 1000; t < 61000; t += 37) {
    PpStagePose p = at(st, t);
    CHECK(p.role == PP_ROLE_NONE);
    CHECK(p.facing == PP_FACING_FRONT);
  }
  ppStageReact(st, PP_REACT_HAPPY, 61000);
  CHECK(at(st, 61100).role == PP_ROLE_NONE);
}

static uint32_t totalOf(const PpAnimTiming& t)
{
  uint32_t sum = 0;
  for (uint8_t i = 0; i < t.frames; ++i) {
    sum += t.ms[i];
  }
  return sum;
}

// The fixture plus the streak ladder's roles.
static PpStageTimings ladderFixture()
{
  PpStageTimings t = richFixture();
  t.role[PP_ROLE_SHOWOFF] = {6, kRFidget};
  t.role[PP_ROLE_BIG] = {4, kRHappy};
  return t;
}

static const PpStageTimings LT = ladderFixture();

static PpStagePose lat(PpStage& st, uint32_t now)
{
  PpStagePose p = {};
  ppStagePose(st, LT, now, p);
  return p;
}

static void testOldWanderUnchanged()
{
  // Without rich art the idle wander is what it always was: this number was recorded
  // before the calm idle was written.
  PpStage st;
  idleStage(st, 1000);
  st.rng = 7;
  uint32_t h = 2166136261u;
  for (uint32_t t = 1000; t < 61000; t += 100) {
    PpStagePose p = at(st, t);
    for (uint32_t v : {(uint32_t)p.anim, (uint32_t)p.frame, (uint32_t)(uint16_t)p.dx, (uint32_t)p.mirror}) {
      h = (h ^ v) * 16777619u;
    }
  }
  if (h != OLD_WANDER_HASH) {
    std::printf("old wander hash is %uu\n", h);
  }
  CHECK(h == OLD_WANDER_HASH);
}

static void testCalmIdle()
{
  // With rich art the pet strolls and rests, and sometimes sits a rest out. Nothing else:
  // no looks, fidgets or hops out of nowhere.
  PpStage st;
  idleStage(st, 1000);
  st.rng = 4242;
  PpStagePose p = rat(st, 1000);
  CHECK(p.role == PP_ROLE_IDLE && p.facing == PP_FACING_FRONT && p.dx == 0);
  bool sawRole[PP_ROLE_COUNT] = {};
  bool sawIdleFrame[3] = {};
  uint8_t lastRole = PP_ROLE_NONE;
  int changes = 0;
  for (uint32_t t = 1000; t < 121000; t += 80) {
    p = rat(st, t);
    CHECK(p.role == PP_ROLE_IDLE || p.role == PP_ROLE_WALK || p.role == PP_ROLE_WAIT);
    CHECK(p.dx >= -PP_STAGE_WALK_SPAN && p.dx <= PP_STAGE_WALK_SPAN);
    if (p.role < PP_ROLE_COUNT) {
      sawRole[p.role] = true;
    }
    if (p.role == PP_ROLE_IDLE) {
      CHECK(p.facing == PP_FACING_FRONT && p.frame < 3);
      sawIdleFrame[p.frame] = true;
    } else if (p.role == PP_ROLE_WALK) {
      CHECK(p.facing == PP_FACING_RIGHT && p.frame < 4);
    }
    if (p.role != lastRole) {
      if (lastRole == PP_ROLE_WALK) {
        CHECK(p.role != PP_ROLE_WALK);
      }
      ++changes;
      lastRole = p.role;
    }
  }
  CHECK(sawRole[PP_ROLE_IDLE] && sawRole[PP_ROLE_WALK]);
  CHECK(sawIdleFrame[0] && sawIdleFrame[1] && sawIdleFrame[2]);
  CHECK(changes >= 12 && changes <= 40);       // two minutes: a change every 3 to 10 s
  // Over twenty minutes some rests are sat out.
  for (uint32_t t = 121000; t < 1321000; t += 80) {
    p = rat(st, t);
    CHECK(p.role == PP_ROLE_IDLE || p.role == PP_ROLE_WALK || p.role == PP_ROLE_WAIT);
    if (p.role == PP_ROLE_WAIT) {
      sawRole[PP_ROLE_WAIT] = true;
      CHECK(p.frame < 2);
    }
  }
  CHECK(sawRole[PP_ROLE_WAIT]);
}

static void testStanceStand()
{
  PpStage st;
  idleStage(st, 1000);
  rat(st, 1000);
  ppStageSetStance(st, PP_ROLE_IDLE, false, 2000);
  const int16_t x = rat(st, 2000).dx;
  for (uint32_t t = 2000; t < 32000; t += 80) {
    PpStagePose p = rat(st, t);
    CHECK(p.dx == x && p.role == PP_ROLE_IDLE);
  }
  // A nudge does not send a standing pet on a walk.
  ppStageNudge(st, 32000);
  CHECK(rat(st, 32200).role == PP_ROLE_IDLE && rat(st, 32200).dx == x);
  // Strolling again, it walks within a few seconds.
  ppStageSetStance(st, PP_ROLE_IDLE, true, 33000);
  bool walked = false;
  for (uint32_t t = 33000; t < 50000; t += 80) {
    walked = walked || rat(st, t).role == PP_ROLE_WALK;
  }
  CHECK(walked);
}

static void testStanceRole()
{
  // A stance can be another role: asleep on the spot, by day, with no Zzz.
  PpStage st;
  idleStage(st, 1000);
  ppStageSetStance(st, PP_ROLE_SLEEP, false, 1000);
  bool sawFrame[2] = {};
  for (uint32_t t = 1000; t < 21000; t += 80) {
    PpStagePose p = rat(st, t);
    CHECK(p.role == PP_ROLE_SLEEP && !p.night && p.symbol == PP_SYM_NONE && p.dx == 0);
    CHECK(p.frame < 2);
    sawFrame[p.frame] = true;
  }
  CHECK(sawFrame[0] && sawFrame[1]);
  // A stance role the pet lacks: it stands in the plain way.
  ppStageSetStance(st, PP_ROLE_EAT, false, 21000);
  CHECK(rat(st, 21500).role == PP_ROLE_IDLE);
  // The same stance again restarts nothing.
  ppStageSetStance(st, PP_ROLE_SLEEP, false, 22000);
  PpStagePose a = rat(st, 22500);
  ppStageSetStance(st, PP_ROLE_SLEEP, false, 22500);
  PpStagePose b = rat(st, 22500);
  CHECK(a.frame == b.frame && a.role == b.role);
}

static void testPlayRole()
{
  PpStage st;
  idleStage(st, 1000);
  rat(st, 1000);
  const uint32_t jump = totalOf(RT.role[PP_ROLE_JUMP]);
  CHECK(!ppStageBusy(st, 5000));
  ppStagePlayRole(st, PP_ROLE_JUMP, 2, 5000);
  CHECK(ppStageBusy(st, 5000));
  const int16_t x = rat(st, 5000).dx;
  uint8_t lastFrame = 0;
  int wraps = 0;
  for (uint32_t t = 5000; t < 5000 + 2 * jump; t += 10) {
    PpStagePose p = rat(st, t);
    CHECK(p.role == PP_ROLE_JUMP && p.dx == x && p.symbol == PP_SYM_NONE);
    CHECK(p.frame < 5);
    if (p.frame < lastFrame) {
      ++wraps;
    }
    lastFrame = p.frame;
  }
  CHECK(wraps == 1 && lastFrame == 4);          // twice through, in order
  PpStagePose after = rat(st, 5000 + 2 * jump + 50);
  CHECK(after.role == PP_ROLE_IDLE && after.dx == x);
  CHECK(!ppStageBusy(st, 5000 + 2 * jump + 50));
  // times 0 plays once.
  ppStagePlayRole(st, PP_ROLE_JUMP, 0, 20000);
  rat(st, 20000);       // it starts at the first pose after the call
  CHECK(rat(st, 20000 + jump - 10).role == PP_ROLE_JUMP);
  CHECK(rat(st, 20000 + jump + 10).role != PP_ROLE_JUMP);
  // A role the pet has no animation for is dropped at once.
  ppStagePlayRole(st, PP_ROLE_EAT, 1, 30000);
  CHECK(rat(st, 30000).role != PP_ROLE_EAT);
  CHECK(!ppStageBusy(st, 30010));
}

static void testPlayRoleQueue()
{
  // One waits behind the one playing; only the newest waiting one is kept.
  PpStage st;
  idleStage(st, 1000);
  lat(st, 1000);
  const uint32_t jump = totalOf(LT.role[PP_ROLE_JUMP]);
  const uint32_t big = totalOf(LT.role[PP_ROLE_BIG]);
  ppStagePlayRole(st, PP_ROLE_JUMP, 2, 5000);
  lat(st, 5000);
  ppStagePlayRole(st, PP_ROLE_SHOWOFF, 1, 5100);
  ppStagePlayRole(st, PP_ROLE_BIG, 1, 5200);
  bool sawShowoff = false;
  bool sawBig = false;
  uint32_t bigFrom = 0;
  for (uint32_t t = 5000; t < 5000 + 2 * jump + big + 2000; t += 10) {
    PpStagePose p = lat(st, t);
    sawShowoff = sawShowoff || p.role == PP_ROLE_SHOWOFF;
    if (p.role == PP_ROLE_BIG && !sawBig) {
      sawBig = true;
      bigFrom = t;
    }
    if (t < 5000 + 2 * jump) {
      CHECK(p.role == PP_ROLE_JUMP);
    }
  }
  CHECK(!sawShowoff && sawBig);
  CHECK(bigFrom >= 5000 + 2 * jump && bigFrom <= 5000 + 2 * jump + 20);
  CHECK(!ppStageBusy(st, 5000 + 2 * jump + big + 2000));
}

static void testPlayRoleIgnored()
{
  PpStage asleep;
  ppStageInit(asleep, 0);
  ppStageSetBase(asleep, PP_STAGE_ASLEEP, 0);
  ppStagePlayRole(asleep, PP_ROLE_JUMP, 1, 100);
  CHECK(rat(asleep, 150).role == PP_ROLE_SLEEP && !ppStageBusy(asleep, 150));
  PpStage still;
  idleStage(still, 0);
  ppStageSetAnimations(still, false);
  ppStagePlayRole(still, PP_ROLE_JUMP, 1, 100);
  CHECK(rat(still, 150).role != PP_ROLE_JUMP && !ppStageBusy(still, 150));
  // A base change and a cancel drop a played role and a waiting one.
  PpStage st;
  idleStage(st, 0);
  ppStagePlayRole(st, PP_ROLE_JUMP, 2, 100);
  ppStagePlayRole(st, PP_ROLE_HAPPY, 1, 110);
  ppStageCancel(st);
  CHECK(!ppStageBusy(st, 120) && rat(st, 150).role != PP_ROLE_JUMP);
  ppStagePlayRole(st, PP_ROLE_JUMP, 2, 200);
  ppStageSetBase(st, PP_STAGE_ASLEEP, 210);
  CHECK(!ppStageBusy(st, 220));
  // Dropping the play alone (another pet's art came in) leaves a reaction be.
  PpStage dp;
  idleStage(dp, 0);
  ppStagePlayRole(dp, PP_ROLE_JUMP, 2, 100);
  ppStagePlayRole(dp, PP_ROLE_HAPPY, 1, 110);
  ppStageDropPlay(dp);
  CHECK(!ppStageBusy(dp, 120) && rat(dp, 150).role != PP_ROLE_JUMP && rat(dp, 2000).role != PP_ROLE_HAPPY);
  ppStageReact(dp, PP_REACT_BUBBLE, 3000);
  ppStageDropPlay(dp);
  CHECK(ppStageBusy(dp, 3100) && dp.reaction == PP_REACT_BUBBLE);
  // A reaction takes over from a played role.
  PpStage r;
  idleStage(r, 0);
  ppStagePlayRole(r, PP_ROLE_JUMP, 2, 100);
  rat(r, 100);
  ppStageReact(r, PP_REACT_HAPPY, 200);
  CHECK(rat(r, 300).role == PP_ROLE_HAPPY);
}

static void testRichReactions()
{
  PpStage st;
  idleStage(st, 1000);
  rat(st, 1000);
  // HAPPY: the role's animation once (600 ms), then standing, with the hearts all the way.
  ppStageReact(st, PP_REACT_HAPPY, 2000);
  PpStagePose p = rat(st, 2000);
  CHECK(p.role == PP_ROLE_HAPPY && p.frame == 0 && p.symbol == PP_SYM_HEARTS);
  p = rat(st, 2460);
  CHECK(p.role == PP_ROLE_HAPPY && p.frame == 3);
  p = rat(st, 2700);
  CHECK(p.role == PP_ROLE_IDLE && p.symbol == PP_SYM_HEARTS);
  CHECK(p.dy == 0);

  // A lost match: the faint, held on its last frame, not tipped over.
  idleStage(st, 10000);
  ppStageReact(st, PP_REACT_FLOP, 11000);
  p = rat(st, 11100);
  CHECK(p.role == PP_ROLE_FAINT && p.frame == 0 && !p.tipped && p.dy == 0);
  p = rat(st, 11000 + ppStageReactionMs(PP_REACT_FLOP) - 50);
  CHECK(p.role == PP_ROLE_FAINT && p.frame == 2 && !p.tipped);
  CHECK(p.symbol == PP_SYM_STARS);

  // The "!" bubble: the alert animation, no code-made rise.
  idleStage(st, 20000);
  ppStageReact(st, PP_REACT_BUBBLE, 21000);
  p = rat(st, 21050);
  CHECK(p.role == PP_ROLE_ALERT && p.dy == 0 && p.symbol == PP_SYM_BUBBLE);
  p = rat(st, 21500);
  CHECK(p.role == PP_ROLE_IDLE && p.symbol == PP_SYM_BUBBLE);

  // No WAKE animation in this art: the wake falls back to the hop, which is the JUMP role.
  ppStageInit(st, 30000);
  ppStageSetBase(st, PP_STAGE_ASLEEP, 30000);
  p = rat(st, 30100);
  CHECK(p.role == PP_ROLE_SLEEP && p.symbol == PP_SYM_ZZZ);
  ppStageWakeBrief(st, 31000);
  p = rat(st, 31100);
  CHECK(p.role == PP_ROLE_JUMP);
}

static void testRichWaitBySign()
{
  PpStage st;
  ppStageInit(st, 1000);
  ppStageSetSign(st, PP_SIGN_BOX_FULL);
  ppStageSetBase(st, PP_STAGE_SIGN, 1000);
  PpStagePose p = rat(st, 1100);
  CHECK(p.role == PP_ROLE_WAIT && p.frame == 0 && p.sign == PP_SIGN_BOX_FULL);
  // It settles and stays on the last frame for as long as the sign is up.
  for (uint32_t t = 2000; t < 60000; t += 500) {
    p = rat(st, t);
    CHECK(p.role == PP_ROLE_WAIT && p.frame == 1 && p.dx == 0);
  }
}

static void testRichStillWhenAnimationsOff()
{
  PpStage st;
  idleStage(st, 1000);
  ppStageSetAnimations(st, false);
  for (uint32_t t = 1000; t < 20000; t += 100) {
    PpStagePose p = rat(st, t);
    CHECK(p.role == PP_ROLE_IDLE && p.frame == 0 && p.facing == PP_FACING_FRONT && p.dx == 0);
  }
}

int main()
{
  testNoLocationOnTheClue();
  testLocationAndNight();
  testPillShowsForAWhile();
  testPlayAtLocation();
  testCardPoses();
  testTallEvolve();
  testNextLocation();
  testBaseFor();
  testGoReadyFollowsReadyAndDisconnect();
  testInitIsEmpty();
  testIdleLoops();
  testChangedOnlyOnChange();
  testAsleepPose();
  testAnimationsOffIsStill();
  testReactionLengths();
  testHappyThenBackToIdle();
  testReactionReplaces();
  testFlopTips();
  testBerryHopsAfterDrop();
  testBerryFull();
  testAlert();
  testWakeSetsIdle();
  testWakeBriefDozesOff();
  testSignBase();
  testMarksOnThePose();
  testMarkWithAGivenCount();
  testBubbleReaction();
  testNoReactionWhenEmpty();
  testBaseChangeDropsReaction();
  testPlayWalk();
  testChaseProps();
  testHomeScene();
  testWanderStaysOnStage();
  testWanderDeterministic();
  testNudgeStartsWalking();
  testReactionKeepsSpot();
  testPlayIgnoresReactions();
  testEvolveFlicker();
  testCancel();
  testMissingAnimationFallsBack();
  testAcrossWrap();
  testStaleReactionNeverShows();
  testLoopFrame();
  testPlaySceneSpreads();
  testCodeHopWhenThereAreNoHopFrames();
  testWakeBerryAndChaseAlsoHop();
  testPetWithHopFramesIsUnchanged();
  testCodeHopReportsChanges();
  testNoRolesWithoutRichArt();
  testOldWanderUnchanged();
  testCalmIdle();
  testStanceStand();
  testStanceRole();
  testPlayRole();
  testPlayRoleQueue();
  testPlayRoleIgnored();
  testRichReactions();
  testRichWaitBySign();
  testRichStillWhenAnimationsOff();
  if (failures == 0) {
    std::printf("gachi_stage: all passed\n");
    return 0;
  }
  std::printf("gachi_stage: %d failure(s)\n", failures);
  return 1;
}
