#pragma once

#include <stddef.h>
#include <stdint.h>

#include "pp_touch_logic.h"

// The 1.47 build takes its margin from the board header (PP_SAFE_MARGIN_147), so
// there is one knob. Host tests and the CLUE build keep the default below.
#if defined(PP_BOARD_XIAO147) && !defined(PP_GACHI_TALL_MARGIN)
#include "pp_board.h"
#endif

// The tall PokeGachi home layout (a screen clearly taller than wide, such as the
// 172x320 of the 1.47): where the top bar, stage, name, track rows, the three
// touch buttons and the bottom line go. Pure: no Arduino, no drawing. The drawing
// in pp_gachi_ui.cpp and the touch zones both come from ppGachiTallLayout, so a
// button and its tap area cannot drift apart. Host tests in tests/layout/.
//
// Text is the Adafruit 5x7 font: 6 * size pixels per character, 8 * size per line.

struct PpRect {
  int16_t x, y, w, h;
};

// Margin the drawing passes in: on the 1.47 this is PP_SAFE_MARGIN_147 (pp_board.h).
#ifndef PP_GACHI_TALL_MARGIN
#define PP_GACHI_TALL_MARGIN 6
#endif

// Text sizes the tall drawing uses, so the tests measure what is drawn.
static constexpr uint8_t PP_GACHI_TALL_TOP_SIZE = 1;      // identity and link word
static constexpr uint8_t PP_GACHI_TALL_NAME_SIZE = 2;     // pet name line; size 1 when it does not fit
static constexpr uint8_t PP_GACHI_TALL_TRACK_SIZE = 1;    // FOOD, JOY, XP
static constexpr uint8_t PP_GACHI_TALL_READY_SIZE = 2;    // READY in place of the tracks
static constexpr uint8_t PP_GACHI_TALL_BUTTON_SIZE = 1;   // FEED 3, PLAY, BATTLE 1, FULL 10/10
static constexpr uint8_t PP_GACHI_TALL_BOTTOM_SIZE = 1;   // counters, countdown or warning

static constexpr uint8_t PP_GACHI_TRACK_PIPS = 5;
// The battery icon: a small bolt, then the body with four segments and its nub.
static constexpr int16_t PP_GACHI_BATTERY_ICON_W = 24;
static constexpr int16_t PP_GACHI_BATTERY_ICON_H = 8;

inline int16_t ppGachiCharW(uint8_t size)
{
  return static_cast<int16_t>(6 * size);
}

// Width in pixels of s at a text size.
int16_t ppGachiTextW(const char* s, uint8_t size);

// True when the screen is clearly taller than wide (h / w >= 5 / 4). False for the
// CLUE's 240x240 and the 240x200 stage area, which keep their own layout.
bool ppGachiLayoutIsTall(int16_t w, int16_t h);

struct PpGachiTallLayout {
  PpRect topBar;      // holds identity, battery and linkWord
  PpRect identity;    // "TRAVIS 1/3", first line, left
  PpRect battery;     // the icon, first line, right
  PpRect linkWord;    // CONNECTED, second line, drawn right-aligned
  PpRect stage;       // the scene and pet; also the pet's touch zone
  PpRect nameLine;    // pet name and stage, or the no-pet text
  PpRect trackFood, trackJoy, trackXp;   // word and five pips, left of their button
  PpRect feed, play, battle;             // the touch buttons, one per track row
  PpRect bottomLine;  // counters, or the countdown or warning text in their place
  PpRect waitUpper, waitLower;   // no pet: the two small lines of the waiting text, around nameLine
};

// The layout inside a margin on a w x h screen. False when it does not fit (then
// nothing in `out` is meaningful).
bool ppGachiTallLayout(int16_t w, int16_t h, int16_t margin, PpGachiTallLayout& out);

// The home screen's layout on a w x h screen: true and the layout when the screen is
// tall and the layout fits inside PP_GACHI_TALL_MARGIN; false means the CLUE layout.
bool ppGachiTallHome(int16_t w, int16_t h, PpGachiTallLayout& out);

enum PpGachiTouchId : uint8_t { PP_TOUCH_FEED = 1, PP_TOUCH_PLAY, PP_TOUCH_BATTLE, PP_TOUCH_PET };

// The home screen's touch zones: Feed, Play, Battle, then the pet. Returns 4.
uint8_t ppGachiTallZones(const PpGachiTallLayout& layout, PpTouchZone out[4]);

// Filled pips of a track, 0..5: none at 0, at least one for any progress, all five
// only when the track is full (value >= need). 0 when need is 0.
uint8_t ppGachiTrackPips(uint8_t value, uint8_t need);

// A button's text: "FEED n" and "BATTLE n" with the pantry count ("FULL 10/10" and
// "FULL 5/5" at the caps), "PLAY". Cut to the buffer.
void ppGachiTallButtonLabel(char* buf, size_t cap, PpGachiTouchId id, uint8_t count);

// True when a button is drawn enabled and a tap on it acts: whenever there is a pet.
// A FULL button (the pantry at its cap) stays live: Feed and Battle use what is in
// it. With an empty pantry the action runs and shows its refusal card, as the menu
// row does. The pet zone is not a button and is always live.
bool ppGachiTallButtonLive(PpGachiTouchId id, bool hasPet);

// The counters line in at most maxChars characters: the CLUE's
// "caught 12  fled 3  spun 8" when it fits, else with single spaces
// ("caught 120 fled 30 spun 8"), else short ("C 999  F 999  S 999", then
// "C 999 F 999 S 999"), else cut. Cut to the buffer too.
void ppGachiCountersText(char* buf, size_t cap, unsigned caught, unsigned fled, unsigned spun, int16_t maxChars);

// Largest text size from 1 to maxSize at which s is at most roomW wide and one
// line of it at most roomH tall; 1 when none is (the caller cuts the text then).
uint8_t ppTallTextSize(const char* s, int16_t roomW, int16_t roomH, uint8_t maxSize);

// ---------------------------------------------------------------- battle picks

// The battle screen's hint line and its row of three picks (FIRE, WATER, GRASS, left
// to right) on any w x h screen: ppGachiDrawBattle draws with these numbers, and a tap
// on a pick throws it. Each pick's tap zone holds its drawn cell, spans the cell's
// third of the width and is at least a finger (36 px) tall: from the cell's top (or
// higher, when the room below is short) down to the bottom edge, or the safe margin
// on a tall screen.
static constexpr char PP_GACHI_BATTLE_HINT_LEFT[] = "A:throw";
static constexpr char PP_GACHI_BATTLE_HINT_RIGHT[] = "B:next";
static constexpr uint8_t PP_GACHI_BATTLE_PICKS = 3;

struct PpGachiBattleLayout {
  uint8_t hintSize;   // text size of the hints: 2 when both fit on the line, else 1
  int16_t hintY;      // top of the hint line
  uint8_t pickSize;   // text size of the pick names
  PpRect picks[PP_GACHI_BATTLE_PICKS];   // each pick's drawn cell
  PpRect zones[PP_GACHI_BATTLE_PICKS];   // each pick's tap zone, holding its cell
};

void ppGachiBattleLayout(int16_t w, int16_t h, PpGachiBattleLayout& out);

// The picks' touch zones (layout.zones), id pick + 1 (1 FIRE, 2 WATER, 3 GRASS). Returns 3.
uint8_t ppGachiBattleZones(const PpGachiBattleLayout& layout, PpTouchZone out[PP_GACHI_BATTLE_PICKS]);

// ---------------------------------------------------------------- tall text status screen

// The plain text home screen (PokeGachi off) on a tall screen, drawn by
// pp_status_draw.cpp: the header and battery, the identity name, the lines band
// (link word, the sleep countdown in two lines, counters, last event) and two hint
// lines at the bottom, everything inside the margin.
static constexpr uint8_t PP_STATUS_TALL_HEADER_SIZE = 1;     // "PGP+ CLONE  1/3"
static constexpr uint8_t PP_STATUS_TALL_NAME_MAX_SIZE = 6;   // the identity name, as large as fits
static constexpr uint8_t PP_STATUS_TALL_LINK_SIZE = 2;       // WAITING, CONNECTED, DISCONNECTED
static constexpr uint8_t PP_STATUS_TALL_SLEEP_SIZE = 2;      // "sleep in" over "MM:SS"
static constexpr uint8_t PP_STATUS_TALL_COUNTERS_SIZE = 1;   // ppGachiCountersText
static constexpr uint8_t PP_STATUS_TALL_EVENT_SIZE = 2;      // last event; size 1 when it does not fit
static constexpr uint8_t PP_STATUS_TALL_HINT_SIZE = 1;

struct PpStatusTallLayout {
  PpRect header;       // first line, left
  PpRect battery;      // first line, right
  PpRect name;         // the identity name, centred
  PpRect band;         // what ppStatusDrawLines redraws (and the reset bar covers)
  PpRect link;         // link word
  PpRect sleepWord;    // "sleep in"
  PpRect sleepTime;    // "MM:SS"
  PpRect counters;
  PpRect event;        // last event
  PpRect hintsTop;     // "A hold: reset" left, "B: wake" right
  PpRect hintsBottom;  // "A+B: menu" centred
};

bool ppStatusTallLayout(int16_t w, int16_t h, int16_t margin, PpStatusTallLayout& out);

// True and the layout when the screen is tall and the layout fits inside
// PP_GACHI_TALL_MARGIN; false means the CLUE's text screen.
bool ppStatusTallScreen(int16_t w, int16_t h, PpStatusTallLayout& out);
