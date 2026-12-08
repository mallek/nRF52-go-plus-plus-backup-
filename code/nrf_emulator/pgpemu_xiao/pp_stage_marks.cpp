#include "pp_stage_marks.h"

namespace {

// The full puff stays up this many extra 80 ms steps (about 0.6 s) before it breaks up.
constexpr uint8_t kFleeLinger = 7;

struct MarkRule {
  uint8_t intro;     // 80 ms steps before the held (or last) frame, lingering steps included
  bool held;         // stays after the pop-in until its hold ends
  uint32_t holdMs;   // after the last event of its kind
  bool counts;       // repeats add to the pill
  uint8_t still;     // the frame shown with animations off
  uint8_t linger;    // extra steps frame 1 stays up (the full puff)
  uint8_t skip;      // steps a repeat skips while the mark is up (the disk's pop-in)
};

MarkRule ruleFor(PpMarkKind kind)
{
  switch (kind) {
    case PP_MARK_CATCH: {
      return {3, true, PP_MARK_HOLD_MS, true, 3, 0, 0};
    }
    case PP_MARK_FLEE: {
      return {4 + kFleeLinger, false, 0, false, 1, kFleeLinger, 0};
    }
    case PP_MARK_SPIN: {
      return {3, true, PP_MARK_HOLD_MS, true, 3, 0, 0};
    }
    case PP_MARK_SPIN_DOWN: {
      return {3, false, 0, false, 1, 0, 0};
    }
    case PP_MARK_SPIN_HOLLOW: {
      return {1, true, PP_MARK_HOLLOW_HOLD_MS, false, 1, 0, 0};
    }
    case PP_MARK_DISK: {
      return {PP_MARK_DISK_STEPS, false, 0, false, PP_MARK_DISK_POP + 2, 0, PP_MARK_DISK_POP};
    }
    default: {
      return {0, false, 0, false, 0, 0, 0};
    }
  }
}

uint32_t since(uint32_t now, uint32_t then)
{
  return static_cast<uint32_t>(now - then);
}

// With animations off every mark is a still picture for its hold, or for the normal hold
// when it has none.
uint32_t stillMs(const MarkRule& r)
{
  return r.held ? r.holdMs : PP_MARK_HOLD_MS;
}

uint8_t frameAt(const PpMark& m, const MarkRule& r, bool animationsOn, uint32_t now)
{
  if (!m.live) {
    return PP_MARK_GONE;
  }
  if (!animationsOn) {
    return since(now, m.lastAt) < stillMs(r) ? r.still : PP_MARK_GONE;
  }
  uint32_t e = since(now, m.at);
  uint32_t introMs = r.intro * PP_MARK_FRAME_MS;
  if (e < introMs) {
    uint8_t step = static_cast<uint8_t>(e / PP_MARK_FRAME_MS);
    if (r.linger != 0 && step >= 1) {
      return step <= 1 + r.linger ? 1 : static_cast<uint8_t>(step - r.linger);
    }
    return step;
  }
  if (r.held && since(now, m.lastAt) < r.holdMs) {
    return static_cast<uint8_t>(r.intro - r.linger);
  }
  return PP_MARK_GONE;
}

bool clear(const PpReactGate& gate, uint32_t now)
{
  return !gate.cooling || since(now, gate.reactedAt) >= PP_REACT_COOLDOWN_MS;
}

void startCooldown(PpReactGate& gate, uint32_t now)
{
  gate.cooling = true;
  gate.reactedAt = now;
  gate.burst = false;
  gate.catches = 0;
  gate.flees = 0;
}

uint8_t bump(uint8_t v)
{
  return v == 0xFF ? v : static_cast<uint8_t>(v + 1);
}

}  // namespace

void ppMarksInit(PpMarks& marks)
{
  ppMarksClear(marks);
}

void ppMarksClear(PpMarks& marks)
{
  for (uint8_t i = 0; i < PP_MARK_KINDS; ++i) {
    marks.m[i] = {false, 0, 0, 0, 0, 0};
  }
}

void ppMarksAdd(PpMarks& marks, PpMarkKind kind, int16_t dx, bool animationsOn, uint32_t now)
{
  if (kind >= PP_MARK_KINDS) {
    return;
  }
  PpMark& m = marks.m[kind];
  MarkRule r = ruleFor(kind);
  bool showing = frameAt(m, r, animationsOn, now) != PP_MARK_GONE;
  bool inRun = r.counts && m.count > 0 && since(now, m.runAt) < PP_MARK_RUN_MS;
  m.runAt = now;
  if (showing && r.held) {
    m.lastAt = now;
    if (r.counts && m.count < PP_MARK_COUNT_MAX) {
      ++m.count;
    }
    return;
  }
  if (showing) {
    // No hold: the same mark plays again where it was.
    m.at = now - static_cast<uint32_t>(r.skip) * PP_MARK_FRAME_MS;
    m.lastAt = now;
    return;
  }
  uint8_t runCount = 1;
  if (inRun) {
    runCount = m.count < PP_MARK_COUNT_MAX ? static_cast<uint8_t>(m.count + 1) : m.count;
  }
  m.live = true;
  m.at = now;
  m.lastAt = now;
  m.count = runCount;
  m.dx = dx;
}

void ppMarksAddCount(PpMarks& marks, PpMarkKind kind, int16_t dx, uint8_t count, bool animationsOn, uint32_t now)
{
  if (kind >= PP_MARK_KINDS) {
    return;
  }
  ppMarksAdd(marks, kind, dx, animationsOn, now);
  marks.m[kind].count = count == 0 ? 1 : (count > PP_MARK_COUNT_MAX ? PP_MARK_COUNT_MAX : count);
}

PpMarkView ppMarkView(const PpMarks& marks, PpMarkKind kind, bool animationsOn, uint32_t now)
{
  PpMarkView v = {PP_MARK_GONE, 0, 0};
  if (kind >= PP_MARK_KINDS) {
    return v;
  }
  const PpMark& m = marks.m[kind];
  v.frame = frameAt(m, ruleFor(kind), animationsOn, now);
  if (v.frame != PP_MARK_GONE) {
    v.count = m.count;
    v.dx = m.dx;
  }
  return v;
}

void ppMarksExpire(PpMarks& marks, bool animationsOn, uint32_t now)
{
  for (uint8_t i = 0; i < PP_MARK_KINDS; ++i) {
    PpMark& m = marks.m[i];
    if (m.live && frameAt(m, ruleFor(static_cast<PpMarkKind>(i)), animationsOn, now) == PP_MARK_GONE) {
      m.live = false;
    }
  }
}

void ppReactGateInit(PpReactGate& gate)
{
  gate = {false, 0, false, 0, 0, 0};
}

PpPetReaction ppReactGateOnEvent(PpReactGate& gate, PpFeedbackEvent event, bool canPlay, uint32_t now)
{
  if (gate.cooling && clear(gate, now)) {
    // Forget an old cooldown, so a millis() wrap can never bring it back.
    gate.cooling = false;
  }
  switch (event) {
    case PP_FEEDBACK_CAUGHT: {
      gate.lastEventAt = now;
      if (canPlay && clear(gate, now)) {
        startCooldown(gate, now);
        return PP_REACT_HAPPY;
      }
      gate.burst = true;
      gate.catches = bump(gate.catches);
      return PP_REACT_NONE;
    }
    case PP_FEEDBACK_FLED: {
      // A flee is routine: the puff is all it gets.
      gate.lastEventAt = now;
      gate.burst = true;
      gate.flees = bump(gate.flees);
      return PP_REACT_NONE;
    }
    case PP_FEEDBACK_POKEMON_NEARBY: {
      if (canPlay && clear(gate, now)) {
        startCooldown(gate, now);
        return PP_REACT_BUBBLE;
      }
      return PP_REACT_NONE;
    }
    default: {
      return PP_REACT_NONE;
    }
  }
}

PpPetReaction ppReactGateTick(PpReactGate& gate, bool canPlay, uint32_t now)
{
  if (gate.cooling && clear(gate, now)) {
    gate.cooling = false;
  }
  if (!gate.burst || !canPlay || gate.cooling || since(now, gate.lastEventAt) < PP_BURST_QUIET_MS) {
    return PP_REACT_NONE;
  }
  if (gate.catches > gate.flees) {
    startCooldown(gate, now);
    return PP_REACT_HAPPY;
  }
  gate.burst = false;
  gate.catches = 0;
  gate.flees = 0;
  return PP_REACT_NONE;
}
