#pragma once
// Rich art: one file per creature (and one more for its shiny) holding many animations,
// each tagged with the roles it can play (PpAnimRole) and stored in one or eight facings.
// The pack builder writes these files; they live on the SD card and the active pet's file
// is copied to the on-board flash chip (pp_gachi_art_store.h).
//
// Pure: no Arduino, no allocation. Every byte comes through PpPackSource::read, so the
// source may be memory, a card file or the flash chip. Nothing here needs `view`.
//
// File layout (.pga, format 1.0), little-endian:
//    0  "PGAR"
//    4  u16 major, u16 minor
//    8  u32 length of the whole file
//   12  u32 CRC-32 (IEEE) of the file with these four bytes as zero
//   16  char packId[8], zero padded
//   24  u8 creature id, u8 shiny (0 or 1), u8 animation count, u8 zero
//   28  u32 zero
//   32  16 x u16 palette, RGB565; entry 0 is transparent
//   64  animation records, 32 bytes each:
//        0  char name[12], zero padded (for logs)
//       12  u8 facings (1 or 8), u8 frames, u8 w, u8 h
//       16  i8 originX, u8 baseline, u16 zero
//       20  u32 role mask (bit n = PpAnimRole n)
//       24  u32 offset of `frames` x u16 frame times in ms
//       28  u32 offset of the pixels: facing by facing, frame by frame, h rows of
//           4 bits a pixel, high nibble first, rows padded to a byte
// w, h, originX and baseline are one crop for every frame and facing of the animation,
// with the same meaning as in PpGachiAnim.

#include <stdint.h>

#include "pp_gachi_pack.h"    // PpPackSource, ppPackCrc32, PP_PACK_ID_MAX
#include "pp_gachi_stage.h"   // PpAnimRole

static constexpr uint8_t PP_ART_MAX_ANIMS = 48;
static constexpr uint8_t PP_ART_MAX_FRAMES = 32;
static constexpr uint8_t PP_ART_NAME_MAX = 12;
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
  char packId[PP_PACK_ID_MAX + 1];
  uint8_t creature;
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
  uint32_t roles;       // bit n = PpAnimRole n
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
// The frame times of animation `index` into out[0..frames). False when it does not fit `cap`.
bool ppArtReadTimes(const PpArt& art, uint8_t index, uint16_t* out, uint8_t cap);
// Every frame of one facing into `out`. A facing the animation does not have gives facing 0.
bool ppArtReadPixels(const PpArt& art, uint8_t index, uint8_t facing, uint8_t* out, uint32_t cap);

// How many animations can play a role.
uint8_t ppArtPoolSize(const PpArt& art, PpAnimRole role);
// One animation of a role's pool, picked with `rng` (xorshift state, never 0), never
// `last` when the pool has another. -1 when the pool is empty.
int16_t ppArtPick(const PpArt& art, PpAnimRole role, int16_t last, uint32_t& rng);
