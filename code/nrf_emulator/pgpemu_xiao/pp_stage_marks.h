#pragma once
// Small event marks on the tall stage, and the cooldown that keeps full-body reactions rare.
// Pure logic: no drawing, no clock, no allocation. The caller passes `now` in milliseconds.
//
// Every catch, flee and spin gets a small mark near the pet, and the pet keeps doing what
// it was doing. A full-body reaction (a hop with hearts, the "!" bubble) plays at most once
// per cooldown; when a burst of events goes quiet, the pet reacts once to how it went.

#include <stdint.h>

#include "pp_anim_logic.h"

enum PpMarkKind : uint8_t {
  PP_MARK_CATCH,        // a cream ball with a teal band, beside the head; holds, counts the run
  PP_MARK_FLEE,         // a puff above the head that lingers, then breaks up; a repeat replays it
  PP_MARK_SPIN,         // a berry falls to the feet line; holds, counts the run
  PP_MARK_SPIN_DOWN,    // a turned-down spin: a hollow ring on the grass; no hold
  PP_MARK_SPIN_HOLLOW,  // a spin with the pantry full: a hollow berry; holds 1 s
  PP_MARK_DISK,         // a spin: a disk in an upper corner pops in, spins, fades; no hold
  PP_MARK_KINDS
};

static constexpr uint32_t PP_MARK_FRAME_MS = 80;
static constexpr uint32_t PP_MARK_HOLD_MS = 4000;
// Catches (or spins) less than this apart are one run: each new mark's pill counts the run.
static constexpr uint32_t PP_MARK_RUN_MS = 30000;
static constexpr uint32_t PP_MARK_HOLLOW_HOLD_MS = 1000;
static constexpr uint8_t PP_MARK_COUNT_MAX = 99;
// The disk: two steps to pop in, sixteen spinning, two to fade.
static constexpr uint8_t PP_MARK_DISK_POP = 2;
static constexpr uint8_t PP_MARK_DISK_STEPS = 20;
static constexpr uint8_t PP_MARK_GONE = 0xFF;

struct PpMark {
  bool live;
  uint32_t at;       // when the pop-in began
  uint32_t lastAt;   // the last event of this kind
  uint8_t count;     // 1..99, this kind's run so far; the pill shows from 2
  int16_t dx;        // where the pet stood at the spawn (stage units); the mark stays there
  uint32_t runAt;    // the last event of the run
};

struct PpMarks {
  PpMark m[PP_MARK_KINDS];
};

// What to draw for one kind at a given time.
struct PpMarkView {
  uint8_t frame;   // PP_MARK_GONE: nothing to draw
  uint8_t count;
  int16_t dx;
};

void ppMarksInit(PpMarks& marks);
// An event of this kind. A held mark that is still showing keeps its place and its pop-in:
// the count goes up (to 9) and the hold restarts. After it has gone, a counted kind within
// PP_MARK_RUN_MS of the last one pops in again with the run's count. A mark with no hold
// replays from the start.
void ppMarksAdd(PpMarks& marks, PpMarkKind kind, int16_t dx, bool animationsOn, uint32_t now);
// The same, but the caller says what the pill counts (1..99, clamped): the mark's own run
// is not used.
void ppMarksAddCount(PpMarks& marks, PpMarkKind kind, int16_t dx, uint8_t count, bool animationsOn, uint32_t now);
// The frame at `now`: the pop-in steps 80 ms each, then the held frame until the hold ends.
// With animations off a mark is one still picture for its hold.
PpMarkView ppMarkView(const PpMarks& marks, PpMarkKind kind, bool animationsOn, uint32_t now);
// Forgets the marks that are over, so a millis() wrap can never bring one back.
void ppMarksExpire(PpMarks& marks, bool animationsOn, uint32_t now);
void ppMarksClear(PpMarks& marks);

// ------------------------------------------------------------------ reaction cooldown

static constexpr uint32_t PP_REACT_COOLDOWN_MS = 20000;
static constexpr uint32_t PP_BURST_QUIET_MS = 4000;

struct PpReactGate {
  bool cooling;
  uint32_t reactedAt;
  bool burst;            // events came that earned no reaction of their own
  uint32_t lastEventAt;
  uint8_t catches;
  uint8_t flees;
};

void ppReactGateInit(PpReactGate& gate);
// The full-body reaction an event earns now; NONE inside the cooldown, or when it cannot
// play (canPlay false: the stage is not on screen, or animations are off). A catch earns
// HAPPY and a nearby Pokemon the "!" bubble; a flee never earns one. Catches and flees that
// earn nothing count toward the burst. A returned reaction starts the cooldown.
PpPetReaction ppReactGateOnEvent(PpReactGate& gate, PpFeedbackEvent event, bool canPlay, uint32_t now);
// Once a burst has been quiet for PP_BURST_QUIET_MS and the cooldown is over: HAPPY when it
// was mostly catches (and the cooldown starts), else the burst is forgotten. Waits while
// canPlay is false, so a burst on a dark screen is summed up when the screen is lit.
PpPetReaction ppReactGateTick(PpReactGate& gate, bool canPlay, uint32_t now);
