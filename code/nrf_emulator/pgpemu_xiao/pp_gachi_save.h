#pragma once

#include <stddef.h>
#include <stdint.h>

#include "pp_gachi_logic.h"

// PokeGachi save record. Pure: no Arduino, no flash access, no allocation.
// Compiled into the sketch and also by the host tests in tests/gachi/.
//
// Record: [0] version, [1..2] payload length N (little-endian), N payload bytes,
// then 2 bytes of Fletcher-16 over every byte before them (low byte first).
// Payload, multi-byte values little-endian: pack id (8 bytes, zero padded), hasPet,
// petDex, petShiny, nutrition, happiness, experience, petBattlesWon (2), arrivalPending,
// berries, opponentCount, opponents (5), dexRaised (32), dexShiny (32), rng (4),
// sanctuaryCount, then sanctuaryCount records of dex, shiny, battlesWon (2), then location
// (appended; a record without it loads in the meadow).
// The ids are creature ids of the pack named by the pack id. Version 1 records (one
// fixed roster, no pack id) are refused.
//
// To add a field: append it to the payload end. Older records keep loading and the
// new field takes its fresh default.
//
// Size with 32 sanctuary entries: 5 + 93 + 128 + 1 = 227 bytes, inside the max.

static constexpr uint8_t PP_GACHI_SAVE_VERSION = 2;
static constexpr size_t PP_GACHI_SAVE_MAX = 320;
static constexpr size_t PP_GACHI_SAVE_ID_BYTES = 8;

// Bytes written, or 0 when cap is too small.
size_t ppGachiSaveWrite(const PpGachiState& st, const char* packId, uint8_t* out, size_t cap);

// Always leaves `out` usable. False, with `out` a fresh game seeded by freshSeed, when the
// record is too short, not version 2, damaged, or names another pack. A record that passes
// the checksum is made safe (caps, tracks). A pet, opponent or retired pet whose creature the
// pack no longer has is dropped; the rest of the game is kept. A dropped pet leaves hasPet
// false with tracks 0 and arrivalPending false. Pokedex bits for ids the pack lacks are cleared.
bool ppGachiSaveRead(const uint8_t* in, size_t len, const PpPack& pack, PpGachiState& out, uint32_t freshSeed);
