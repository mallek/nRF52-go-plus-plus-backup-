#pragma once
// The director: what a pet with rich art should do about what happens in GO. Events and
// time go in; cues for the stage and its marks come out. It keeps the catch streak and
// the level the pet last showed, and it limits how often a nearby Pokemon or a spin gets
// a reaction of its own.
// Pure: no Arduino, no clock, no drawing. The caller passes `now` in milliseconds.

#include <stdint.h>

#include "pp_feedback_logic.h"
#include "pp_gachi_streak.h"
#include "pp_gachi_tracks.h"

static constexpr uint32_t PP_DIRECTOR_ALERT_GAP_MS = 20000;
static constexpr uint32_t PP_DIRECTOR_SPIN_GAP_MS = 20000;
static constexpr uint8_t PP_DIRECTOR_COUNT_MAX = 99;     // what a mark's pill can show

struct PpDirector {
  PpStreak streak;
  uint8_t shownLevel;      // the streak level the pet last showed (0: calm)
  bool alerted;
  uint32_t alertAt;        // the last "!"
  bool spinReacted;
  uint32_t spinAt;         // the last spin the pet itself reacted to
};

struct PpCue {
  uint8_t beat;        // a PpTrackState to play once now; PP_TS_COUNT: none
  uint8_t beat2;       // one more to follow it; PP_TS_COUNT: none
  bool bubble;         // the "!" over the head
  bool catchMark;      // pop the catch mark ...
  uint8_t catchCount;  // ... with this count (the streak, 1..99)
  bool fleeMark;
  bool disk;           // a spin: the disk
  bool berry;          // a spin: a berry was gained (false with disk: the pantry was full)
};

void ppDirectorInit(PpDirector& d);
// The pet or its art changed: no streak, calm, and the gaps are forgotten.
void ppDirectorReset(PpDirector& d);
// An event from GO. berryGranted: for a spin, whether the pantry had room. visible: the
// pet can show a full-body beat now (the stage is on screen, at home, animations on).
// stanceFlags: the PP_TF_* of the stance the pet is in.
PpCue ppDirectorOnEvent(PpDirector& d, PpFeedbackEvent event, bool berryGranted, bool visible, uint8_t stanceFlags,
                        uint32_t now);
// Every loop. Cools the streak off, and lets a pet that could not show a step-up show the
// newest one once it can.
PpCue ppDirectorTick(PpDirector& d, bool visible, uint32_t now);
// The stance for the level the pet last showed: PP_TS_CALM, or PP_TS_L1 to PP_TS_L4.
PpTrackState ppDirectorStance(const PpDirector& d);
