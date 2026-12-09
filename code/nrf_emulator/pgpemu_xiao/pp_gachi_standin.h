#pragma once
// The picture of a creature that has none: a pack may be a roster, with names and lines but
// no pictures, drawn only from the art on a card. Until that art is on the chip, and for a
// creature that is not the pet, every creature of a roster is drawn as this egg.
//
// Pure: no Arduino, no allocation.

#include "pp_gachi_pack.h"

// Idle only, two frames. The stage falls back to Idle for every other animation.
const PpGachiSprite* ppGachiStandin();
