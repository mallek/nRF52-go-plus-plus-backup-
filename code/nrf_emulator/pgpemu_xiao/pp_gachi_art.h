#pragma once
// Rich art: one file per creature (and one more for its shiny) holding its animations as
// they were drawn, by name, in one or eight facings. What each animation is for and how
// it is timed is decided here in the firmware (pp_gachi_roles.h), not in the file, so a
// card of files stays good while the game is tuned.
// The files live on the SD card under an art set's name and a number (for the PMD set,
// the species number). The active pet's file is copied to the on-board flash chip
// (pp_gachi_art_store.h).
//
// Pure: no Arduino, no allocation. Every byte comes through PpPackSource::read, so the
// source may be memory, a card file or the flash chip. Nothing here needs `view`.
//
// File layout (.pga, format 2.0), little-endian:
//    0  "PGAR"
//    4  u16 major, u16 minor
//    8  u32 length of the whole file
//   12  u32 CRC-32 (IEEE) of the file with these four bytes as zero
//   16  char set[8], zero padded (the art set, "pmd")
//   24  u16 number in the set, u8 shiny (0 or 1), u8 animation count
//   28  u32 zero
//   32  16 x u16 palette, RGB565; entry 0 is transparent
//   64  animation records, 32 bytes each:
//        0  char name[16], zero padded
//       16  u8 facings (1 or 8), u8 frames, u8 w, u8 h
//       20  i8 originX, u8 baseline, u16 zero
//       24  u32 offset of `frames` x u16 frame times in ms, as the art has them, then
//           facings x frames x u8: the empty rows under each frame (how far it is
//           lowered to stand on the ground)
//       28  u32 offset of the pixels: facing by facing, frame by frame, h rows of
//           4 bits a pixel, high nibble first, rows padded to a byte
// w, h, originX and baseline are one crop for every frame and facing of the animation,
// with the same meaning as in PpGachiAnim.

#include <stdint.h>

#include "pp_gachi_pack.h"    // PpPackSource, ppPackCrc32, PP_PACK_ID_MAX
#include "pp_gachi_stage.h"   // PpAnimRole

static constexpr uint8_t PP_ART_MAX_ANIMS = 48;
static constexpr uint8_t PP_ART_MAX_FRAMES = 32;
static constexpr uint8_t PP_ART_NAME_MAX = 16;
static constexpr uint8_t PP_ART_SET_MAX = 8;
static constexpr uint32_t PP_ART_HEADER_SIZE = 64;
static constexpr uint32_t PP_ART_ANIM_REC = 32;
// The largest file the store takes: half the 2 MB chip.
static constexpr uint32_t PP_ART_MAX_FILE = 1024UL * 1024UL;

enum PpArtError : uint8_t {
  PP_ART_OK, PP_ART_TOO_SHORT, PP_ART_BAD_MAGIC, PP_ART_TOO_NEW, PP_ART_BAD_LENGTH,
  PP_ART_BAD_CHECKSUM, PP_ART_BAD_LAYOUT, PP_ART_READ_FAILED
};

// Who a file is for and how to tell two copies apart, read from its first 32 bytes.
struct PpArtId {
  char set[PP_ART_SET_MAX + 1];
  uint16_t number;
  bool shiny;
  uint32_t length;
  uint32_t crc;
};

struct PpArtAnim {
  char name[PP_ART_NAME_MAX + 1];
  uint8_t facings;      // 1 or 8
  uint8_t frames;       // 1..PP_ART_MAX_FRAMES
  uint8_t w, h;
  int8_t originX;
  uint8_t baseline;
  uint32_t roles;       // bit n = PpAnimRole n, from the rules (pp_gachi_roles.h)
  uint16_t holdMs;      // from the rules
  uint8_t flags;        // PP_ANIM_* from the rules
  uint32_t msAt;
  uint32_t pixAt;
};

struct PpArt {
  bool ok;              // false: every lookup below fails safely
  PpPackSource src;
  PpArtId id;
  uint8_t animCount;
  uint16_t palette[16];
  PpArtAnim anim[PP_ART_MAX_ANIMS];
};

void ppArtClear(PpArt& out);
// Reads and checks the first 32 bytes only. src.length may be larger than the file (a
// flash chip); it may not be smaller.
PpArtError ppArtReadId(const PpPackSource& src, PpArtId& out);
bool ppArtSameId(const PpArtId& a, const PpArtId& b);
// The whole table: id, palette and animation records, each checked to lie inside the
// file. The checksum is not checked here (ppArtChecksum does that, in pieces).
PpArtError ppArtOpen(const PpPackSource& src, PpArt& out);   // out is cleared on any error

// The checksum of a file, a piece at a time, so a slow source never holds the loop.
struct PpArtCrc {
  uint32_t length;
  uint32_t pos;
  uint32_t crc;
};
void ppArtCrcBegin(PpArtCrc& c, uint32_t length);
// Takes up to `budget` more bytes. False when a read fails. Done when c.pos == c.length.
bool ppArtCrcStep(PpArtCrc& c, const PpPackSource& src, uint32_t budget);

uint32_t ppArtFrameBytes(const PpArtAnim& a);     // one frame
uint32_t ppArtFacingBytes(const PpArtAnim& a);    // every frame of one facing
// Takes every animation that reaches further from the pet's centre than `maxReach` art
// pixels out of all roles (it would not fit the scene at the pack's scale).
void ppArtLimitReach(PpArt& art, uint8_t maxReach);
// The frame times of animation `index` as the stage plays them (the art's, slowed and held
// as its rule says) into out[0..frames). False when it does not fit `cap`.
bool ppArtReadTimes(const PpArt& art, uint8_t index, uint16_t* out, uint8_t cap);
// How many art rows each frame of one facing is lowered to stand on the ground, into
// out[0..frames): zeros for an animation that is not grounded.
bool ppArtReadLift(const PpArt& art, uint8_t index, uint8_t facing, uint8_t* out, uint8_t cap);
// Every frame of one facing into `out`. A facing the animation does not have gives facing 0.
bool ppArtReadPixels(const PpArt& art, uint8_t index, uint8_t facing, uint8_t* out, uint32_t cap);

// How many animations can play a role.
uint8_t ppArtPoolSize(const PpArt& art, PpAnimRole role);
// One animation of a role's pool, picked with `rng` (xorshift state, never 0), never
// `last` when the pool has another. -1 when the pool is empty.
int16_t ppArtPick(const PpArt& art, PpAnimRole role, int16_t last, uint32_t& rng);
