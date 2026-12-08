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

// Text sizes the tall home (frame v3) draws with, so the tests measure what is drawn.
static constexpr uint8_t PP_GACHI_TALL_TOP_SIZE = 1;        // identity and link word
static constexpr uint8_t PP_GACHI_TALL_BAR_SIZE = 2;        // PLAY, EVOLVE or RETIRE in the action bar
static constexpr uint8_t PP_GACHI_TALL_NAME_SIZE = 2;       // pet name and stage count
static constexpr uint8_t PP_GACHI_TALL_SLOT_SIZE = 2;       // FEED, FIGHT, FULL; the no-pet banked counts
static constexpr uint8_t PP_GACHI_TALL_TRACK_SIZE = 1;      // FOOD, JOY, XP, READY and the slot counts
static constexpr uint8_t PP_GACHI_TALL_COUNTER_SIZE = 1;    // counters
static constexpr uint8_t PP_GACHI_TALL_CONDITION_SIZE = 2;  // a condition in the counters' place
static constexpr uint8_t PP_GACHI_TALL_HINT_SIZE = 1;       // A:play  B:next

static constexpr uint8_t PP_GACHI_TRACK_PIPS = 5;
// A track's pips: five 7 x 8 boxes, 2 px apart (43 px in all).
static constexpr int16_t PP_GACHI_PIP_W = 7;
static constexpr int16_t PP_GACHI_PIP_H = 8;
static constexpr int16_t PP_GACHI_PIP_PITCH = 9;
// The text status screen's battery icon: a small bolt, then the body with four segments and its nub.
static constexpr int16_t PP_GACHI_BATTERY_ICON_W = 24;
static constexpr int16_t PP_GACHI_BATTERY_ICON_H = 8;
// The home header's battery icon (body and nub) and its charging bolt.
static constexpr int16_t PP_GACHI_TALL_BATTERY_W = 18;
static constexpr int16_t PP_GACHI_TALL_BATTERY_H = 9;
static constexpr int16_t PP_GACHI_TALL_BOLT_W = 7;
static constexpr int16_t PP_GACHI_TALL_BOLT_H = 12;
// The feet line sits this far above the bottom of the scene.
static constexpr int16_t PP_GACHI_TALL_FEET_INSET = 2;

inline int16_t ppGachiCharW(uint8_t size)
{
  return static_cast<int16_t>(6 * size);
}

// Width in pixels of s at a text size.
int16_t ppGachiTextW(const char* s, uint8_t size);

// True when the screen is clearly taller than wide (h / w >= 5 / 4). False for the
// CLUE's 240x240 and the 240x200 stage area, which keep their own layout.
bool ppGachiLayoutIsTall(int16_t w, int16_t h);

// The tall home screen, frame v3: a header row, the stage frame (scene on top, the
// action bar under it), the name row, two slots (FEED and FIGHT), the counter row and
// the hint row. On 172 x 320 with a 6 px margin every number matches the design's
// layout spec. The whole stage is one control (PLAY, or EVOLVE / RETIRE when ready).
struct PpGachiTallLayout {
  PpRect header;       // the first row
  int16_t identityX;   // where the identity text starts
  int16_t linkRight;   // the link word is right-aligned to this x
  PpRect bolt;         // the charging bolt, left of the battery
  PpRect battery;      // the battery icon, right
  PpRect frame;        // the stage frame, 2 px, rounded: the stage control as drawn
  PpRect scene;        // inside the frame: the location and the pet; sprites clip to it
  int16_t feetY;       // the feet line (screen y)
  PpRect bar;          // the action bar under the scene, inside the frame
  PpRect barLabel;     // PLAY / EVOLVE / RETIRE (left), or the no-pet caption (centred)
  PpRect barTrack;     // JOY and its pips, or READY (right-aligned)
  PpRect nameRow;      // pet name left, stage count right
  PpRect slotFeed;     // left slot
  PpRect slotFight;    // right slot
  PpRect counterRow;   // the counters (size 1), or a condition (size 2)
  PpRect hintRow;      // A hint left, B hint right
  PpRect zoneStage;    // touch zones; none covers the name row or anything under the slots
  PpRect zoneFeed;
  PpRect zoneFight;
};

// The three rows inside a slot: its label (size 2), its track (or READY) and its count.
struct PpGachiSlotRows {
  PpRect label, track, count;
};
PpGachiSlotRows ppGachiSlotRows(const PpRect& slot);

// The same slot with no pet: a small label, the banked count (size 2), where it comes from.
struct PpGachiBankRows {
  PpRect label, banked, source;
};
PpGachiBankRows ppGachiBankRows(const PpRect& slot);

// The layout inside a margin on a w x h screen. False when it does not fit (then
// nothing in `out` is meaningful).
bool ppGachiTallLayout(int16_t w, int16_t h, int16_t margin, PpGachiTallLayout& out);

// The home screen's layout on a w x h screen: true and the layout when the screen is
// tall and the layout fits inside PP_GACHI_TALL_MARGIN; false means the CLUE layout.
bool ppGachiTallHome(int16_t w, int16_t h, PpGachiTallLayout& out);

// The home screen's controls, in focus order. A touch zone's id is its control.
enum PpHomeCtl : uint8_t { PP_HOME_NONE = 0, PP_HOME_STAGE, PP_HOME_FEED, PP_HOME_FIGHT };

// The three touch zones: stage, FEED, FIGHT. Returns 3. Whether a zone acts is
// ppHomeIsLive's call.
uint8_t ppGachiTallZones(const PpGachiTallLayout& layout, PpTouchZone out[3]);

// Filled pips of a track, 0..5: none at 0, at least one for any progress, all five
// only when the track is full (value >= need). 0 when need is 0.
uint8_t ppGachiTrackPips(uint8_t value, uint8_t need);

// A slot's count line: "3 BERRIES" / "10/10 FULL", "1 WAITING" / "5/5 FULL". full is
// set at the cap (drawn orange). Cut to the buffer.
void ppGachiSlotCount(char* buf, size_t cap, PpHomeCtl slot, uint8_t count, bool& full);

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
// A tall screen instead puts the picks in a triangle of big buttons (FIRE top left,
// WATER top right, GRASS centred under them) above the hint line, so every tap zone is
// at least 60 px each way; the zones split the screen's width between them.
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

// The plain text home screen (PokeGachi off) on a tall screen (state 18), drawn by
// pp_status_draw.cpp: the home screen's header row, the link word large, CAUGHT /
// FLED / SPUN with their counts, a divider, LAST and the newest event, the red
// condition row and the hint row. On 172 x 320 with a 6 px margin every number
// matches the design's board.
static constexpr uint8_t PP_STATUS_TALL_LINK_SIZE = 2;       // CONNECTED, NO PHONE, WAITING
static constexpr uint8_t PP_STATUS_TALL_LABEL_SIZE = 2;      // CAUGHT, FLED, SPUN
static constexpr uint8_t PP_STATUS_TALL_COUNT_SIZE = 3;      // up to 4 digits; 2 past that
static constexpr uint8_t PP_STATUS_TALL_CAPTION_SIZE = 1;    // LAST
static constexpr uint8_t PP_STATUS_TALL_EVENT_SIZE = 2;      // the newest event; 1 when it does not fit
static constexpr uint8_t PP_STATUS_TALL_CONDITION_SIZE = 2;  // OFF IN 4:59, BAG FULL?, BOX FULL, NO BALLS
static constexpr uint8_t PP_STATUS_TALL_HINT_SIZE = 1;
static constexpr uint8_t PP_STATUS_TALL_COUNTS = 3;

struct PpStatusTallLayout {
  PpRect header;                        // the home header row: identity, link word, battery
  PpRect band;                          // under the header: what ppStatusDrawLines redraws
  PpRect link;                          // the link word, large, centred
  PpRect label[PP_STATUS_TALL_COUNTS];  // CAUGHT, FLED, SPUN
  PpRect count[PP_STATUS_TALL_COUNTS];  // their counts, right-aligned
  PpRect divider;
  PpRect caption;                       // LAST
  PpRect event;                         // the newest event
  PpRect condition;                     // red, centred: the countdown, else a lasting condition
  PpRect hints;                         // A hint left, A+B hint right
};

bool ppStatusTallLayout(int16_t w, int16_t h, int16_t margin, PpStatusTallLayout& out);

// True and the layout when the screen is tall and the layout fits inside
// PP_GACHI_TALL_MARGIN; false means the CLUE's text screen.
bool ppStatusTallScreen(int16_t w, int16_t h, PpStatusTallLayout& out);
