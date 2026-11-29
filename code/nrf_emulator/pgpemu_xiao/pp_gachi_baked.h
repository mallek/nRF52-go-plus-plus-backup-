#pragma once

#include <stdint.h>

#include "pp_gachi_pack.h"

// The packs baked into this build, from the generated header made by tools/packs/build_packs.py
// (gitignored). Without that header there are no packs and the game stays off.
uint8_t ppGachiBakedCount();                    // 0 when the build has no generated pack header
PpPackSource ppGachiBakedSource(uint8_t index); // length 0 past the end
