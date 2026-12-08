#pragma once

#include "pp_battery_logic.h"
#include "pp_board.h"
#include "pp_gachi_battle.h"
#include "pp_gachi_flow.h"
#include "pp_gachi_layout.h"
#include "pp_gachi_logic.h"
#include "pp_gachi_sprites.h"
#include "pp_gachi_text.h"
#include "pp_menu_draw.h"

#if PP_HAS_DISPLAY

#include <Adafruit_GFX.h>

// PokeGachi drawing: home face, result card and battle screen. No state, no
// buttons, no board #ifs: the layout comes from the width and height passed
// in, so the same code serves a 240x240 and a 172x320 screen. Text that does
// not fit is cut, never wrapped. All on-screen text is 7-bit ASCII.
// A tall screen (ppGachiLayoutIsTall) gets the home layout of pp_gachi_layout.h
// (frame v3: the stage control, FEED and FIGHT, the focus and the hints); any other
// size keeps the CLUE's home layout.

struct PpGachiHomeLines {
  const char* topLeft;         // identity, for example "TRAVIS 1/3"
  const char* topRight;        // link word, for example "CONNECTED"
  uint16_t topRightColor;
  const char* pantryOverride;  // nullptr = draw the berries and opponents counts; else this text (the countdown)
  const char* bottom;          // counters, or the last event text
  uint16_t bottomColor;
  // Tall layout only; the CLUE layout does not read these.
  PpBatteryView battery = {false, 0, false};   // the icon is drawn only when present
  uint8_t focus = PP_HOME_STAGE;               // a PpHomeCtl: the control drawn filled
  bool bottomIsCondition = false;              // bottom is a condition: drawn large when it fits
  bool feedFlash = false;                      // tall: the FEED count line inverts (a spin that did not fit)
};

// Home face without its stage: clears and draws the top line (the top bar on a tall
// screen), then the lines (or the "no pet yet" text). The stage rectangle (ppGachiStageRect) is left untouched for the
// caller, which draws the stage into it.
void ppGachiDrawHome(Adafruit_GFX& gfx, int16_t w, int16_t h, const PpGachiState& st, const PpGachiHomeLines& lines, const PpMenuColors& colors);
// Only the text area under the stage (name, tracks or READY, pantry, bottom; on a tall
// screen name, track rows, buttons, bottom line). Clears just that band.
void ppGachiDrawHomeLines(Adafruit_GFX& gfx, int16_t w, int16_t h, const PpGachiState& st, const PpGachiHomeLines& lines, const PpMenuColors& colors);
// Y of the band ppGachiDrawHomeLines owns (to the bottom edge), so the caller can draw
// the reset bar over it. On a tall screen the band starts under the stage.
int16_t ppGachiHomeLinesTop(int16_t w, int16_t h);
// Bottom of a card's sprite area band (the card text starts below it).
int16_t ppGachiCardBandBottom(int16_t w, int16_t h);
// Whole card: the sprite area (frame 0 of the card's animation), then the two lines.
void ppGachiDrawCard(Adafruit_GFX& gfx, int16_t w, int16_t h, const PpGachiCard& card, const PpMenuColors& colors);
// Only the sprite area of a card, for redrawing as its animation advances. Clears just that area.
// `frame` wraps at the animation's frame count; a missing animation plays Idle.
void ppGachiDrawCardSprite(Adafruit_GFX& gfx, int16_t w, int16_t h, const PpGachiCard& card, uint8_t frame, const PpMenuColors& colors);
void ppGachiDrawBattle(Adafruit_GFX& gfx, int16_t w, int16_t h, const PpGachiBattle& battle, bool roundShowing, uint8_t myDex, bool myShiny, const PpMenuColors& colors);
// Idle frame 0, its crop centred in a box at the largest whole-number scale that fits;
// a placeholder when there is no sprite.
void ppGachiDrawSprite(Adafruit_GFX& gfx, int16_t x, int16_t y, int16_t boxW, int16_t boxH, PpArtRole role, uint8_t dex, bool shiny, const PpMenuColors& colors);
// The battery icon, right-aligned and vertically centred in r: an outline with four
// segments by charge (red at one, a red outline at none), its nub, and a bolt to its
// left while charging. PP_GACHI_BATTERY_ICON_W x PP_GACHI_BATTERY_ICON_H at most.
void ppGachiDrawBatteryIcon(Adafruit_GFX& gfx, const PpRect& r, const PpBatteryView& b, const PpMenuColors& colors);

#endif  // PP_HAS_DISPLAY
