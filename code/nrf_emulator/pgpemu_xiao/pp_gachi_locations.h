#pragma once

#include <stdint.h>

#include "pp_board.h"

// The ten places the pet can live on the 1.47 screen (tall layout only; the CLUE keeps
// its four play scenes). Each is a list of flat layers, back to front, on the 156 x 149
// scene, with a day and a night colour per layer. Play moves the pet to another one and
// the game saves which (PpGachiState::location, the same index).

enum PpLocation : uint8_t {
  PP_LOC_MEADOW,
  PP_LOC_FOREST,
  PP_LOC_BEACH,
  PP_LOC_CAMP,
  PP_LOC_POND,
  PP_LOC_SNOW,
  PP_LOC_DESERT,
  PP_LOC_CAVE,
  PP_LOC_CLOUDS,
  PP_LOC_MOON,
  PP_LOC_COUNT
};

// Scene size the layer tables are written for. The tall stage is exactly this size.
static constexpr int16_t PP_LOC_W = 156;
static constexpr int16_t PP_LOC_H = 149;

// Upper-case 7-bit ASCII name, at most 6 characters ("MEADOW", "BEACH"). Out of range
// gives the meadow's.
const char* ppLocationName(uint8_t loc);
// What the pet chases there, as a card caption: "CHASING A BALL". At most 20 characters.
const char* ppLocationChaseText(uint8_t loc);

#if PP_HAS_DISPLAY

#include <Adafruit_GFX.h>

// Every layer of `loc` into the 156 x 149 area at the gfx origin, in the day or the
// night palette. At night a lighter moonlit band is drawn over the ground under the
// walk area, so a dark pet still reads. Out of range draws the meadow.
void ppLocationDraw(Adafruit_GFX& gfx, uint8_t loc, bool night);
// The colour of the pet's shadow ellipse on this location's ground.
uint16_t ppLocationShadow(uint8_t loc, bool night);
// The chase toy of `loc`, about 17 x 15, centred on (cx, cy). `beat` flips between its
// two looks (wings up and down, a flicker), so it moves while it is chased.
void ppLocationDrawToy(Adafruit_GFX& gfx, uint8_t loc, int16_t cx, int16_t cy, bool beat);
// The name pill at the top left of the scene (scene 4,4): a black pill, 12 tall,
// 6 x letters + 6 wide, stepped corners, the name in white at size 1.
void ppLocationDrawPill(Adafruit_GFX& gfx, uint8_t loc);

#endif  // PP_HAS_DISPLAY
