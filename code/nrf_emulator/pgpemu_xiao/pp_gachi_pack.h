#pragma once
// The pack reader: the only code that knows the .pgpk byte layout (format 1.0).
// Pure: no Arduino, no allocation. Records and header fields are assembled from bytes, so
// they are endian and alignment safe. The sprite views are different: they reinterpret file
// bytes as uint16_t*, which assumes a little-endian host and a source whose view gives
// 4-byte aligned bytes (the memory source does for a 4-aligned block; open refuses packs
// whose blocks are not on a 4-byte boundary).

#include <stdint.h>

#include "pp_gachi_stage.h"   // PpStageAnim, PP_SANIM_COUNT

static constexpr uint8_t PP_PACK_ID_MAX = 8;
static constexpr uint8_t PP_PACK_NAME_MAX = 10;
static constexpr uint8_t PP_CREATURE_NAME_MAX = 10;

// Where a pack's bytes come from. Phase 4 has one kind: a block of memory.
// The reader checks every offset and length against `length` before it calls either function.
struct PpPackSource {
  bool (*read)(void* ctx, uint32_t offset, void* out, uint32_t len);       // false when out of range
  const uint8_t* (*view)(void* ctx, uint32_t offset, uint32_t len);        // bytes in place; nullptr when out of range or not possible
  void* ctx;
  uint32_t length;
};
PpPackSource ppPackMemorySource(const uint8_t* bytes, uint32_t length);    // bytes must be 4-byte aligned

struct PpGachiAnim {
  uint8_t w, h;          // one frame, cropped
  uint8_t frames;        // 0 = this species has no such animation
  int8_t originX;        // columns from the crop's left edge to the frame's horizontal centre
  uint8_t baseline;      // rows from the crop's top to the ground line (the lowest drawn row across all frames, plus one)
  const uint16_t* ms;    // `frames` entries
  const uint8_t* pixels; // frames one after another; each frame h rows of 4 bits per pixel, high nibble first, rows padded to a byte
};

// A creature's id within its pack: 1..PP_CREATURE_ID_MAX, 0 for none.
typedef uint16_t PpCreatureId;
static constexpr PpCreatureId PP_CREATURE_ID_MAX = 1279;

struct PpGachiSprite {
  PpCreatureId dex;
  bool shiny;
  const uint16_t* palette;            // 16 RGB565 entries; entry 0 is transparent
  PpGachiAnim anim[PP_SANIM_COUNT];
};

enum PpPackError : uint8_t {
  PP_PACK_OK, PP_PACK_TOO_SHORT, PP_PACK_BAD_MAGIC, PP_PACK_TOO_NEW, PP_PACK_BAD_LENGTH,
  PP_PACK_BAD_CHECKSUM, PP_PACK_BAD_LAYOUT
};

struct PpPack {                    // an opened pack; small, copied by value
  bool ok;                         // false: every lookup below fails safely
  PpPackSource src;
  char id[PP_PACK_ID_MAX + 1];
  char name[PP_PACK_NAME_MAX + 1];
  uint8_t stageScale;              // whole-number stage scale for every creature; 0 = fit each to the stage
  uint16_t creatureCount;          // 1..PP_CREATURE_ID_MAX when ok
  uint16_t lineCount;
  uint32_t creaturesAt; uint16_t creatureStride;
  uint32_t linesAt;     uint16_t lineStride;
  uint32_t spritesAt;   uint16_t spriteStride; uint16_t spriteCount;
  // Optional: where the creatures' rich art is found on a card (pp_gachi_art.h).
  char richSet[PP_PACK_ID_MAX + 1];  // "" when the pack names none
  uint32_t richAt; uint16_t richCount;
  // Optional: the next forms of creatures that have more than one (rows of from, to).
  uint32_t branchAt; uint16_t branchCount;
};

struct PpCreature {
  PpCreatureId id;                 // 1..PP_CREATURE_ID_MAX
  char name[PP_CREATURE_NAME_MAX + 1];
  uint8_t carePoints;
  PpCreatureId evolvesTo;          // 0 = final form; the first of its next forms when it has several
  PpCreatureId lineBase;
  uint8_t stage, stages;           // stage is 1-based
  bool starter;                    // its line can be a first pet
  bool hasShiny;
};

struct PpPackLine { PpCreatureId baseId; PpCreatureId finalId; bool starter; };

void ppPackClear(PpPack& out);                                             // ok = false, counts 0, empty strings
PpPackError ppPackOpen(const PpPackSource& src, PpPack& out);              // out is cleared on any error
bool ppPackCreatureAt(const PpPack& p, uint16_t index, PpCreature& out);   // table order; false past the end
// A roster: a pack with no pictures of its own. Its creatures are drawn only from rich art.
bool ppPackIsRoster(const PpPack& p);
// The forms a creature can evolve into: 0 for a final form, 1 for most, more for a branch.
uint8_t ppPackBranchCount(const PpPack& p, PpCreatureId id);
PpCreatureId ppPackBranchAt(const PpPack& p, PpCreatureId id, uint8_t n);   // 0 past the end
// The number of a creature's rich art in the pack's art set (p.richSet). False when the
// pack names no set or has no number for it.
bool ppPackRichArt(const PpPack& p, PpCreatureId creatureId, uint16_t& number);
bool ppPackCreatureById(const PpPack& p, PpCreatureId id, PpCreature& out);   // false for id 0 or unknown
int16_t ppPackCreatureIndex(const PpPack& p, PpCreatureId id);                // -1 when unknown
bool ppPackLineAt(const PpPack& p, uint16_t line, PpPackLine& out);
// The art of a creature. With shiny set and no shiny art, the normal art (out.shiny false).
// Pointers in `out` go into the source's bytes. False for an unknown creature, a roster, or a source that cannot give views.
bool ppPackSprite(const PpPack& p, PpCreatureId id, bool shiny, PpGachiSprite& out);
uint32_t ppPackCrc32(const uint8_t* bytes, uint32_t length, uint32_t crc); // IEEE; start with 0, chain for pieces
