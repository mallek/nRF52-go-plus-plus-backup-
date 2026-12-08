#pragma once

#include <stdint.h>

#include "pp_gachi_layout.h"   // PpHomeCtl

// The tall home screen's focus and its A press. Pure: no Arduino, no drawing, no clock;
// the caller passes `now` in milliseconds. Host tests in tests/layout/.
//
// Three controls, in focus order: the stage (PLAY, or EVOLVE / RETIRE when the pet is
// ready), FEED and FIGHT. A control that cannot act is drawn as a flat tile, has no
// touch zone and is skipped by the focus. B moves the focus, A acts on it.

struct PpHomeLive {
  bool stage;
  bool feed;
  bool fight;
};

// What can act. The stage whenever there is a pet. FEED with a berry, unless the pet is
// ready (then FEED is a flat FULL tile). FIGHT with an opponent waiting, ready or not.
PpHomeLive ppHomeLive(bool hasPet, bool ready, uint8_t berries, uint8_t opponents);
bool ppHomeIsLive(const PpHomeLive& live, PpHomeCtl ctl);
uint8_t ppHomeLiveCount(const PpHomeLive& live);

// Where the focus starts on every wake: the stage when it is live, else the first live
// control, else NONE.
PpHomeCtl ppHomeFocusStart(const PpHomeLive& live);
// The B press: the next live control after `cur` in focus order, wrapping. `cur` when it
// is the only live one; the start when `cur` is not live; NONE when nothing is.
PpHomeCtl ppHomeFocusNext(PpHomeCtl cur, const PpHomeLive& live);
// `cur` while it stays live, else the start (a control went flat under the focus).
PpHomeCtl ppHomeFocusKeep(PpHomeCtl cur, const PpHomeLive& live);

// The hint word for A on a control: "play", "evolve" or "retire" on the stage (final
// is the pet's last form), "feed", "fight". "" for NONE.
const char* ppHomeActionWord(PpHomeCtl ctl, bool ready, bool final);
// The stage control's word in the bar: "PLAY", "EVOLVE" or "RETIRE".
const char* ppHomeStageWord(bool ready, bool final);

// The A press that acts: a short press of A alone. The press that woke the screen and a
// press the UI swallowed never start one (the caller passes only presses that may act).
// An A + B chord, or a hold of PP_HOME_PRESS_MAX_MS or more (the factory-reset hold
// included), does nothing on release.
static constexpr uint32_t PP_HOME_PRESS_MAX_MS = 1000;

struct PpHomePress {
  bool tracking;
  bool spoiled;
  uint32_t at;
};

void ppHomePressReset(PpHomePress& p);
// Every loop. startEdge: this loop's A press, when it may act. Returns true once, on the
// release of a press that acts.
bool ppHomePressUpdate(PpHomePress& p, bool startEdge, bool aDown, bool bDown, uint32_t now);
