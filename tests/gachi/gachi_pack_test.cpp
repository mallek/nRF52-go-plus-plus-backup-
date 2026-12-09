// Host tests for pp_gachi_pack. Run from tests/gachi (fixtures are ../packs/*.pgpk):
//   bash tests/run.sh gachipack

#include <cstdio>
#include <cstring>

#include "pack_file.h"
#include "pp_gachi_pack.h"

static int failures = 0;

#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) {                                                     \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);      \
      ++failures;                                                      \
    }                                                                  \
  } while (0)

static PpPackSource load(uint8_t slot, const char* name) {
  char path[64];
  std::snprintf(path, sizeof(path), "../packs/%s.pgpk", name);
  return testPackSource(slot, path);
}

static void testOpensStandin() {
  PpPack p;
  CHECK(ppPackOpen(load(0, "standin"), p) == PP_PACK_OK);
  CHECK(p.ok && strcmp(p.id, "standin") == 0 && strcmp(p.name, "SHAPES") == 0);
  CHECK(p.stageScale == 0);
  CHECK(p.creatureCount == 6 && p.lineCount == 3);
  PpCreature c;
  CHECK(ppPackCreatureAt(p, 1, c) && c.id == 2 && strcmp(c.name, "BLOB") == 0);
  CHECK(c.carePoints == 10 && c.evolvesTo == 3 && c.lineBase == 1 && c.stage == 2 && c.stages == 3 && c.starter && c.hasShiny);
  CHECK(ppPackCreatureById(p, 6, c) && c.stages == 1 && !c.starter && !c.hasShiny && c.evolvesTo == 0);
  CHECK(!ppPackCreatureById(p, 0, c) && !ppPackCreatureById(p, 7, c) && !ppPackCreatureAt(p, 6, c));
  PpPackLine l;
  CHECK(ppPackLineAt(p, 1, l) && l.baseId == 4 && l.finalId == 5 && l.starter);
  CHECK(ppPackLineAt(p, 2, l) && l.baseId == 6 && l.finalId == 6 && !l.starter && !ppPackLineAt(p, 3, l));
}

static bool within(const void* ptr, uint32_t length) {
  const uint8_t* b = (const uint8_t*)ptr;
  return b >= testPackBytes(0) && b < testPackBytes(0) + length;
}

static void testSprites() {
  PpPack p;
  PpPackSource src = load(0, "standin");
  CHECK(ppPackOpen(src, p) == PP_PACK_OK);
  PpGachiSprite n, s, nub;
  CHECK(ppPackSprite(p, 1, false, n) && n.dex == 1 && !n.shiny && n.palette != nullptr);
  CHECK(n.anim[PP_SANIM_IDLE].frames == 2 && n.anim[PP_SANIM_IDLE].ms[0] == 500 && n.anim[PP_SANIM_HOP].frames == 4);
  CHECK(ppPackSprite(p, 1, true, s) && s.shiny && s.palette != n.palette);
  CHECK(s.anim[PP_SANIM_IDLE].pixels == n.anim[PP_SANIM_IDLE].pixels);   // shares
  CHECK(ppPackSprite(p, 6, true, nub) && !nub.shiny);                    // no shiny art: the normal art
  CHECK(nub.anim[PP_SANIM_HOP].frames == 0 && nub.anim[PP_SANIM_HOP].pixels == nullptr && nub.anim[PP_SANIM_IDLE].frames == 2);
  CHECK(!ppPackSprite(p, 99, false, n));
  for (uint8_t id = 1; id <= 6; ++id) {
    for (int sh = 0; sh < 2; ++sh) {
      PpGachiSprite g;
      CHECK(ppPackSprite(p, id, sh != 0, g));
      CHECK(within(g.palette, src.length));
      for (int k = 0; k < PP_SANIM_COUNT; ++k) {
        if (g.anim[k].frames != 0) {
          CHECK(within(g.anim[k].ms, src.length) && within(g.anim[k].pixels, src.length));
        }
      }
    }
  }
}

static void testSourceWithoutViews() {
  PpPack p;
  CHECK(ppPackOpen(load(0, "standin"), p) == PP_PACK_OK);
  p.src.view = nullptr;
  PpGachiSprite s;
  CHECK(!ppPackSprite(p, 1, false, s));
  PpCreature c;
  CHECK(ppPackCreatureById(p, 1, c));
}

static void testOddIdsAndLongLine() {
  PpPack p;
  CHECK(ppPackOpen(load(0, "odd"), p) == PP_PACK_OK);
  CHECK(p.creatureCount == 8 && p.lineCount == 3);
  CHECK(ppPackCreatureIndex(p, 255) == 4 && ppPackCreatureIndex(p, 3) == 6 && ppPackCreatureIndex(p, 4) == -1);
  PpCreature c;
  CHECK(ppPackCreatureById(p, 255, c) && c.stage == 5 && c.stages == 5 && c.lineBase == 200);
}

static void testLimit() {
  PpPack p;
  CHECK(ppPackOpen(load(0, "limit"), p) == PP_PACK_OK);
  CHECK(p.creatureCount == 255);
  PpCreature c;
  CHECK(ppPackCreatureAt(p, 254, c) && c.id == 255 && strcmp(c.name, "C255") == 0);
}

static void testTrioEveryLineIsAStarter() {
  PpPack p;
  CHECK(ppPackOpen(load(0, "trio"), p) == PP_PACK_OK);
  CHECK(p.lineCount == 3);
  CHECK(p.stageScale == 2);
  for (uint8_t i = 0; i < 3; ++i) {
    PpPackLine l;
    CHECK(ppPackLineAt(p, i, l) && l.starter);
  }
  PpCreature c;
  CHECK(ppPackCreatureById(p, 2, c) && c.starter);
}

static void testSolo() {
  PpPack p;
  CHECK(ppPackOpen(load(0, "solo"), p) == PP_PACK_OK);
  PpCreature c;
  CHECK(p.creatureCount == 1 && ppPackCreatureAt(p, 0, c) && c.carePoints == 99);
}

static void fixCrc(uint8_t* b, uint32_t len) {
  b[12] = b[13] = b[14] = b[15] = 0;
  uint32_t crc = ppPackCrc32(b, len, 0);
  b[12] = (uint8_t)crc; b[13] = (uint8_t)(crc >> 8); b[14] = (uint8_t)(crc >> 16); b[15] = (uint8_t)(crc >> 24);
}

static uint32_t crtrDirEntry(const uint8_t* b) {
  uint16_t n = (uint16_t)(b[36] | (b[37] << 8));
  for (uint16_t i = 0; i < n; ++i) {
    uint32_t e = 40 + 12u * i;
    if (memcmp(b + e, "CRTR", 4) == 0) {
      return e;
    }
  }
  return 0;
}

static void expectRefused(const PpPackSource& src, PpPackError want) {
  PpPack p;
  CHECK(ppPackOpen(src, p) == want);
  PpCreature c;
  PpGachiSprite s;
  CHECK(!p.ok && p.creatureCount == 0 && !ppPackCreatureAt(p, 0, c) && !ppPackSprite(p, 1, false, s));
  CHECK(p.id[0] == 0 && p.name[0] == 0);
}

static void testRefuses() {
  PpPackSource src = load(0, "standin");
  uint8_t* b = testPackBytes(0);
  uint32_t len = src.length;
  CHECK(len > 40);
  PpPackSource s = src;

  s.length = 39;
  expectRefused(s, PP_PACK_TOO_SHORT);

  b[0] = 'X';
  expectRefused(src, PP_PACK_BAD_MAGIC);

  src = load(0, "standin");
  b[4] = 2;
  fixCrc(b, len);
  expectRefused(src, PP_PACK_TOO_NEW);

  src = load(0, "standin");
  s = src;
  s.length = len - 1;
  expectRefused(s, PP_PACK_BAD_LENGTH);

  src = load(0, "standin");
  b[len - 1] ^= 0x01;
  expectRefused(src, PP_PACK_BAD_CHECKSUM);

  src = load(0, "standin");
  uint32_t e = crtrDirEntry(b);
  CHECK(e != 0);
  b[e + 4] = (uint8_t)(len + 4); b[e + 5] = (uint8_t)((len + 4) >> 8); b[e + 6] = 0; b[e + 7] = 0;
  fixCrc(b, len);
  expectRefused(src, PP_PACK_BAD_LAYOUT);

  src = load(0, "standin");
  e = crtrDirEntry(b);
  uint32_t crtrOff = (uint32_t)(b[e + 4] | (b[e + 5] << 8) | (b[e + 6] << 16));
  b[crtrOff] = 0; b[crtrOff + 1] = 0;
  fixCrc(b, len);
  expectRefused(src, PP_PACK_BAD_LAYOUT);

  PpPackSource none = testPackSource(1, "../packs/does_not_exist.pgpk");
  CHECK(none.length == 0);
  expectRefused(none, PP_PACK_TOO_SHORT);
}

static void put16(uint8_t* b, uint32_t at, uint32_t v) {
  b[at] = (uint8_t)v; b[at + 1] = (uint8_t)(v >> 8);
}

static void put32(uint8_t* b, uint32_t at, uint32_t v) {
  put16(b, at, v); put16(b, at + 2, v >> 16);
}

static uint32_t get16(const uint8_t* b, uint32_t at) {
  return (uint32_t)(b[at] | (b[at + 1] << 8));
}

static uint32_t get32(const uint8_t* b, uint32_t at) {
  return get16(b, at) | (get16(b, at + 2) << 16);
}

static uint32_t dirEntry(const uint8_t* b, const char* tag) {
  uint32_t n = get16(b, 36);
  for (uint32_t i = 0; i < n; ++i) {
    uint32_t e = 40 + 12u * i;
    if (memcmp(b + e, tag, 4) == 0) {
      return e;
    }
  }
  return 0;
}

// A fresh standin in slot 0 and the offsets the mutations aim at.
struct Fx {
  PpPackSource src;
  uint8_t* b;
  uint32_t len, crtr, sprt, rec0, anim0, creature0, line0;
  Fx() {
    src = load(0, "standin");
    b = testPackBytes(0);
    len = src.length;
    crtr = get32(b, dirEntry(b, "CRTR") + 4);
    sprt = get32(b, dirEntry(b, "SPRT") + 4);
    rec0 = sprt + 4;            // first sprite record
    anim0 = rec0 + 4;           // its Idle animation record: ms at +8, pixels at +12
    creature0 = crtr + 8;
    line0 = creature0 + get16(b, crtr) * get16(b, crtr + 2);
  }
  PpPackError openIt(PpPack& p) {
    fixCrc(b, len);
    return ppPackOpen(src, p);
  }
  void refuses(PpPackError want) {
    fixCrc(b, len);
    expectRefused(src, want);
  }
};

static void testRefusesBoundsAndFields() {
  { Fx f; put32(f.b, dirEntry(f.b, "SPRT") + 4, 0xFFFFFFF0u); put32(f.b, dirEntry(f.b, "SPRT") + 8, 0x20); f.refuses(PP_PACK_BAD_LAYOUT); }   // offset + length wraps
  { Fx f; put32(f.b, f.rec0, f.len); f.refuses(PP_PACK_BAD_LAYOUT); }               // palette outside
  { Fx f; put32(f.b, f.anim0 + 8, f.len); f.refuses(PP_PACK_BAD_LAYOUT); }          // frame times outside
  { Fx f; put32(f.b, f.anim0 + 12, f.len); f.refuses(PP_PACK_BAD_LAYOUT); }         // pixels outside
  { Fx f; put32(f.b, f.rec0, get32(f.b, f.rec0) + 2); f.refuses(PP_PACK_BAD_LAYOUT); }          // odd palette
  { Fx f; put32(f.b, f.anim0 + 8, get32(f.b, f.anim0 + 8) + 2); f.refuses(PP_PACK_BAD_LAYOUT); }   // odd frame times
  { Fx f; put32(f.b, f.anim0 + 12, get32(f.b, f.anim0 + 12) + 1); f.refuses(PP_PACK_BAD_LAYOUT); } // odd pixels
  { Fx f; put16(f.b, f.creature0 + 22, get16(f.b, f.sprt)); f.refuses(PP_PACK_BAD_LAYOUT); }       // sprite index == count
  { Fx f; put16(f.b, f.creature0, 0); f.refuses(PP_PACK_BAD_LAYOUT); }              // id 0
  { Fx f; put16(f.b, f.creature0, 1280); f.refuses(PP_PACK_BAD_LAYOUT); }            // id above the limit
  { Fx f; put16(f.b, f.creature0 + 4, 0); f.refuses(PP_PACK_BAD_LAYOUT); }          // line_base 0
  { Fx f; put16(f.b, f.line0, 0); f.refuses(PP_PACK_BAD_LAYOUT); }                  // line id 0
  { Fx f; put16(f.b, f.line0 + 2, 1280); f.refuses(PP_PACK_BAD_LAYOUT); }            // line id above the limit
  { Fx f; put16(f.b, f.crtr + 2, 20); f.refuses(PP_PACK_BAD_LAYOUT); }              // creature stride too small
  { Fx f; put16(f.b, f.crtr + 2, 0xFFFF); f.refuses(PP_PACK_BAD_LAYOUT); }          // count * stride overflows CRTR
  { Fx f; memcpy(f.b + dirEntry(f.b, "SPRT"), "SPRX", 4); f.refuses(PP_PACK_BAD_LAYOUT); }         // no SPRT
  { Fx f; PpPack p; put16(f.b, 6, 7); CHECK(f.openIt(p) == PP_PACK_OK && p.ok && p.creatureCount == 6); }   // minor is ignored
}

static void testRichArtNumbers() {
  // A pack can name where its creatures' rich art is on a card: a set and a number each.
  PpPack rich;
  CHECK(ppPackOpen(testPackSource(1, "../packs/rich.pgpk"), rich) == PP_PACK_OK);
  CHECK(std::strcmp(rich.richSet, "pmd") == 0);
  uint16_t n = 0;
  CHECK(ppPackRichArt(rich, 1, n) && n == 25);
  CHECK(ppPackRichArt(rich, 3, n) && n == 1007);
  CHECK(!ppPackRichArt(rich, 2, n));       // this one has none
  CHECK(!ppPackRichArt(rich, 0, n));
  // A pack without the section plays as ever, with no rich art.
  PpPack plain;
  CHECK(ppPackOpen(testPackSource(1, "../packs/trio.pgpk"), plain) == PP_PACK_OK);
  CHECK(plain.richSet[0] == 0);
  CHECK(!ppPackRichArt(plain, 1, n));
  PpPack cleared;
  ppPackClear(cleared);
  CHECK(!ppPackRichArt(cleared, 1, n));
}

static void testClearedPackIsSafe() {
  PpPack p;
  ppPackClear(p);
  PpCreature c;
  PpPackLine l;
  PpGachiSprite s;
  CHECK(!p.ok && p.id[0] == 0 && p.name[0] == 0 && p.stageScale == 0);
  CHECK(!ppPackCreatureAt(p, 0, c) && !ppPackCreatureById(p, 1, c) && ppPackCreatureIndex(p, 1) == -1);
  CHECK(!ppPackLineAt(p, 0, l) && !ppPackSprite(p, 1, false, s));
}

static void testCrcMatchesZlib() {
  CHECK(ppPackCrc32((const uint8_t*)"123456789", 9, 0) == 0xCBF43926u);
  uint32_t part = ppPackCrc32((const uint8_t*)"12345", 5, 0);
  CHECK(ppPackCrc32((const uint8_t*)"6789", 4, part) == 0xCBF43926u);
}

// A roster pack: creatures with ids above 255, no pictures of its own, one creature with
// two next forms. 300 ALPHA -> 301 BETA -> 302 GAMMA, 310 FORK -> 311 LEFT or 312 RIGHT, 320 SOLO.
static void refixCrc(uint8_t* bytes, uint32_t length) {
  bytes[12] = bytes[13] = bytes[14] = bytes[15] = 0;
  uint32_t crc = ppPackCrc32(bytes, length, 0);
  bytes[12] = (uint8_t)crc;
  bytes[13] = (uint8_t)(crc >> 8);
  bytes[14] = (uint8_t)(crc >> 16);
  bytes[15] = (uint8_t)(crc >> 24);
}

static void testRoster() {
  PpPack p;
  PpPackSource src = load(2, "roster");
  CHECK(ppPackOpen(src, p) == PP_PACK_OK);
  CHECK(ppPackIsRoster(p));
  CHECK(p.creatureCount == 7 && p.lineCount == 3 && p.spriteCount == 0);
  PpCreature c;
  CHECK(ppPackCreatureById(p, 301, c) && c.id == 301 && c.evolvesTo == 302 && c.lineBase == 300);
  CHECK(c.stage == 2 && c.stages == 3 && !c.hasShiny);
  CHECK(ppPackCreatureIndex(p, 320) == 6 && ppPackCreatureIndex(p, 44) == -1);   // 44 is 300 & 0xFF
  CHECK(ppPackCreatureById(p, 300, c) && c.hasShiny && ppPackCreatureById(p, 320, c) && c.hasShiny);
  CHECK(ppPackCreatureById(p, 312, c) && c.lineBase == 310 && c.stage == 2 && c.stages == 2 && !c.hasShiny);
  PpPackLine l;
  CHECK(ppPackLineAt(p, 1, l) && l.baseId == 310 && l.finalId == 311);
  // Next forms.
  CHECK(ppPackBranchCount(p, 300) == 1 && ppPackBranchAt(p, 300, 0) == 301 && ppPackBranchAt(p, 300, 1) == 0);
  CHECK(ppPackBranchCount(p, 310) == 2 && ppPackBranchAt(p, 310, 0) == 311 && ppPackBranchAt(p, 310, 1) == 312);
  CHECK(ppPackBranchAt(p, 310, 2) == 0);
  CHECK(ppPackBranchCount(p, 302) == 0 && ppPackBranchAt(p, 302, 0) == 0);
  CHECK(ppPackBranchCount(p, 999) == 0 && ppPackBranchCount(p, 0) == 0);
  // No pictures, and the art numbers on the card.
  PpGachiSprite s;
  CHECK(!ppPackSprite(p, 300, false, s) && !ppPackSprite(p, 300, true, s));
  uint16_t n = 0;
  CHECK(std::strcmp(p.richSet, "pmd") == 0 && ppPackRichArt(p, 311, n) && n == 311);

  // A pack with pictures is not a roster, and its plain links are its branches.
  PpPack trio;
  CHECK(ppPackOpen(load(3, "trio"), trio) == PP_PACK_OK);
  CHECK(!ppPackIsRoster(trio));
  PpCreature t;
  CHECK(ppPackCreatureAt(trio, 0, t));
  CHECK(ppPackBranchCount(trio, t.id) == (t.evolvesTo != 0 ? 1 : 0) && ppPackBranchAt(trio, t.id, 0) == t.evolvesTo);
  PpPack cleared;
  ppPackClear(cleared);
  CHECK(!ppPackIsRoster(cleared) && ppPackBranchCount(cleared, 300) == 0);

  // A branch row that names a creature the pack lacks: refused.
  uint8_t* bytes = testPackBytes(2);
  uint32_t secCount = (uint32_t)(bytes[36] | (bytes[37] << 8));
  uint32_t brch = 0;
  for (uint32_t i = 0; i < secCount; ++i) {
    const uint8_t* e = bytes + 40 + 12 * i;
    if (e[0] == 'B' && e[1] == 'R' && e[2] == 'C' && e[3] == 'H') {
      brch = (uint32_t)e[4] | ((uint32_t)e[5] << 8) | ((uint32_t)e[6] << 16) | ((uint32_t)e[7] << 24);
    }
  }
  CHECK(brch != 0);
  bytes[brch + 4 + 2] = 0xE7;   // first row's target: 999
  bytes[brch + 4 + 3] = 0x03;
  refixCrc(bytes, src.length);
  CHECK(ppPackOpen(src, p) == PP_PACK_BAD_LAYOUT && !p.ok);

  // A newer minor version still opens; a newer major does not.
  src = load(2, "roster");
  bytes[6] = 2;
  refixCrc(bytes, src.length);
  CHECK(ppPackOpen(src, p) == PP_PACK_OK);
  bytes[4] = 2;
  refixCrc(bytes, src.length);
  CHECK(ppPackOpen(src, p) == PP_PACK_TOO_NEW);

  // A creature with a picture index in a pack that has no pictures: refused.
  src = load(2, "roster");
  uint32_t crtr = 0;
  for (uint32_t i = 0; i < secCount; ++i) {
    const uint8_t* e = bytes + 40 + 12 * i;
    if (e[0] == 'C' && e[1] == 'R' && e[2] == 'T' && e[3] == 'R') {
      crtr = (uint32_t)e[4] | ((uint32_t)e[5] << 8) | ((uint32_t)e[6] << 16) | ((uint32_t)e[7] << 24);
    }
  }
  bytes[crtr + 8 + 22] = 0;
  bytes[crtr + 8 + 23] = 0;
  refixCrc(bytes, src.length);
  CHECK(ppPackOpen(src, p) == PP_PACK_BAD_LAYOUT);
}

int main() {
  testRoster();
  testRichArtNumbers();
  testOpensStandin();
  testSprites();
  testSourceWithoutViews();
  testOddIdsAndLongLine();
  testLimit();
  testTrioEveryLineIsAStarter();
  testSolo();
  testRefuses();
  testRefusesBoundsAndFields();
  testClearedPackIsSafe();
  testCrcMatchesZlib();
  if (failures == 0) {
    std::printf("gachi_pack_test: all passed\n");
  }
  return failures == 0 ? 0 : 1;
}
