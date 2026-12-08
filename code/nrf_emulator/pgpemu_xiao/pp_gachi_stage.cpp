#include "pp_gachi_stage.h"

namespace {

constexpr uint32_t kFlopTipStart = 300;
constexpr uint32_t kFlopTipEnd = 1700;
constexpr uint32_t kFlopHopEnd = 500;
constexpr uint32_t kFlopStarsStart = 400;
constexpr uint32_t kBerryHopStart = 600;
constexpr uint32_t kAlertRiseMs = 250;
constexpr int16_t kFlopDy = -6;
constexpr int16_t kAlertDy = -8;
constexpr uint32_t kZzzPeriodMs = 3000;

// The code-made hop, for a pet whose art has no Hop frames: Idle frame 0 lifted along an arc.
constexpr int32_t kCodeHopMs = 400;
constexpr int32_t kCodeHopDy = -12;

// Idle wander.
// Look, Fidget and Hop are beats of a pet with rich art only.
enum : uint8_t { kWanderStand, kWanderBob, kWanderWalk, kWanderLook, kWanderFidget, kWanderHop, kWanderSit };
constexpr uint32_t kWanderFirstStandMs = 600;
constexpr uint32_t kWanderStandMinMs = 800;
constexpr uint32_t kWanderStandSpreadMs = 1700;
constexpr int32_t kWanderSpeed = 30;        // 240-wide units per second
constexpr int16_t kWanderMinStep = 20;
// Rich art is calm: a stroll, then a rest, and now and then the rest is sat out.
// Starting values, to tune on the device.
constexpr uint32_t kRichRestMinMs = 4000;
constexpr uint32_t kRichRestSpreadMs = 6001;
constexpr uint32_t kRichSitOneIn = 4;
constexpr uint32_t kStanceSettleMs = 1500;  // stands this long after a change of stance
constexpr uint32_t kReactionSettleMs = 400; // stands a moment after a reaction before wandering on
constexpr uint32_t kSignLookPeriodMs = 6000;   // by a sign: one look every this long
constexpr uint32_t kSignLookMs = 1500;         // how long the look lasts

// Play chase.
constexpr uint32_t kChaseHopAt = 4200;      // the pet jumps for the prop from here to the end
constexpr uint32_t kChaseHeartsMs = 800;
constexpr uint32_t kChaseStepMs = 50;
constexpr int32_t kChaseSpeedQ = 10;        // quarter units per step: 50 units per second
constexpr int32_t kChaseReachQ = 12 * 4;    // stops this close to the prop
constexpr int16_t kChaseStartX = -40;
constexpr int16_t kPropHeight = -34;

uint32_t elapsedSince(uint32_t now, uint32_t start)
{
  return (uint32_t)(now - start);
}

uint32_t momentLength(PpStageMoment m)
{
  if (m == PP_MOMENT_PLAY) {
    return PP_STAGE_PLAY_MS;
  }
  if (m == PP_MOMENT_EVOLVE) {
    return PP_STAGE_EVOLVE_MS;
  }
  if (m == PP_MOMENT_CARD) {
    return 0xFFFFFFFFu;   // until the card closes
  }
  return 0;
}

uint32_t momentLengthOf(const PpStage& st)
{
  if (st.moment == PP_MOMENT_EVOLVE && st.longEvolve) {
    return PP_STAGE_TALL_EVOLVE_MS;
  }
  return momentLength(st.moment);
}

// A 32-bit finalising mix, so low-bit patterns in a seed do not pick the result.
uint32_t mixSeed(uint32_t x)
{
  x ^= x >> 16;
  x *= 0x85ebca6bu;
  x ^= x >> 13;
  x *= 0xc2b2ae35u;
  x ^= x >> 16;
  return x;
}

// The silhouette's swaps after the charge: each segment shows one form, old first,
// each shorter than the one before, ending on the new form.
constexpr uint16_t kSwapMs[6] = {400, 320, 250, 190, 140, 100};

// Total loop length of an animation, or 0 when it cannot be used.
uint32_t loopTotal(const PpAnimTiming& t)
{
  if (t.frames == 0 || t.ms == nullptr) {
    return 0;
  }
  uint32_t total = 0;
  for (uint8_t i = 0; i < t.frames; ++i) {
    total += t.ms[i];
  }
  return total;
}

bool hasRole(const PpStageTimings& timings, PpAnimRole role)
{
  return loopTotal(timings.role[role]) > 0;
}

// The frame of an animation played once, `elapsed` ms in: its last frame from the end on.
uint8_t onceFrame(const PpAnimTiming& t, uint32_t elapsed)
{
  uint32_t acc = 0;
  for (uint8_t i = 0; i < t.frames; ++i) {
    acc += t.ms[i];
    if (elapsed < acc) {
      return i;
    }
  }
  return t.frames > 0 ? static_cast<uint8_t>(t.frames - 1) : 0;
}

// The role a slot stands for when the pet has rich art.
PpAnimRole roleOfSlot(PpStageAnim slot)
{
  switch (slot) {
    case PP_SANIM_HOP: {
      return PP_ROLE_JUMP;
    }
    case PP_SANIM_SLEEP: {
      return PP_ROLE_SLEEP;
    }
    case PP_SANIM_EAT: {
      return PP_ROLE_EAT;
    }
    case PP_SANIM_WALK: {
      return PP_ROLE_WALK;
    }
    case PP_SANIM_IDLE:
    default: {
      return PP_ROLE_IDLE;
    }
  }
}

// A role's animation looping at `elapsed`. The caller has checked hasRole.
void roleLoop(const PpStageTimings& timings, PpAnimRole role, uint32_t elapsed, PpStagePose& pose)
{
  pose.role = role;
  pose.frame = ppStageLoopFrame(timings.role[role], elapsed);
  if (role == PP_ROLE_WALK) {
    pose.facing = PP_FACING_RIGHT;   // mirror turns it left
  }
}

// Resolves `want` looping at `elapsed` into an animation that can be drawn.
void resolveLoop(const PpStageTimings& timings, PpStageAnim want, uint32_t elapsed, PpStagePose& pose)
{
  PpStageAnim use = want;
  if (loopTotal(timings.anim[use]) == 0) {
    use = PP_SANIM_IDLE;
  }
  pose.anim = use;
  pose.frame = ppStageLoopFrame(timings.anim[use], elapsed);
  const PpAnimRole role = roleOfSlot(want);
  if (hasRole(timings, role)) {
    roleLoop(timings, role, elapsed, pose);
  }
}

// A role's animation played once from `elapsed` 0. After its end the pet stands (the idle
// loop), or with holdLast stays on the last frame. False, with the pose untouched, when
// the pet has no animation for the role.
bool roleOnce(const PpStageTimings& timings, PpAnimRole role, uint32_t elapsed, bool holdLast, PpStagePose& pose)
{
  if (!hasRole(timings, role)) {
    return false;
  }
  const uint32_t total = loopTotal(timings.role[role]);
  if (elapsed < total || holdLast) {
    pose.role = role;
    pose.frame = onceFrame(timings.role[role], elapsed);
  } else {
    resolveLoop(timings, PP_SANIM_IDLE, elapsed - total, pose);
  }
  return true;
}

// Where the hop animation is wanted, `elapsed` ms after the hop began. A pet with Hop
// frames plays them as before. One without shows Idle frame 0 lifted along an arc.
void resolveHop(const PpStageTimings& timings, uint32_t elapsed, PpStagePose& pose)
{
  if (loopTotal(timings.anim[PP_SANIM_HOP]) > 0) {
    resolveLoop(timings, PP_SANIM_HOP, elapsed, pose);
    return;
  }
  const int32_t t = (int32_t)(elapsed % (uint32_t)kCodeHopMs);
  pose.anim = PP_SANIM_IDLE;
  pose.frame = 0;
  pose.dy = (int16_t)((kCodeHopDy * 4 * t * (kCodeHopMs - t)) / (kCodeHopMs * kCodeHopMs));
}

bool reactionActive(const PpStage& st, uint32_t now)
{
  if (st.reaction == PP_REACT_NONE) {
    return false;
  }
  return elapsedSince(now, st.reactionAt) < ppStageReactionMs(st.reaction);
}

bool marksEqual(const PpStagePose& a, const PpStagePose& b)
{
  for (uint8_t i = 0; i < PP_MARK_KINDS; ++i) {
    const PpMarkView& x = a.marks[i];
    const PpMarkView& y = b.marks[i];
    if (x.frame != y.frame || x.count != y.count || x.dx != y.dx) {
      return false;
    }
  }
  return true;
}

bool poseEqual(const PpStagePose& a, const PpStagePose& b)
{
  return a.scene == b.scene && a.emptyBall == b.emptyBall && a.oldForm == b.oldForm && a.anim == b.anim &&
         a.location == b.location && a.night == b.night && a.pill == b.pill && a.silhouette == b.silhouette &&
         a.dots == b.dots && a.role == b.role && a.facing == b.facing &&
         a.frame == b.frame && a.dx == b.dx && a.dy == b.dy && a.mirror == b.mirror && a.tipped == b.tipped &&
         a.symbol == b.symbol && a.symbolProgress == b.symbolProgress && a.prop == b.prop &&
         a.propKind == b.propKind && a.propX == b.propX && a.propY == b.propY && a.sign == b.sign &&
         marksEqual(a, b);
}

uint32_t nextRandom(PpStage& st)
{
  uint32_t x = st.rng;
  if (x == 0) {
    x = 0x9E3779B9u;
  }
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  st.rng = x;
  return x;
}

void startStand(PpStage& st, int16_t x, uint32_t at, uint32_t dur)
{
  st.wanderKind = kWanderStand;
  st.wanderAt = at;
  st.wanderDur = dur;
  st.wanderFromX = x;
  st.wanderToX = x;
}

void startWalk(PpStage& st, int16_t x, uint32_t at)
{
  const int32_t span = PP_STAGE_WALK_SPAN;
  int32_t target = (int32_t)(nextRandom(st) % (uint32_t)(2 * span + 1)) - span;
  int32_t dist = target - x;
  if (dist < kWanderMinStep && dist > -kWanderMinStep) {
    target = (x > 0) ? x - 2 * kWanderMinStep : x + 2 * kWanderMinStep;
  }
  if (target > span) {
    target = span;
  }
  if (target < -span) {
    target = -span;
  }
  dist = target - x;
  if (dist < 0) {
    dist = -dist;
  }
  st.wanderKind = kWanderWalk;
  st.wanderAt = at;
  st.wanderDur = (uint32_t)(dist * 1000 / kWanderSpeed);
  if (st.wanderDur == 0) {
    st.wanderDur = 1;
  }
  st.wanderFromX = x;
  st.wanderToX = (int16_t)target;
}

// The next beat of a pet with rich art, after the beat that ended at `at`: a stroll, then
// a rest. A stance that stays put only rests.
void nextRichBeat(PpStage& st, const PpStageTimings& timings, int16_t x, uint32_t at)
{
  const uint8_t last = st.wanderKind;
  st.wanderLast = last;
  if (!st.stanceStroll) {
    startStand(st, x, at, kRichRestMinMs);
    return;
  }
  if (last != kWanderWalk) {
    startWalk(st, x, at);
    return;
  }
  startStand(st, x, at, kRichRestMinMs + nextRandom(st) % kRichRestSpreadMs);
  if (st.stanceRole == PP_ROLE_IDLE && hasRole(timings, PP_ROLE_WAIT) && nextRandom(st) % kRichSitOneIn == 0) {
    st.wanderKind = kWanderSit;
  }
}

int16_t wanderX(const PpStage& st, uint32_t now);

void dropPlay(PpStage& st)
{
  st.playRole = PP_ROLE_NONE;
  st.pendRole = PP_ROLE_NONE;
  st.playStarted = false;
}

bool canPlayRole(const PpStage& st)
{
  return st.base == PP_STAGE_IDLE && st.animationsOn && st.moment == PP_MOMENT_NONE;
}

bool reactionActive(const PpStage& st, uint32_t now);

// A role played once: starts it (the timings are known only here), ends it, and brings on
// the one that waited. A reaction that starts meanwhile takes over.
void updatePlay(PpStage& st, const PpStageTimings& timings, uint32_t now)
{
  for (uint8_t guard = 0; guard < 3; ++guard) {
    if (st.playRole == PP_ROLE_NONE) {
      if (st.pendRole == PP_ROLE_NONE) {
        return;
      }
      st.playRole = st.pendRole;
      st.playTimes = st.pendTimes;
      st.pendRole = PP_ROLE_NONE;
      st.playStarted = false;
    }
    if (!canPlayRole(st)) {
      dropPlay(st);
      return;
    }
    if (reactionActive(st, now)) {
      if (st.playStarted) {
        dropPlay(st);
      }
      return;       // not started: it waits for the reaction
    }
    if (!st.playStarted) {
      const uint32_t one = st.playRole < PP_ROLE_COUNT ? loopTotal(timings.role[st.playRole]) : 0;
      if (one == 0) {
        st.playRole = PP_ROLE_NONE;
        continue;
      }
      st.playAt = now;
      st.playDur = one * (st.playTimes == 0 ? 1u : st.playTimes);
      st.playStarted = true;
      // Where it stands, and it stays there a moment afterwards.
      startStand(st, wanderX(st, now), now, st.playDur + kReactionSettleMs);
      st.hasLast = false;
      return;
    }
    if (elapsedSince(now, st.playAt) < st.playDur) {
      return;
    }
    st.playRole = PP_ROLE_NONE;
    st.playStarted = false;
  }
}

// Moves on to later segments until the current one contains `now`.
void advanceWander(PpStage& st, const PpStageTimings& timings, uint32_t now)
{
  for (uint8_t guard = 0; guard < 32; ++guard) {
    if (elapsedSince(now, st.wanderAt) < st.wanderDur) {
      return;
    }
    const uint32_t at = st.wanderAt + st.wanderDur;
    const int16_t x = st.wanderToX;
    if (hasRole(timings, PP_ROLE_IDLE)) {
      nextRichBeat(st, timings, x, at);
      continue;
    }
    if (st.wanderKind == kWanderWalk) {
      startStand(st, x, at, kWanderStandMinMs + nextRandom(st) % kWanderStandSpreadMs);
      continue;
    }
    const uint32_t roll = nextRandom(st) % 10;
    if (roll < 5) {
      startWalk(st, x, at);
    } else if (roll < 8 && loopTotal(timings.anim[PP_SANIM_IDLE]) > 0) {
      startStand(st, x, at, loopTotal(timings.anim[PP_SANIM_IDLE]));
      st.wanderKind = kWanderBob;
    } else {
      startStand(st, x, at, kWanderStandMinMs + nextRandom(st) % kWanderStandSpreadMs);
    }
  }
  // A long gap (the screen was dark): do not replay it, just stand here from now.
  startStand(st, st.wanderToX, now, kWanderStandMinMs);
}

int16_t wanderX(const PpStage& st, uint32_t now)
{
  if (st.wanderKind != kWanderWalk || st.wanderDur == 0) {
    return st.wanderToX;
  }
  uint32_t e = elapsedSince(now, st.wanderAt);
  if (e >= st.wanderDur) {
    return st.wanderToX;
  }
  const int32_t from = st.wanderFromX;
  const int32_t to = st.wanderToX;
  return (int16_t)(from + (to - from) * (int32_t)e / (int32_t)st.wanderDur);
}

bool wandering(const PpStage& st)
{
  return st.base == PP_STAGE_IDLE && st.animationsOn && st.moment == PP_MOMENT_NONE;
}

int16_t chasePropX(uint32_t e)
{
  if (e < 1200) {
    return 55;
  }
  if (e < 2000) {
    return (int16_t)(55 - (int32_t)(110 * (e - 1200)) / 800);
  }
  if (e < 3000) {
    return -55;
  }
  if (e < 3600) {
    return (int16_t)(-55 + (int32_t)(70 * (e - 3000)) / 600);
  }
  return 15;
}

int16_t chasePropY(uint32_t e)
{
  const uint32_t ph = e % 600;
  const int32_t tri = (ph < 300) ? (int32_t)ph : (int32_t)(600 - ph);   // 0..300
  return (int16_t)(kPropHeight + tri * 10 / 300 - 5);
}

// The pet runs after the prop. Worked out by stepping from the start, so any
// moment of a chase always looks the same.
void chasePose(const PpStageTimings& timings, uint32_t e, PpStagePose& p)
{
  const uint32_t run = (e < kChaseHopAt) ? e : kChaseHopAt;
  int32_t xq = kChaseStartX * 4;
  int8_t dir = 1;
  bool moving = false;
  for (uint32_t t = 0; t < run; t += kChaseStepMs) {
    const int32_t diff = chasePropX(t) * 4 - xq;
    if (diff > kChaseReachQ) {
      xq += kChaseSpeedQ;
      dir = 1;
      moving = true;
    } else if (diff < -kChaseReachQ) {
      xq -= kChaseSpeedQ;
      dir = -1;
      moving = true;
    } else {
      moving = false;
    }
  }
  p.dx = (int16_t)(xq / 4);
  p.prop = true;
  p.propX = chasePropX(e);
  p.propY = chasePropY(e);
  if (e >= kChaseHopAt) {
    if (hasRole(timings, PP_ROLE_PLAY)) {
      roleLoop(timings, PP_ROLE_PLAY, e - kChaseHopAt, p);
    } else {
      resolveHop(timings, e - kChaseHopAt, p);
    }
    p.mirror = p.propX < p.dx;
    const uint32_t h = e - kChaseHopAt;
    p.symbol = PP_SYM_HEARTS;
    p.symbolProgress = (uint16_t)(h >= kChaseHeartsMs ? 1000 : (h * 1000u) / kChaseHeartsMs);
  } else if (moving) {
    resolveLoop(timings, PP_SANIM_WALK, e, p);
    p.mirror = dir < 0;
  } else {
    p.mirror = p.propX < p.dx;
  }
}

PpStagePose blankPose(PpStageScene scene)
{
  PpStagePose p = {};
  p.scene = scene;
  p.anim = PP_SANIM_IDLE;
  p.symbol = PP_SYM_NONE;
  for (uint8_t i = 0; i < PP_MARK_KINDS; ++i) {
    p.marks[i] = {PP_MARK_GONE, 0, 0};
  }
  p.location = PP_STAGE_NO_LOCATION;
  p.dots = PP_STAGE_NO_DOTS;
  p.role = PP_ROLE_NONE;
  p.facing = PP_FACING_FRONT;
  return p;
}

}  // namespace

void ppStageInit(PpStage& st, uint32_t now)
{
  st = PpStage();
  st.base = PP_STAGE_EMPTY;
  st.baseAt = now;
  st.animationsOn = true;
  st.reaction = PP_REACT_NONE;
  st.moment = PP_MOMENT_NONE;
  st.momentScene = PP_SCENE_MEADOW;
  st.homeScene = PP_SCENE_MEADOW;
  st.homeLocation = PP_STAGE_NO_LOCATION;
  st.momentLocation = PP_STAGE_NO_LOCATION;
  st.card = PP_SCARD_NONE;
  st.hasLast = false;
  ppMarksInit(st.marks);
  st.rng = (now * 2654435761u) ^ 0x9E3779B9u;
  if (st.rng == 0) {
    st.rng = 0x9E3779B9u;
  }
  st.wanderFacing = PP_FACING_FRONT;
  st.wanderLast = kWanderStand;
  st.stanceRole = PP_ROLE_IDLE;
  st.stanceStroll = true;
  dropPlay(st);
  startStand(st, 0, now, kWanderFirstStandMs);
}

void ppStageSetBase(PpStage& st, PpStageBase base, uint32_t now)
{
  if (st.base == base) {
    return;
  }
  st.base = base;
  st.baseAt = now;
  st.reaction = PP_REACT_NONE;
  st.hasLast = false;
  dropPlay(st);
  startStand(st, 0, now, kWanderFirstStandMs);
}

void ppStageSetAnimations(PpStage& st, bool on)
{
  st.animationsOn = on;
  if (!on) {
    st.reaction = PP_REACT_NONE;
    st.moment = PP_MOMENT_NONE;
    dropPlay(st);
  }
  st.hasLast = false;
}

namespace {

void startReaction(PpStage& st, PpPetReaction reaction, uint32_t now)
{
  // The pet reacts where it stands, and stays there a moment afterwards.
  startStand(st, wanderX(st, now), now, ppStageReactionMs(reaction) + kReactionSettleMs);
  st.reaction = reaction;
  st.reactionAt = now;
  st.hasLast = false;
}

}  // namespace

void ppStageReact(PpStage& st, PpPetReaction reaction, uint32_t now)
{
  if (reaction == PP_REACT_NONE || st.base == PP_STAGE_EMPTY || !st.animationsOn || st.moment != PP_MOMENT_NONE) {
    return;
  }
  if (reaction == PP_REACT_WAKE) {
    ppStageSetBase(st, PP_STAGE_IDLE, now);
  }
  startReaction(st, reaction, now);
}

void ppStageWakeBrief(PpStage& st, uint32_t now)
{
  if (st.base != PP_STAGE_ASLEEP || !st.animationsOn || st.moment != PP_MOMENT_NONE) {
    return;
  }
  startReaction(st, PP_REACT_WAKE, now);
}

void ppStageMark(PpStage& st, PpMarkKind kind, uint32_t now)
{
  if (st.base == PP_STAGE_EMPTY) {
    return;
  }
  int16_t dx = (st.base == PP_STAGE_IDLE) ? wanderX(st, now) : 0;
  ppMarksAdd(st.marks, kind, dx, st.animationsOn, now);
}

void ppStageMarkCount(PpStage& st, PpMarkKind kind, uint8_t count, uint32_t now)
{
  if (st.base == PP_STAGE_EMPTY) {
    return;
  }
  int16_t dx = (st.base == PP_STAGE_IDLE) ? wanderX(st, now) : 0;
  ppMarksAddCount(st.marks, kind, dx, count, st.animationsOn, now);
}

void ppStageSetSign(PpStage& st, PpStageSign sign)
{
  if (st.sign == sign) {
    return;
  }
  st.sign = sign;
  st.hasLast = false;
}

void ppStageSetStance(PpStage& st, PpAnimRole role, bool stroll, uint32_t now)
{
  if (st.stanceRole == role && st.stanceStroll == stroll) {
    return;
  }
  st.stanceRole = role;
  st.stanceStroll = stroll;
  st.hasLast = false;
  if (wandering(st) && !reactionActive(st, now) && !(st.playRole != PP_ROLE_NONE && st.playStarted)) {
    startStand(st, wanderX(st, now), now, kStanceSettleMs);
  }
}

void ppStagePlayRole(PpStage& st, PpAnimRole role, uint8_t times, uint32_t now)
{
  (void)now;
  if (role >= PP_ROLE_COUNT || !canPlayRole(st)) {
    return;
  }
  if (st.playRole == PP_ROLE_NONE) {
    st.playRole = role;
    st.playTimes = times;
    st.playStarted = false;
  } else {
    st.pendRole = role;
    st.pendTimes = times;
  }
}

void ppStageNudge(PpStage& st, uint32_t now)
{
  if (!wandering(st) || reactionActive(st, now) || !st.stanceStroll || st.playRole != PP_ROLE_NONE) {
    return;
  }
  startWalk(st, wanderX(st, now), now);
  st.hasLast = false;
}

void ppStageSetHomeScene(PpStage& st, PpStageScene scene)
{
  if (scene >= PP_SCENE_PLAY_COUNT || scene == st.homeScene) {
    return;
  }
  st.homeScene = scene;
  st.hasLast = false;
}

void ppStageSetHomeLocation(PpStage& st, uint8_t location)
{
  if (location == st.homeLocation) {
    return;
  }
  st.homeLocation = location;
  st.hasLast = false;
}

void ppStageStartPlayAt(PpStage& st, uint8_t location, uint32_t now)
{
  ppStageStartPlay(st, PP_SCENE_MEADOW, now);
  st.momentLocation = location;
}

void ppStageShowCard(PpStage& st, PpStageCard card, uint32_t now)
{
  if (card == PP_SCARD_NONE) {
    ppStageCancel(st);
    return;
  }
  st.reaction = PP_REACT_NONE;
  st.moment = PP_MOMENT_CARD;
  st.momentAt = now;
  st.card = card;
  st.pillOn = false;
  st.hasLast = false;
}

void ppStageShowPill(PpStage& st, uint32_t now)
{
  st.pillOn = true;
  st.pillAt = now;
  st.hasLast = false;
}

uint8_t ppStageNextLocation(uint8_t current, uint8_t count, uint32_t seed)
{
  if (count <= 1) {
    return 0;
  }
  uint32_t x = mixSeed(seed);
  if (current >= count) {
    return static_cast<uint8_t>(x % count);
  }
  uint8_t r = static_cast<uint8_t>(x % (count - 1));
  return r >= current ? static_cast<uint8_t>(r + 1) : r;
}

PpStageProp ppStagePropFor(PpStageScene scene)
{
  switch (scene) {
    case PP_SCENE_BEACH: {
      return PP_PROP_BALL;
    }
    case PP_SCENE_FOREST: {
      return PP_PROP_LEAF;
    }
    case PP_SCENE_CAMP_NIGHT: {
      return PP_PROP_FIREFLY;
    }
    default: {
      return PP_PROP_BUTTERFLY;
    }
  }
}

void ppStageStartPlay(PpStage& st, PpStageScene scene, uint32_t now)
{
  if (!st.animationsOn) {
    return;
  }
  st.reaction = PP_REACT_NONE;
  st.moment = PP_MOMENT_PLAY;
  st.momentAt = now;
  st.momentScene = scene;
  st.hasLast = false;
}

void ppStageStartEvolve(PpStage& st, uint32_t now)
{
  if (!st.animationsOn) {
    return;
  }
  st.reaction = PP_REACT_NONE;
  st.moment = PP_MOMENT_EVOLVE;
  st.momentAt = now;
  st.momentScene = PP_SCENE_MEADOW;
  st.longEvolve = st.homeLocation != PP_STAGE_NO_LOCATION;
  st.hasLast = false;
}

void ppStageDropPlay(PpStage& st)
{
  if (st.playRole != PP_ROLE_NONE || st.pendRole != PP_ROLE_NONE) {
    dropPlay(st);
    st.hasLast = false;
  }
}

void ppStageCancel(PpStage& st)
{
  dropPlay(st);
  st.reaction = PP_REACT_NONE;
  st.moment = PP_MOMENT_NONE;
  st.card = PP_SCARD_NONE;
  st.hasLast = false;
}

uint32_t ppStageReactionMs(PpPetReaction reaction)
{
  switch (reaction) {
    case PP_REACT_HAPPY:
      return 1500;
    case PP_REACT_FLOP:
      return 2000;
    case PP_REACT_BERRY:
      return 1400;
    case PP_REACT_BERRY_FULL:
      return 1400;
    case PP_REACT_ALERT:
      return 1000;
    case PP_REACT_WAKE:
      return 800;
    case PP_REACT_BUBBLE:
      return 80 + 1500 + 80;
    case PP_REACT_NONE:
    default:
      return 0;
  }
}

bool ppStageBusy(const PpStage& st, uint32_t now)
{
  if (st.moment != PP_MOMENT_NONE && elapsedSince(now, st.momentAt) < momentLengthOf(st)) {
    return true;
  }
  if (st.playRole != PP_ROLE_NONE || st.pendRole != PP_ROLE_NONE) {
    return true;
  }
  return reactionActive(st, now);
}

bool ppStageMomentDone(const PpStage& st, uint32_t now)
{
  return st.moment != PP_MOMENT_NONE && elapsedSince(now, st.momentAt) >= momentLengthOf(st);
}

bool ppStagePose(PpStage& st, const PpStageTimings& timings, uint32_t now, PpStagePose& out)
{
  // Idle in the home scene. Asleep it is night: the camp if the camp is home, else the night meadow.
  const PpStageScene nightScene = (st.homeScene == PP_SCENE_CAMP_NIGHT) ? PP_SCENE_CAMP_NIGHT : PP_SCENE_MEADOW_NIGHT;
  const PpStageScene baseScene = (st.base == PP_STAGE_ASLEEP) ? nightScene : st.homeScene;
  PpStagePose p = blankPose(baseScene);
  const bool tall = st.homeLocation != PP_STAGE_NO_LOCATION;
  p.location = st.homeLocation;
  p.night = tall && st.base == PP_STAGE_ASLEEP;
  updatePlay(st, timings, now);
  if (wandering(st)) {
    advanceWander(st, timings, now);
  }

  if (st.base == PP_STAGE_EMPTY && st.moment != PP_MOMENT_CARD) {
    p.scene = PP_SCENE_MEADOW;
    p.emptyBall = true;
    p.night = false;
    if (tall) {
      p.location = 0;   // no pet yet: the meadow
    }
  } else if (st.moment == PP_MOMENT_PLAY) {
    uint32_t e = elapsedSince(now, st.momentAt);
    if (e > PP_STAGE_PLAY_MS) {
      e = PP_STAGE_PLAY_MS;
    }
    p.scene = st.momentScene;
    p.propKind = (uint8_t)ppStagePropFor(st.momentScene);
    if (tall && st.momentLocation != PP_STAGE_NO_LOCATION) {
      p.location = st.momentLocation;
    }
    p.night = false;
    chasePose(timings, e, p);
  } else if (st.moment == PP_MOMENT_CARD) {
    const uint32_t e = elapsedSince(now, st.momentAt);
    const bool moving = st.animationsOn;
    p.night = false;
    p.scene = st.homeScene;
    switch (st.card) {
      case PP_SCARD_EAT: {
        if (moving) {
          resolveLoop(timings, PP_SANIM_EAT, e, p);
        }
        p.symbol = PP_SYM_BERRY_HELD;
        break;
      }
      case PP_SCARD_REFUSE: {
        if (moving && roleOnce(timings, PP_ROLE_REFUSE, e, false, p)) {
          // the pet's own "no"
        } else if (moving && e < 900) {
          p.dx = ((e / 150) % 2 == 0) ? 12 : -12;
        }
        break;
      }
      case PP_SCARD_ARRIVE: {
        if (moving && e < PP_STAGE_CARD_WALK_MS) {
          p.dx = static_cast<int16_t>(-PP_STAGE_WALK_SPAN +
                                      static_cast<int32_t>(PP_STAGE_WALK_SPAN) * static_cast<int32_t>(e) / PP_STAGE_CARD_WALK_MS);
          resolveLoop(timings, PP_SANIM_WALK, e, p);
        } else if (moving) {
          resolveLoop(timings, PP_SANIM_IDLE, e - PP_STAGE_CARD_WALK_MS, p);
        }
        break;
      }
      case PP_SCARD_RETIRE: {
        // The pet that left: the caller passes it as the old form.
        p.oldForm = true;
        if (moving && e < PP_STAGE_CARD_WALK_MS) {
          p.dx = static_cast<int16_t>(static_cast<int32_t>(PP_STAGE_WALK_SPAN) * static_cast<int32_t>(e) / PP_STAGE_CARD_WALK_MS);
          resolveLoop(timings, PP_SANIM_WALK, e, p);
        } else {
          p.dx = PP_STAGE_WALK_SPAN;
        }
        break;
      }
      case PP_SCARD_EVOLVED: {
        if (moving) {
          resolveLoop(timings, PP_SANIM_IDLE, e, p);
        }
        p.symbol = PP_SYM_SPARKLES;
        break;
      }
      case PP_SCARD_STILL:
      default: {
        if (moving) {
          resolveLoop(timings, PP_SANIM_IDLE, e, p);
        }
        break;
      }
    }
  } else if (st.moment == PP_MOMENT_EVOLVE && st.longEvolve) {
    const uint32_t e = elapsedSince(now, st.momentAt);
    p.night = false;
    if (e < PP_STAGE_EVOLVE_CHARGE_MS) {
      resolveLoop(timings, PP_SANIM_IDLE, e, p);
      p.oldForm = true;
      p.dots = static_cast<uint8_t>(e / PP_MARK_FRAME_MS);
    } else {
      // The silhouette, swapping forms on a quickening beat; the last segment and the
      // hold after it show the new form.
      p.silhouette = true;
      uint32_t t = e - PP_STAGE_EVOLVE_CHARGE_MS;
      uint8_t seg = 0;
      while (seg < 6 && t >= kSwapMs[seg]) {
        t -= kSwapMs[seg];
        ++seg;
      }
      p.oldForm = seg < 6 && (seg % 2) == 0;
    }
  } else if (st.moment == PP_MOMENT_EVOLVE) {
    uint32_t e = elapsedSince(now, st.momentAt);
    if (e > PP_STAGE_EVOLVE_MS) {
      e = PP_STAGE_EVOLVE_MS;
    }
    if (e < 1500) {
      p.oldForm = ((e / 250) % 2) == 0;
    } else if (e < 2000) {
      p.oldForm = (((e - 1500) / 125) % 2) == 0;
    } else {
      p.oldForm = false;
    }
  } else if (!st.animationsOn) {
    // still: Idle frame 0, no symbol
  } else if (reactionActive(st, now)) {
    const uint32_t e = elapsedSince(now, st.reactionAt);
    const uint32_t len = ppStageReactionMs(st.reaction);
    const uint16_t progress = (uint16_t)((e * 1000u) / len);
    // Idle loops keep the base's phase so the pet does not restart its idle on a reaction.
    const uint32_t idleE = elapsedSince(now, st.baseAt);
    if (st.base == PP_STAGE_IDLE) {
      p.dx = wanderX(st, now);
    }
    switch (st.reaction) {
      case PP_REACT_HAPPY:
        if (!roleOnce(timings, PP_ROLE_HAPPY, e, false, p)) {
          resolveHop(timings, e, p);
        }
        p.symbol = PP_SYM_HEARTS;
        p.symbolProgress = progress;
        break;
      case PP_REACT_FLOP:
        if (roleOnce(timings, PP_ROLE_FAINT, e, true, p)) {
          // the pet's own faint, held on its last frame
        } else {
          p.tipped = e >= kFlopTipStart && e < kFlopTipEnd;
          if (e >= kFlopTipStart && e < kFlopHopEnd) {
            p.dy = kFlopDy;
          }
        }
        if (e >= kFlopStarsStart) {
          p.symbol = PP_SYM_STARS;
          p.symbolProgress = progress;
        }
        break;
      case PP_REACT_BERRY:
        if (e < kBerryHopStart) {
          resolveLoop(timings, PP_SANIM_IDLE, idleE, p);
        } else {
          resolveHop(timings, e - kBerryHopStart, p);
        }
        p.symbol = PP_SYM_BERRY;
        p.symbolProgress = progress;
        break;
      case PP_REACT_BERRY_FULL:
        resolveLoop(timings, PP_SANIM_IDLE, idleE, p);
        p.symbol = PP_SYM_BERRY_BOUNCE;
        p.symbolProgress = progress;
        break;
      case PP_REACT_ALERT:
        if (!roleOnce(timings, PP_ROLE_ALERT, e, false, p) && e < kAlertRiseMs) {
          p.dy = kAlertDy;
        }
        p.symbol = PP_SYM_ALERT;
        p.symbolProgress = progress;
        break;
      case PP_REACT_BUBBLE:
        // The pet looks up (a small rise) while the bubble pops in over its head.
        if (!roleOnce(timings, PP_ROLE_ALERT, e, false, p) && e < kAlertRiseMs) {
          p.dy = kAlertDy;
        }
        p.symbol = PP_SYM_BUBBLE;
        p.symbolProgress = progress;
        break;
      case PP_REACT_WAKE:
        p.scene = st.homeScene;
        p.night = false;
        if (!roleOnce(timings, PP_ROLE_WAKE, e, false, p)) {
          resolveHop(timings, e, p);
        }
        break;
      case PP_REACT_NONE:
      default:
        break;
    }
  } else if (st.playRole != PP_ROLE_NONE && st.playStarted && st.base == PP_STAGE_IDLE) {
    // A role played once (or a few times) where the pet stands.
    const uint32_t one = loopTotal(timings.role[st.playRole]);
    p.dx = wanderX(st, now);
    if (one > 0) {
      p.role = st.playRole;
      p.frame = onceFrame(timings.role[st.playRole], elapsedSince(now, st.playAt) % one);
    }
  } else if (st.base == PP_STAGE_ASLEEP) {
    const uint32_t e = elapsedSince(now, st.baseAt);
    resolveLoop(timings, PP_SANIM_SLEEP, e, p);
    p.symbol = PP_SYM_ZZZ;
    p.symbolProgress = (uint16_t)((e % kZzzPeriodMs) / 3);
  } else if (st.base == PP_STAGE_SIGN) {
    // Stopped by the sign: no strolls and no hops. Now and then one slow pass of the
    // idle animation, a look up, then still again.
    const uint32_t e = elapsedSince(now, st.baseAt) % kSignLookPeriodMs;
    if (roleOnce(timings, PP_ROLE_WAIT, elapsedSince(now, st.baseAt), true, p)) {
      // rich art: it settles down to wait and stays so
    } else if (e >= kSignLookPeriodMs - kSignLookMs) {
      resolveLoop(timings, PP_SANIM_IDLE, e - (kSignLookPeriodMs - kSignLookMs), p);
    }
  } else {
    // Idle: the wander. Standing is the still first frame; a bob is one pass of
    // the idle animation; a walk moves to a new spot facing the way it goes.
    const uint32_t e = elapsedSince(now, st.wanderAt);
    p.dx = wanderX(st, now);
    if (st.wanderKind == kWanderWalk) {
      resolveLoop(timings, PP_SANIM_WALK, e, p);
      p.mirror = st.wanderToX < st.wanderFromX;
    } else if (st.wanderKind == kWanderBob) {
      resolveLoop(timings, PP_SANIM_IDLE, e, p);
    } else if (st.wanderKind == kWanderFidget) {
      roleOnce(timings, PP_ROLE_FIDGET, e, false, p);
    } else if (st.wanderKind == kWanderHop) {
      resolveHop(timings, e, p);
    } else if (st.wanderKind == kWanderSit && hasRole(timings, PP_ROLE_IDLE) &&
               roleOnce(timings, PP_ROLE_WAIT, e, true, p)) {
      // rich art: this rest is sat out
    } else if (hasRole(timings, PP_ROLE_IDLE)) {
      // Rich art breathes while it stands, or does what its stance says.
      const PpAnimRole stance = static_cast<PpAnimRole>(st.stanceRole);
      roleLoop(timings, st.stanceRole < PP_ROLE_COUNT && hasRole(timings, stance) ? stance : PP_ROLE_IDLE,
               elapsedSince(now, st.baseAt), p);
      if (st.wanderKind == kWanderLook) {
        p.facing = st.wanderFacing;
      }
    }
  }
  // A still pet with rich art is drawn from that art too, so the picture never changes
  // source between a stand and a move.
  if (p.role == PP_ROLE_NONE && p.anim == PP_SANIM_IDLE && p.frame == 0 && hasRole(timings, PP_ROLE_IDLE)) {
    p.role = PP_ROLE_IDLE;
  }

  // The sign stands by the pet in its home scene, not in a play scene or the evolve.
  if (st.base == PP_STAGE_SIGN && st.moment == PP_MOMENT_NONE) {
    p.sign = st.sign;
  }
  // Marks show at home with the pet up: not asleep, not in a play scene or the evolve.
  ppMarksExpire(st.marks, st.animationsOn, now);
  if ((st.base == PP_STAGE_IDLE || st.base == PP_STAGE_SIGN) && st.moment == PP_MOMENT_NONE) {
    for (uint8_t i = 0; i < PP_MARK_KINDS; ++i) {
      p.marks[i] = ppMarkView(st.marks, static_cast<PpMarkKind>(i), st.animationsOn, now);
    }
  }
  // The name pill: home only, by day, for a short while after a wake or a play.
  if (st.pillOn) {
    if (elapsedSince(now, st.pillAt) >= PP_STAGE_PILL_MS) {
      st.pillOn = false;
    } else if (tall && st.moment == PP_MOMENT_NONE && !p.night && !p.emptyBall) {
      p.pill = true;
    }
  }
  const bool changed = !st.hasLast || !poseEqual(st.last, p);
  st.last = p;
  st.hasLast = true;
  out = p;
  return changed;
}

uint8_t ppStageLoopFrame(const PpAnimTiming& t, uint32_t elapsed)
{
  uint32_t total = loopTotal(t);
  if (total == 0) {
    return 0;
  }
  uint32_t pos = elapsed % total;
  uint32_t acc = 0;
  for (uint8_t i = 0; i < t.frames; ++i) {
    acc += t.ms[i];
    if (pos < acc) {
      return i;
    }
  }
  return 0;
}

PpStageScene ppStagePlayScene(uint32_t seed)
{
  return static_cast<PpStageScene>(mixSeed(seed) % PP_SCENE_PLAY_COUNT);
}

PpStageBase ppStageBaseFor(bool hasPet, bool goReady, bool atSign)
{
  if (!hasPet) {
    return PP_STAGE_EMPTY;
  }
  if (!goReady) {
    return PP_STAGE_ASLEEP;
  }
  return atSign ? PP_STAGE_SIGN : PP_STAGE_IDLE;
}

bool ppStageGoReadyAfter(bool goReady, PpFeedbackEvent event)
{
  if (event == PP_FEEDBACK_READY) {
    return true;
  }
  if (event == PP_FEEDBACK_DISCONNECTED) {
    return false;
  }
  return goReady;
}
