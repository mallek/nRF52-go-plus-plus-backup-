#pragma once

#include <stdint.h>

#include "pp_board.h"
#include "pp_menu_draw.h"

#if PP_HAS_DISPLAY

#include <Adafruit_GFX.h>

// The plain text home screen (PokeGachi off), the reset-hold bar and the
// SWITCHING TO screen. No state, no buttons, no board #ifs: the width and height
// come in as arguments. At 240x240 the pixels are what the old inline code in
// pp_display.cpp drew. The colors come from PpMenuColors, plus the link state
// colors defined in the unit (green and red, the ST77XX values).

enum PpStatusLink : uint8_t { PP_STATUS_WAITING = 0, PP_STATUS_CONNECTED = 1, PP_STATUS_DISCONNECTED = 2 };

// The band ppStatusDrawLines owns on a screen h tall: its top row and its height.
// The reset bar covers the same band, and the caller presents it after a draw.
// The only place the band's rows are set.
int16_t ppStatusLinesTop(int16_t h);
int16_t ppStatusLinesHeight(int16_t h);

// Clears the screen and draws the header line, the identity name and the hints.
// header is the whole top line, for example "PGP+ CLONE  1/3".
void ppStatusDrawFrame(Adafruit_GFX& g, int16_t w, int16_t h, const char* header, const char* name,
                       const PpMenuColors& c);

// Redraws the band under the name: link word, the sleep countdown when
// countdown is true (secs left), the counters and the last event line.
void ppStatusDrawLines(Adafruit_GFX& g, int16_t w, int16_t h, int link, bool countdown, uint32_t secs,
                       uint16_t caught, uint16_t fled, uint16_t spun, const char* lastEvent,
                       uint16_t lastEventColor, const PpMenuColors& c);

// "sleep in MM:SS" line under the link word. Fixed width, so it overwrites itself.
void ppStatusDrawCountdown(Adafruit_GFX& g, int16_t w, int16_t h, uint32_t secs, const PpMenuColors& c);

// The reset-hold bar. top and bandH are the band it covers (the status lines
// band, or the band under the pet sprite). first clears the band and draws the
// box; every call fills the bar to heldMs of resetHoldMs.
void ppStatusDrawResetHold(Adafruit_GFX& g, int16_t w, int16_t h, int16_t top, int16_t bandH, uint32_t heldMs,
                           uint32_t resetHoldMs, bool first, const PpMenuColors& c);

// The screen shown just before the identity switch reboots.
void ppStatusDrawSwitching(Adafruit_GFX& g, int16_t w, int16_t h, const char* name, const PpMenuColors& c);

#endif  // PP_HAS_DISPLAY
