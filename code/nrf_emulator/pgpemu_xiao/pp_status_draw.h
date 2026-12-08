#pragma once

#include <stdint.h>

#include "pp_battery_logic.h"
#include "pp_board.h"
#include "pp_gachi_layout.h"
#include "pp_menu_draw.h"

#if PP_HAS_DISPLAY

#include <Adafruit_GFX.h>

// The plain text home screen (PokeGachi off), the reset-hold bar and the
// SWITCHING TO screen. No state, no buttons, no board #ifs: the width and height
// come in as arguments. At 240x240 the pixels are what the old inline code in
// pp_display.cpp drew. The colors come from PpMenuColors, plus the link state
// colors defined in the unit (green and red, the ST77XX values).
// A tall screen (ppStatusTallScreen) gets the PpStatusTallLayout of pp_gachi_layout.h
// (state 18): the home header row, big counts, the LAST event and a red condition row.
// Its frame is ppStatusDrawTallFrame; the other calls serve both screens.

enum PpStatusLink : uint8_t { PP_STATUS_WAITING = 0, PP_STATUS_CONNECTED = 1, PP_STATUS_DISCONNECTED = 2 };

// The band ppStatusDrawLines owns on a w x h screen: its top row and its height
// (it spans the whole width). The reset bar covers the same band, and the caller
// presents it after a draw. The only place the band's rows are set.
int16_t ppStatusLinesTop(int16_t w, int16_t h);
int16_t ppStatusLinesHeight(int16_t w, int16_t h);

// Clears the screen and draws the header line, the identity name and the hints.
// header is the whole top line, for example "PGP+ CLONE  1/3". battery, when given,
// puts the battery icon at the right of the header line on a tall screen; the
// CLUE's layout has no icon and ignores it.
void ppStatusDrawFrame(Adafruit_GFX& g, int16_t w, int16_t h, const char* header, const char* name,
                       const PpMenuColors& c, const PpBatteryView* battery = nullptr);

// The tall frame: clears the screen and draws the header row (identity such as
// "TRAVIS 1/3", the link word in its colour, the battery) and the hints. The link
// word sits in the header, so a link change redraws the frame.
void ppStatusDrawTallFrame(Adafruit_GFX& g, int16_t w, int16_t h, const char* identity, const char* linkWord,
                           uint16_t linkColor, const PpBatteryView* battery, const PpMenuColors& c);

// Redraws the band under the name: link word, the sleep countdown when
// countdown is true (secs left), the counters and the last event line.
// condition (tall only): the red row when there is no countdown, nullptr or "" for none.
void ppStatusDrawLines(Adafruit_GFX& g, int16_t w, int16_t h, int link, bool countdown, uint32_t secs,
                       uint16_t caught, uint16_t fled, uint16_t spun, const char* lastEvent,
                       uint16_t lastEventColor, const PpMenuColors& c, const char* condition = nullptr);

// "sleep in MM:SS" line under the link word. Fixed width, so it overwrites itself.
void ppStatusDrawCountdown(Adafruit_GFX& g, int16_t w, int16_t h, uint32_t secs, const PpMenuColors& c);

// The reset-hold bar. top and bandH are the band it covers (the status lines
// band, or the band under the pet sprite). first clears the band and draws the
// box; every call fills the bar to heldMs of resetHoldMs.
void ppStatusDrawResetHold(Adafruit_GFX& g, int16_t w, int16_t h, int16_t top, int16_t bandH, uint32_t heldMs,
                           uint32_t resetHoldMs, bool first, const PpMenuColors& c);

// The tall screen's boot screen: PGP+ CLONE and the firmware version, centred.
void ppStatusDrawBoot(Adafruit_GFX& g, int16_t w, int16_t h, const char* version, const PpMenuColors& c);

// The screen shown just before the identity switch reboots.
void ppStatusDrawSwitching(Adafruit_GFX& g, int16_t w, int16_t h, const char* name, const PpMenuColors& c);

#endif  // PP_HAS_DISPLAY
