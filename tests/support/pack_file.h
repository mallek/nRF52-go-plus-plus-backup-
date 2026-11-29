#pragma once
// Host test support: loads .pgpk files into static memory. Not part of the firmware.

#include <stdint.h>

#include "pp_gachi_pack.h"

// Loads a pack file into one of six static 64 KB slots (slot 0..5) and returns a memory source over it.
// length is 0 when the file is missing or too big. The slot's bytes may be changed through testPackBytes.
PpPackSource testPackSource(uint8_t slot, const char* path);
uint8_t* testPackBytes(uint8_t slot);

// Host stand-in for pp_gachi_baked: host programs that need the baked packs link this file and not
// pp_gachi_baked.cpp. testBakedSet loads up to four files into slots 0..3 (a missing file leaves the
// slot with length 0); pass count 0 for a build with no packs.
void testBakedSet(const char* const* paths, uint8_t count);
