#pragma once

#include <stddef.h>
#include <stdint.h>

#include "pp_gachi_logic.h"

// PokeGachi save record. Pure: no Arduino, no flash access, no allocation.
// Compiled into the sketch and also by the host tests in tests/gachi/.
//
// Record: [0] version, [1..2] payload length N (little-endian), N payload bytes,
// then 2 bytes of Fletcher-16 over every byte before them (low byte first).
// Payload of version 3, multi-byte values little-endian: pack id (8 bytes, zero padded),
// hasPet, petDex (2), petNext (2), petShiny, nutrition, happiness, experience,
// petBattlesWon (2), arrivalPending, berries, opponentCount, opponents (5 x 2),
// dexRaised (160), dexShiny (160), rng (4), sanctuaryCount, then sanctuaryCount records of
// dex (2), shiny, battlesWon (2), then location.
// The ids are creature ids of the pack named by the pack id.
//
// Version 2 is the same order with one-byte ids, no petNext and 32-byte Pokedex bitmaps.
// It is still read, and comes out as the same game; it is never written. Version 1
// records (one fixed roster, no pack id) are refused.
//
// To add a field: append it to the payload end. Older records keep loading and the
// new field takes its fresh default.
//
// Size with 32 sanctuary entries: 5 + 357 + 160 + 1 = 523 bytes, inside the max.

static constexpr uint8_t PP_GACHI_SAVE_VERSION = 3;
static constexpr uint8_t PP_GACHI_SAVE_VERSION_NARROW = 2;   // read only
static constexpr size_t PP_GACHI_SAVE_MAX = 560;
static constexpr size_t PP_GACHI_SAVE_ID_BYTES = 8;

// Bytes written, or 0 when cap is too small.
size_t ppGachiSaveWrite(const PpGachiState& st, const char* packId, uint8_t* out, size_t cap);

// Always leaves `out` usable. False, with `out` a fresh game seeded by freshSeed, when the
// record is too short, not version 2 or 3, damaged, or names another pack. A record that passes
// the checksum is made safe (caps, tracks). A pet, opponent or retired pet whose creature the
// pack no longer has is dropped; the rest of the game is kept. A dropped pet leaves hasPet
// false with tracks 0 and arrivalPending false. Pokedex bits for ids the pack lacks are cleared.
// versionRead, when given, gets the record's version on true and 0 on false.
bool ppGachiSaveRead(const uint8_t* in, size_t len, const PpPack& pack, PpGachiState& out, uint32_t freshSeed,
                     uint8_t* versionRead = nullptr);
