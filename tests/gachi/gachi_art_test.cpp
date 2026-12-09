// Host tests for the rich art: the file reader (pp_gachi_art), the per-role chooser
// (pp_gachi_rich) and the card-to-chip copy (pp_gachi_art_store).
// All host tests: bash tests/run.sh

#include <map>
#include <cstdio>
#include <initializer_list>
#include <cstring>
#include <vector>

#include "pp_gachi_art.h"
#include "pp_gachi_art_store.h"
#include "pp_gachi_rich.h"

static int failures = 0;

#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) {                                                     \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);      \
      ++failures;                                                      \
    }                                                                  \
  } while (0)

// ---- a file writer, as the pack builder writes them ---------------------------------

struct TestAnim {
  const char* name;
  uint8_t facings, frames, w, h;
  int8_t originX;
  uint8_t baseline;
};

static void put16(std::vector<uint8_t>& b, size_t at, uint16_t v) {
  b[at] = (uint8_t)v;
  b[at + 1] = (uint8_t)(v >> 8);
}

static void put32(std::vector<uint8_t>& b, size_t at, uint32_t v) {
  for (int i = 0; i < 4; ++i) {
    b[at + i] = (uint8_t)(v >> (8 * i));
  }
}

// Frame times are 100 + 10 * frame + animation index; the rows under frame n of facing f
// are f + n; every pixel byte of animation a, facing f, frame n is (a * 16 + f) ^ n, so a
// test can tell what it was handed.
static std::vector<uint8_t> makeArt(const char* set, uint16_t number, bool shiny,
                                    const std::vector<TestAnim>& anims) {
  std::vector<uint8_t> b(PP_ART_HEADER_SIZE + PP_ART_ANIM_REC * anims.size(), 0);
  std::memcpy(b.data(), "PGAR", 4);
  put16(b, 4, 2);
  std::strncpy((char*)b.data() + 16, set, 8);
  put16(b, 24, number);
  b[26] = shiny ? 1 : 0;
  b[27] = (uint8_t)anims.size();
  for (int i = 0; i < 16; ++i) {
    put16(b, 32 + 2 * i, (uint16_t)(0x1000 + i));
  }
  for (size_t a = 0; a < anims.size(); ++a) {
    const TestAnim& t = anims[a];
    size_t rec = PP_ART_HEADER_SIZE + PP_ART_ANIM_REC * a;
    std::strncpy((char*)b.data() + rec, t.name, PP_ART_NAME_MAX);
    b[rec + 16] = t.facings;
    b[rec + 17] = t.frames;
    b[rec + 18] = t.w;
    b[rec + 19] = t.h;
    b[rec + 20] = (uint8_t)t.originX;
    b[rec + 21] = t.baseline;
    put32(b, rec + 24, (uint32_t)b.size());
    for (uint8_t f = 0; f < t.frames; ++f) {
      b.push_back(0);
      b.push_back(0);
      put16(b, b.size() - 2, (uint16_t)(100 + 10 * f + a));
    }
    for (uint8_t facing = 0; facing < t.facings; ++facing) {
      for (uint8_t f = 0; f < t.frames; ++f) {
        b.push_back((uint8_t)(facing + f));
      }
    }
    put32(b, rec + 28, (uint32_t)b.size());
    uint32_t frameBytes = (uint32_t)t.h * ((t.w + 1u) / 2u);
    for (uint8_t facing = 0; facing < t.facings; ++facing) {
      for (uint8_t f = 0; f < t.frames; ++f) {
        for (uint32_t i = 0; i < frameBytes; ++i) {
          b.push_back((uint8_t)((a * 16 + facing) ^ f));
        }
      }
    }
  }
  put32(b, 8, (uint32_t)b.size());
  put32(b, 12, ppPackCrc32(b.data(), (uint32_t)b.size(), 0));
  return b;
}

// The roles come from the names (pp_gachi_roles.cpp): Hop is JUMP, PLAY and HAPPY; Nod and
// Pose are FIDGET and HAPPY; Nod stands in for EAT.
static std::vector<TestAnim> sampleAnims() {
  return {
    {"Idle", 8, 3, 20, 26, 10, 26},
    {"Walk", 8, 4, 22, 28, 11, 28},
    {"Hop", 1, 5, 20, 44, 10, 44},
    {"Nod", 1, 6, 20, 26, 10, 26},
    {"Pose", 1, 7, 24, 30, 12, 30},
    {"Sleep", 1, 2, 24, 16, 12, 16},
  };
}

// ---- the reader -----------------------------------------------------------------------

static void testOpen() {
  std::vector<uint8_t> file = makeArt("pmd", 425, true, sampleAnims());
  PpPackSource src = ppPackMemorySource(file.data(), (uint32_t)file.size());
  PpArtId id;
  CHECK(ppArtReadId(src, id) == PP_ART_OK);
  CHECK(std::strcmp(id.set, "pmd") == 0 && id.number == 425 && id.shiny);
  CHECK(id.length == file.size());

  PpArt art;
  CHECK(ppArtOpen(src, art) == PP_ART_OK);
  CHECK(art.ok && art.animCount == 6);
  CHECK(art.palette[3] == 0x1003);
  CHECK(std::strcmp(art.anim[1].name, "Walk") == 0);
  CHECK(art.anim[1].facings == 8 && art.anim[1].frames == 4 && art.anim[1].w == 22 && art.anim[1].baseline == 28);
  CHECK(ppArtFrameBytes(art.anim[1]) == 28u * 11u);
  CHECK(ppArtFacingBytes(art.anim[1]) == 28u * 11u * 4u);

  uint16_t ms[PP_ART_MAX_FRAMES];
  CHECK(ppArtReadTimes(art, 1, ms, PP_ART_MAX_FRAMES));
  CHECK(ms[0] == 101 && ms[3] == 131);
  CHECK(!ppArtReadTimes(art, 1, ms, 3));       // does not fit
  // Pose ends in a held pose: its last frame gets the rule's extra time.
  CHECK(ppArtReadTimes(art, 4, ms, PP_ART_MAX_FRAMES));
  CHECK(ms[0] == 104 && ms[6] == 164 + 900);
  // Idle is grounded: the rows under each frame of a facing. Hop is not: zeros.
  uint8_t lift[PP_ART_MAX_FRAMES];
  CHECK(ppArtReadLift(art, 0, 6, lift, PP_ART_MAX_FRAMES));
  CHECK(lift[0] == 6 && lift[2] == 8);
  CHECK(ppArtReadLift(art, 2, 0, lift, PP_ART_MAX_FRAMES));
  CHECK(lift[0] == 0 && lift[4] == 0);
  CHECK(!ppArtReadLift(art, 0, 0, lift, 2));
  CHECK(!ppArtReadTimes(art, 6, ms, PP_ART_MAX_FRAMES));

  std::vector<uint8_t> px(ppArtFacingBytes(art.anim[1]));
  CHECK(ppArtReadPixels(art, 1, 6, px.data(), (uint32_t)px.size()));
  CHECK(px[0] == ((1 * 16 + 6) ^ 0));
  CHECK(px[px.size() - 1] == ((1 * 16 + 6) ^ 3));
  // An animation with one facing gives it for any facing asked.
  std::vector<uint8_t> hop(ppArtFacingBytes(art.anim[2]));
  CHECK(ppArtReadPixels(art, 2, 6, hop.data(), (uint32_t)hop.size()));
  CHECK(hop[0] == ((2 * 16 + 0) ^ 0));
  CHECK(!ppArtReadPixels(art, 1, 0, px.data(), (uint32_t)px.size() - 1));

  // The checksum, in small pieces.
  PpArtCrc crc;
  ppArtCrcBegin(crc, id.length);
  int steps = 0;
  while (crc.pos < crc.length) {
    CHECK(ppArtCrcStep(crc, src, 100));
    ++steps;
  }
  CHECK(steps > 3);
  CHECK(crc.crc == id.crc);
}

static void testRefusals() {
  std::vector<uint8_t> good = makeArt("pmd", 425, false, sampleAnims());
  PpArt art;
  {
    std::vector<uint8_t> f = good;
    f[0] = 'X';
    CHECK(ppArtOpen(ppPackMemorySource(f.data(), (uint32_t)f.size()), art) == PP_ART_BAD_MAGIC);
    CHECK(!art.ok);
  }
  {
    std::vector<uint8_t> f = good;
    put16(f, 4, 3);
    CHECK(ppArtOpen(ppPackMemorySource(f.data(), (uint32_t)f.size()), art) == PP_ART_TOO_NEW);
  }
  {
    // The source is shorter than the file says.
    CHECK(ppArtOpen(ppPackMemorySource(good.data(), (uint32_t)good.size() - 1), art) == PP_ART_BAD_LENGTH);
  }
  {
    // A source longer than the file (a flash chip) is fine.
    std::vector<uint8_t> f = good;
    f.resize(f.size() + 500, 0xFF);
    CHECK(ppArtOpen(ppPackMemorySource(f.data(), (uint32_t)f.size()), art) == PP_ART_OK);
    CHECK(art.src.length == good.size());
  }
  {
    // Pixels that run past the end.
    std::vector<uint8_t> f = good;
    put32(f, PP_ART_HEADER_SIZE + 28, (uint32_t)f.size() - 4);
    CHECK(ppArtOpen(ppPackMemorySource(f.data(), (uint32_t)f.size()), art) == PP_ART_BAD_LAYOUT);
  }
  {
    std::vector<uint8_t> f = good;
    f[PP_ART_HEADER_SIZE + 16] = 3;   // three facings is not a thing
    CHECK(ppArtOpen(ppPackMemorySource(f.data(), (uint32_t)f.size()), art) == PP_ART_BAD_LAYOUT);
  }
  {
    // An erased chip.
    std::vector<uint8_t> f(4096, 0xFF);
    PpArtId id;
    CHECK(ppArtReadId(ppPackMemorySource(f.data(), (uint32_t)f.size()), id) == PP_ART_BAD_MAGIC);
  }
}

static void testPools() {
  std::vector<uint8_t> file = makeArt("pmd", 425, false, sampleAnims());
  PpArt art;
  CHECK(ppArtOpen(ppPackMemorySource(file.data(), (uint32_t)file.size()), art) == PP_ART_OK);
  CHECK(ppArtPoolSize(art, PP_ROLE_IDLE) == 1);
  CHECK(ppArtPoolSize(art, PP_ROLE_HAPPY) == 3);
  CHECK(ppArtPoolSize(art, PP_ROLE_FAINT) == 0);
  CHECK(ppArtPoolSize(art, PP_ROLE_FIDGET) == 2);
  CHECK(ppArtPoolSize(art, PP_ROLE_EAT) == 1);       // Nod stands in: there is no Eat
  CHECK(ppArtPoolSize(art, PP_ROLE_SAD) == 0);       // nothing offers
  {
    // With an Eat, Nod does not stand in.
    std::vector<TestAnim> more = sampleAnims();
    more.push_back({"Eat", 1, 4, 20, 26, 10, 26});
    more.push_back({"Mystery", 1, 2, 20, 26, 10, 26});   // a name the firmware has no rule for
    std::vector<uint8_t> f2 = makeArt("pmd", 425, false, more);
    PpArt art2;
    CHECK(ppArtOpen(ppPackMemorySource(f2.data(), (uint32_t)f2.size()), art2) == PP_ART_OK);
    CHECK(art2.animCount == 8 && art2.anim[7].roles == 0);
    CHECK(ppArtPoolSize(art2, PP_ROLE_EAT) == 1);
    CHECK((art2.anim[6].roles >> PP_ROLE_EAT) & 1u);
    CHECK(((art2.anim[3].roles >> PP_ROLE_EAT) & 1u) == 0);
    // An animation that reaches too far for the scene is out of every role.
    ppArtLimitReach(art2, 11);       // Pose reaches 12
    CHECK(art2.anim[4].roles == 0);
    CHECK(ppArtPoolSize(art2, PP_ROLE_HAPPY) == 2);
    CHECK(ppArtPoolSize(art2, PP_ROLE_IDLE) == 1);
  }
  uint32_t rng = 12345;
  CHECK(ppArtPick(art, PP_ROLE_FAINT, -1, rng) == -1);
  CHECK(ppArtPick(art, PP_ROLE_IDLE, -1, rng) == 0);
  CHECK(ppArtPick(art, PP_ROLE_IDLE, 0, rng) == 0);   // a pool of one repeats
  // Never the same one twice running, and every member turns up.
  int seen[6] = {0, 0, 0, 0, 0, 0};
  int16_t last = -1;
  for (int i = 0; i < 300; ++i) {
    int16_t got = ppArtPick(art, PP_ROLE_HAPPY, last, rng);
    CHECK(got == 2 || got == 3 || got == 4);
    CHECK(got != last);
    ++seen[got];
    last = got;
  }
  CHECK(seen[2] > 30 && seen[3] > 30 && seen[4] > 30);
}

// ---- the chooser ------------------------------------------------------------------------

static PpRich rich;   // 19 KB: not on the stack

// The streak ladder's roles are exact lists: a show-off or a big one is never an animation
// drawn from behind.
static void testLadderRoles() {
  std::vector<TestAnim> anims = {
    {"Idle", 8, 2, 20, 26, 10, 26}, {"Nod", 1, 2, 20, 26, 10, 26},    {"Pose", 1, 2, 20, 26, 10, 26},
    {"Rotate", 1, 2, 20, 26, 10, 26}, {"Dance", 1, 2, 20, 26, 10, 26}, {"Trip", 1, 2, 20, 26, 10, 26},
    {"Cringe", 1, 2, 20, 26, 10, 26}, {"LookUp", 1, 2, 20, 26, 10, 26},
  };
  std::vector<uint8_t> f = makeArt("pmd", 1, false, anims);
  PpArt art;
  CHECK(ppArtOpen(ppPackMemorySource(f.data(), (uint32_t)f.size()), art) == PP_ART_OK);
  CHECK(ppArtPoolSize(art, PP_ROLE_CHEER) == 1);
  CHECK(ppArtPoolSize(art, PP_ROLE_SHOWOFF) == 2);
  CHECK(ppArtPoolSize(art, PP_ROLE_BIG) == 2);
  CHECK(ppArtPoolSize(art, PP_ROLE_SAD_BIG) == 1);
  CHECK(ppArtPoolSize(art, PP_ROLE_SAD) == 2);
  const uint32_t ladder = (1u << PP_ROLE_CHEER) | (1u << PP_ROLE_SHOWOFF) | (1u << PP_ROLE_BIG) | (1u << PP_ROLE_SAD_BIG);
  CHECK((art.anim[7].roles & ladder) == 0);       // LookUp
  CHECK(PP_ROLE_COUNT == 19 && PP_ROLE_EVOLVE == 14);
}

static void testRich() {
  std::vector<uint8_t> file = makeArt("pmd", 425, false, sampleAnims());
  PpPackSource src = ppPackMemorySource(file.data(), (uint32_t)file.size());
  ppRichInit(rich);
  PpStageTimings t = {};
  ppRichTimings(rich, t);
  CHECK(t.role[PP_ROLE_IDLE].frames == 0);
  bool mirror = false;
  CHECK(ppRichAnim(rich, PP_ROLE_IDLE, 0, mirror) == nullptr);

  CHECK(ppRichAttach(rich, src, 777, 255));
  ppRichTimings(rich, t);
  CHECK(t.role[PP_ROLE_IDLE].frames == 3 && t.role[PP_ROLE_IDLE].ms[1] == 110);
  CHECK(t.role[PP_ROLE_WALK].frames == 4);
  CHECK(t.role[PP_ROLE_FAINT].frames == 0);
  CHECK(t.role[PP_ROLE_HAPPY].frames >= 5);
  CHECK(ppRichSprite(rich) != nullptr && ppRichSprite(rich)->palette[2] == 0x1002);
  CHECK(std::strcmp(ppRichAnimName(rich, PP_ROLE_SLEEP), "Sleep") == 0);
  CHECK(std::strcmp(ppRichAnimName(rich, PP_ROLE_FAINT), "") == 0);

  // Walking right is facing 2; mirrored the art's own left facing (6) is used, unflipped.
  mirror = false;
  const PpGachiAnim* a = ppRichAnim(rich, PP_ROLE_WALK, PP_FACING_RIGHT, mirror);
  CHECK(a != nullptr && a->frames == 4 && a->w == 22 && !mirror);
  CHECK(a->pixels[0] == ((1 * 16 + 2) ^ 0));
  mirror = true;
  a = ppRichAnim(rich, PP_ROLE_WALK, PP_FACING_RIGHT, mirror);
  CHECK(a != nullptr && !mirror && a->pixels[0] == ((1 * 16 + 6) ^ 0));
  CHECK(ppRichLift(rich) != nullptr && ppRichLift(rich)[0] == 6 && ppRichLift(rich)[3] == 9);
  // One facing only: the flip stays the caller's.
  mirror = true;
  a = ppRichAnim(rich, PP_ROLE_SLEEP, PP_FACING_RIGHT, mirror);
  CHECK(a != nullptr && mirror && a->pixels[0] == ((5 * 16 + 0) ^ 0));
  mirror = false;
  CHECK(ppRichAnim(rich, PP_ROLE_FAINT, 0, mirror) == nullptr);

  // A role that stops being shown gets another animation for next time.
  ppRichShown(rich, PP_ROLE_HAPPY, true);
  char was[PP_ART_NAME_MAX + 1];
  std::strcpy(was, ppRichAnimName(rich, PP_ROLE_HAPPY));
  CHECK(!ppRichShown(rich, PP_ROLE_HAPPY, true));   // still showing: nothing changes
  CHECK(std::strcmp(ppRichAnimName(rich, PP_ROLE_HAPPY), was) == 0);
  // It ended, but a reaction is still playing: the stage counts in the old times, so wait.
  CHECK(!ppRichShown(rich, PP_ROLE_IDLE, false));
  CHECK(!ppRichShown(rich, PP_ROLE_IDLE, false));
  CHECK(std::strcmp(ppRichAnimName(rich, PP_ROLE_HAPPY), was) == 0);
  CHECK(ppRichShown(rich, PP_ROLE_IDLE, true));     // quiet now: a new pick
  CHECK(std::strcmp(ppRichAnimName(rich, PP_ROLE_HAPPY), was) != 0);
  CHECK(!ppRichShown(rich, PP_ROLE_IDLE, true));    // and only once
  ppRichTimings(rich, t);
  CHECK(t.role[PP_ROLE_HAPPY].frames == rich.art.anim[rich.current[PP_ROLE_HAPPY]].frames);
  // A role that is back on screen before things went quiet keeps what it shows.
  ppRichShown(rich, PP_ROLE_HAPPY, true);
  std::strcpy(was, ppRichAnimName(rich, PP_ROLE_HAPPY));
  ppRichShown(rich, PP_ROLE_IDLE, false);
  ppRichShown(rich, PP_ROLE_HAPPY, false);
  CHECK(!ppRichShown(rich, PP_ROLE_HAPPY, true));
  CHECK(std::strcmp(ppRichAnimName(rich, PP_ROLE_HAPPY), was) == 0);
  // A pool of one is left alone.
  ppRichShown(rich, PP_ROLE_SLEEP, true);
  CHECK(!ppRichShown(rich, PP_ROLE_NONE, true));

  // The same seed gives the same picks, whatever was picked before: a demo repeats.
  {
    char first[PP_ROLE_COUNT][PP_ART_NAME_MAX + 1];
    ppRichReseed(rich, 0x5EED1234u);
    for (uint8_t r = 0; r < PP_ROLE_COUNT; ++r) {
      std::strcpy(first[r], ppRichAnimName(rich, r));
    }
    CHECK(std::strcmp(first[PP_ROLE_IDLE], "Idle") == 0);
    ppRichShown(rich, PP_ROLE_HAPPY, true);
    ppRichShown(rich, PP_ROLE_IDLE, true);
    ppRichShown(rich, PP_ROLE_HAPPY, true);
    ppRichShown(rich, PP_ROLE_IDLE, true);
    ppRichReseed(rich, 0x5EED1234u);
    for (uint8_t r = 0; r < PP_ROLE_COUNT; ++r) {
      CHECK(std::strcmp(first[r], ppRichAnimName(rich, r)) == 0);
    }
    CHECK(rich.rng != 0 && rich.stale == 0);
  }
  // The roles the pet has something for.
  const uint32_t had = ppRichRolesHad(rich);
  for (PpAnimRole r : {PP_ROLE_IDLE, PP_ROLE_WALK, PP_ROLE_JUMP, PP_ROLE_FIDGET, PP_ROLE_HAPPY, PP_ROLE_CHEER}) {
    CHECK((had & (1u << r)) != 0);
  }
  CHECK((had & (1u << PP_ROLE_FAINT)) == 0);
  // A named animation can be asked for within a role, when the role is not on screen.
  ppRichShown(rich, PP_ROLE_IDLE, true);
  CHECK(ppRichPrefer(rich, PP_ROLE_FIDGET, "Pose"));
  CHECK(std::strcmp(ppRichAnimName(rich, PP_ROLE_FIDGET), "Pose") == 0);
  ppRichTimings(rich, t);
  CHECK(t.role[PP_ROLE_FIDGET].frames == 7);
  CHECK(ppRichPrefer(rich, PP_ROLE_FIDGET, "Nod"));
  CHECK(std::strcmp(ppRichAnimName(rich, PP_ROLE_FIDGET), "Nod") == 0);
  // It stays through the next quiet pose: no pick is owed.
  CHECK(!ppRichShown(rich, PP_ROLE_IDLE, true));
  CHECK(std::strcmp(ppRichAnimName(rich, PP_ROLE_FIDGET), "Nod") == 0);
  // Not a name the pet has, not one of that role, not a role on screen: nothing changes.
  CHECK(!ppRichPrefer(rich, PP_ROLE_FIDGET, "LookUp"));
  CHECK(!ppRichPrefer(rich, PP_ROLE_FIDGET, "Sleep"));
  CHECK(!ppRichPrefer(rich, PP_ROLE_COUNT, "Pose"));
  CHECK(!ppRichPrefer(rich, PP_ROLE_FIDGET, nullptr));
  ppRichShown(rich, PP_ROLE_FIDGET, true);
  CHECK(!ppRichPrefer(rich, PP_ROLE_FIDGET, "Pose"));
  CHECK(std::strcmp(ppRichAnimName(rich, PP_ROLE_FIDGET), "Nod") == 0);
  ppRichShown(rich, PP_ROLE_IDLE, true);

  ppRichDetach(rich);
  ppRichTimings(rich, t);
  CHECK(t.role[PP_ROLE_IDLE].frames == 0 && ppRichSprite(rich) == nullptr);
  CHECK(ppRichRolesHad(rich) == 0 && !ppRichPrefer(rich, PP_ROLE_FIDGET, "Pose"));

  // An animation too big for the pixel buffer is never picked.
  std::vector<TestAnim> big = sampleAnims();
  big.push_back({"Faint", 1, 32, 250, 250, 125, 250});
  std::vector<uint8_t> file2 = makeArt("pmd", 425, false, big);
  CHECK(ppRichAttach(rich, ppPackMemorySource(file2.data(), (uint32_t)file2.size()), 5, 255));
  ppRichTimings(rich, t);
  CHECK(t.role[PP_ROLE_FAINT].frames == 0);
  CHECK(t.role[PP_ROLE_IDLE].frames == 3);
  // Too wide for the scene: out. And without an Idle there is no rich pet at all.
  CHECK(ppRichAttach(rich, ppPackMemorySource(file.data(), (uint32_t)file.size()), 5, 11));
  ppRichTimings(rich, t);
  CHECK(t.role[PP_ROLE_HAPPY].frames != 7);          // never Pose
  CHECK(!ppRichAttach(rich, ppPackMemorySource(file.data(), (uint32_t)file.size()), 5, 9));
  CHECK(!rich.on);
}

// ---- the store ---------------------------------------------------------------------------

struct FakeFlash {
  std::vector<uint8_t> bytes;
  int erases = 0;
  int programs = 0;
  int failProgramAt = -1;   // the n-th program call fails once
  bool corrupt = false;     // flips a bit in what is programmed
};

static bool ffRead(void* ctx, uint32_t addr, void* out, uint32_t len) {
  FakeFlash* f = static_cast<FakeFlash*>(ctx);
  if (addr + len > f->bytes.size()) {
    return false;
  }
  std::memcpy(out, f->bytes.data() + addr, len);
  return true;
}

static bool ffErase(void* ctx, uint32_t addr) {
  FakeFlash* f = static_cast<FakeFlash*>(ctx);
  if (addr % 4096 != 0 || addr + 4096 > f->bytes.size()) {
    return false;
  }
  std::memset(f->bytes.data() + addr, 0xFF, 4096);
  ++f->erases;
  return true;
}

static bool ffProgram(void* ctx, uint32_t addr, const void* data, uint32_t len) {
  FakeFlash* f = static_cast<FakeFlash*>(ctx);
  if (len > 256 || addr / 256 != (addr + len - 1) / 256 || addr + len > f->bytes.size()) {
    return false;
  }
  if (f->programs++ == f->failProgramAt) {
    return false;
  }
  const uint8_t* d = static_cast<const uint8_t*>(data);
  for (uint32_t i = 0; i < len; ++i) {
    f->bytes[addr + i] &= d[i];   // NOR flash only clears bits
  }
  if (f->corrupt && len > 0) {
    f->bytes[addr] ^= 0x01;
    f->corrupt = false;
  }
  return true;
}

struct FakeCard {
  std::vector<uint8_t> file;                        // the one file, whatever is asked for
  std::map<int, std::vector<uint8_t>> files;        // or, when not empty: by number * 2 + shiny
  int asks = 0;
  bool present = true;
  int opens = 0;
  int closes = 0;
  char askedPack[16] = "";
  uint16_t askedCreature = 0;
  bool askedShiny = false;
};

static bool fcOpen(void* ctx, const char* packId, uint16_t creature, bool shiny, PpPackSource& out) {
  FakeCard* c = static_cast<FakeCard*>(ctx);
  std::strncpy(c->askedPack, packId, sizeof(c->askedPack) - 1);
  c->askedCreature = creature;
  c->askedShiny = shiny;
  ++c->asks;
  if (!c->present) {
    return false;
  }
  const std::vector<uint8_t>* file = &c->file;
  if (!c->files.empty()) {
    auto it = c->files.find(creature * 2 + (shiny ? 1 : 0));
    if (it == c->files.end()) {
      return false;
    }
    file = &it->second;
  }
  ++c->opens;
  out = ppPackMemorySource(file->data(), (uint32_t)file->size());
  return true;
}

static void fcClose(void* ctx) {
  ++static_cast<FakeCard*>(ctx)->closes;
}

static PpArtFlash flashOf(FakeFlash& f) {
  PpArtFlash d;
  d.read = ffRead;
  d.eraseBlock = ffErase;
  d.program = ffProgram;
  d.ctx = &f;
  d.size = (uint32_t)f.bytes.size();
  d.blockSize = 4096;
  return d;
}

static PpArtCard cardOf(FakeCard& c) {
  PpArtCard d;
  d.open = fcOpen;
  d.close = fcClose;
  d.ctx = &c;
  return d;
}

static PpArtStoreState run(PpArtStore& s, int& steps) {
  steps = 0;
  while (ppArtStoreBusy(s) && steps < 100000) {
    ppArtStoreStep(s);
    ++steps;
  }
  return s.state;
}

static PpArtStore store;

static void testStoreCopy() {
  FakeFlash flash;
  flash.bytes.assign(64 * 1024, 0x00);   // dirty: an erase is needed
  FakeCard card;
  card.file = makeArt("pmd", 425, false, sampleAnims());
  PpArtFlash fd = flashOf(flash);
  PpArtCard cd = cardOf(card);
  ppArtStoreInit(store, &fd, &cd);
  CHECK(store.state == PP_ARTSTORE_OFF && !ppArtStoreBusy(store));
  ppArtStoreWant(store, "pmd", 425, false);
  CHECK(ppArtStoreBusy(store));
  int steps = 0;
  CHECK(run(store, steps) == PP_ARTSTORE_READY);
  CHECK(steps > 10);                      // many small steps, not one long one
  CHECK(std::strcmp(card.askedPack, "pmd") == 0 && card.askedCreature == 425 && !card.askedShiny);
  CHECK(card.opens == 1 && card.closes == 1);
  CHECK(flash.erases == (int)((card.file.size() + 4095) / 4096));
  CHECK(std::memcmp(flash.bytes.data(), card.file.data(), card.file.size()) == 0);

  // The chip's copy opens as art.
  PpArt art;
  CHECK(ppArtOpen(ppArtStoreSource(store), art) == PP_ART_OK);
  CHECK(art.id.number == 425 && art.animCount == 6);

  // Wanting the same again does nothing.
  ppArtStoreWant(store, "pmd", 425, false);
  CHECK(store.state == PP_ARTSTORE_READY);

  // A restart with the same card: the chip is checked, not rewritten.
  int erasesBefore = flash.erases;
  ppArtStoreInit(store, &fd, &cd);
  ppArtStoreWant(store, "pmd", 425, false);
  CHECK(run(store, steps) == PP_ARTSTORE_READY);
  CHECK(flash.erases == erasesBefore);

  // A restart with no card: the chip's copy is still used.
  ppArtStoreInit(store, &fd, nullptr);
  ppArtStoreWant(store, "pmd", 425, false);
  CHECK(run(store, steps) == PP_ARTSTORE_READY);

  // The card now holds a newer file for the same pet: it is copied.
  std::vector<TestAnim> more = sampleAnims();
  more.push_back({"Dance", 1, 4, 20, 26, 10, 26});
  card.file = makeArt("pmd", 425, false, more);
  ppArtStoreInit(store, &fd, &cd);
  ppArtStoreWant(store, "pmd", 425, false);
  CHECK(run(store, steps) == PP_ARTSTORE_READY);
  CHECK(flash.erases > erasesBefore);
  CHECK(ppArtOpen(ppArtStoreSource(store), art) == PP_ART_OK && art.animCount == 7);

  // Another pet, and the card has no file for it: no art, and the old file is not used.
  card.present = false;
  ppArtStoreWant(store, "pmd", 426, false);
  CHECK(run(store, steps) == PP_ARTSTORE_NONE);
  CHECK(store.why == PP_ARTWHY_NO_FILE);
  CHECK(ppArtStoreSource(store).length == 0);
  ppArtStoreWantNone(store);
  CHECK(store.state == PP_ARTSTORE_OFF);
}

static void testStoreTrouble() {
  FakeCard card;
  card.file = makeArt("pmd", 7, true, sampleAnims());
  PpArtCard cd = cardOf(card);
  int steps = 0;
  {
    // A write that fails once: the copy starts over and ends well.
    FakeFlash flash;
    flash.bytes.assign(64 * 1024, 0xFF);
    flash.failProgramAt = 3;
    PpArtFlash fd = flashOf(flash);
    ppArtStoreInit(store, &fd, &cd);
    ppArtStoreWant(store, "pmd", 7, true);
    CHECK(run(store, steps) == PP_ARTSTORE_READY);
    CHECK(std::memcmp(flash.bytes.data(), card.file.data(), card.file.size()) == 0);
  }
  {
    // A bit that goes wrong once: the check after the copy catches it and copies again.
    FakeFlash flash;
    flash.bytes.assign(64 * 1024, 0xFF);
    flash.corrupt = true;
    PpArtFlash fd = flashOf(flash);
    ppArtStoreInit(store, &fd, &cd);
    ppArtStoreWant(store, "pmd", 7, true);
    CHECK(run(store, steps) == PP_ARTSTORE_READY);
    CHECK(std::memcmp(flash.bytes.data(), card.file.data(), card.file.size()) == 0);
  }
  {
    // A chip that never takes a write: it gives up, and no file is left on the chip.
    FakeFlash flash;
    flash.bytes.assign(64 * 1024, 0xFF);
    PpArtFlash fd = flashOf(flash);
    fd.program = [](void*, uint32_t, const void*, uint32_t) { return false; };
    ppArtStoreInit(store, &fd, &cd);
    ppArtStoreWant(store, "pmd", 7, true);
    CHECK(run(store, steps) == PP_ARTSTORE_NONE);
    CHECK(store.why == PP_ARTWHY_COPY_FAILED);
    PpArtId id;
    CHECK(ppArtReadId(ppPackMemorySource(flash.bytes.data(), (uint32_t)flash.bytes.size()), id) != PP_ART_OK);
  }
  {
    // Power lost part way: the first page was never written, so the chip holds no file.
    FakeFlash flash;
    flash.bytes.assign(64 * 1024, 0xFF);
    PpArtFlash fd = flashOf(flash);
    ppArtStoreInit(store, &fd, &cd);
    ppArtStoreWant(store, "pmd", 7, true);
    for (int i = 0; i < 1000 && store.state != PP_ARTSTORE_PROGRAM; ++i) {
      ppArtStoreStep(store);
    }
    for (int i = 0; i < 5; ++i) {
      ppArtStoreStep(store);
    }
    CHECK(store.state == PP_ARTSTORE_PROGRAM);
    PpArtId id;
    CHECK(ppArtReadId(ppPackMemorySource(flash.bytes.data(), (uint32_t)flash.bytes.size()), id) != PP_ART_OK);
    // After the "reboot" the card's file is copied afresh.
    ppArtStoreInit(store, &fd, &cd);
    ppArtStoreWant(store, "pmd", 7, true);
    CHECK(run(store, steps) == PP_ARTSTORE_READY);
  }
  {
    // The card's file is for another pet (a misnamed file): refused.
    FakeFlash flash;
    flash.bytes.assign(64 * 1024, 0xFF);
    PpArtFlash fd = flashOf(flash);
    ppArtStoreInit(store, &fd, &cd);
    ppArtStoreWant(store, "pmd", 8, true);
    CHECK(run(store, steps) == PP_ARTSTORE_NONE);
    CHECK(flash.erases == 0);
    CHECK(store.why == PP_ARTWHY_WRONG_FILE);
  }
  {
    // A file bigger than the chip's region: refused before anything is erased.
    FakeFlash flash;
    flash.bytes.assign(4096, 0xFF);
    PpArtFlash fd = flashOf(flash);
    ppArtStoreInit(store, &fd, &cd);
    ppArtStoreWant(store, "pmd", 7, true);
    CHECK(card.file.size() > 4096);
    CHECK(run(store, steps) == PP_ARTSTORE_NONE);
    CHECK(flash.erases == 0);
  }
  {
    // No chip at all.
    ppArtStoreInit(store, nullptr, &cd);
    ppArtStoreWant(store, "pmd", 7, true);
    CHECK(run(store, steps) == PP_ARTSTORE_NONE);
  }
}

// ---- the pet and its next form: two files on the chip ----------------------------------------

// Where the chip holds this file: 0 or 1 for the slot, -1 for nowhere.
static int slotHolding(const FakeFlash& flash, const std::vector<uint8_t>& file) {
  const size_t half = flash.bytes.size() / 2;
  for (int slot = 0; slot < 2; ++slot) {
    if (file.size() <= half && std::memcmp(flash.bytes.data() + slot * half, file.data(), file.size()) == 0) {
      return slot;
    }
  }
  return -1;
}

// Steps until the wanted file is settled (READY or NONE), leaving the next form's work undone.
static PpArtStoreState runWanted(PpArtStore& s) {
  int steps = 0;
  while (s.state != PP_ARTSTORE_READY && s.state != PP_ARTSTORE_NONE && s.state != PP_ARTSTORE_OFF && steps < 100000) {
    ppArtStoreStep(s);
    ++steps;
  }
  return s.state;
}

static void testStoreNextForm() {
  FakeFlash flash;
  flash.bytes.assign(64 * 1024, 0x00);
  FakeCard card;
  const std::vector<uint8_t> fileA = makeArt("pmd", 10, false, sampleAnims());
  std::vector<TestAnim> more = sampleAnims();
  more.push_back({"Dance", 1, 4, 20, 26, 10, 26});
  const std::vector<uint8_t> fileB = makeArt("pmd", 11, false, more);
  const std::vector<uint8_t> fileC = makeArt("pmd", 12, true, sampleAnims());
  card.files[10 * 2] = fileA;
  card.files[11 * 2] = fileB;
  card.files[12 * 2 + 1] = fileC;
  PpArtFlash fd = flashOf(flash);
  PpArtCard cd = cardOf(card);
  int steps = 0;
  PpArt art;

  // The pet, then its next form, each in a slot of its own.
  ppArtStoreInit(store, &fd, &cd);
  ppArtStoreWant(store, "pmd", 10, false, 11, false);
  CHECK(runWanted(store) == PP_ARTSTORE_READY);
  CHECK(!ppArtStoreNextReady(store) && ppArtStoreBusy(store));
  CHECK(ppArtOpen(ppArtStoreSource(store), art) == PP_ART_OK && art.id.number == 10);
  while (ppArtStoreBusy(store)) {
    CHECK(ppArtStoreStep(store) == PP_ARTSTORE_READY);   // the next form's copy never leaves READY
    CHECK(ppArtOpen(ppArtStoreSource(store), art) == PP_ART_OK && art.id.number == 10);
  }
  CHECK(ppArtStoreNextReady(store) && store.why == PP_ARTWHY_NOTHING);
  const int slotA = slotHolding(flash, fileA);
  const int slotB = slotHolding(flash, fileB);
  CHECK(slotA >= 0 && slotB >= 0 && slotA != slotB);

  // Wanting the same pair again does nothing.
  int erases = flash.erases;
  ppArtStoreWant(store, "pmd", 10, false, 11, false);
  CHECK(!ppArtStoreBusy(store) && store.state == PP_ARTSTORE_READY && ppArtStoreNextReady(store));

  // The pet evolves with the card gone: its file is already there. The form after it is not.
  card.present = false;
  ppArtStoreWant(store, "pmd", 11, false, 12, true);
  CHECK(run(store, steps) == PP_ARTSTORE_READY);
  CHECK(ppArtOpen(ppArtStoreSource(store), art) == PP_ART_OK && art.id.number == 11 && art.animCount == 7);
  CHECK(!ppArtStoreNextReady(store) && store.why == PP_ARTWHY_NOTHING);
  CHECK(flash.erases == erases && slotHolding(flash, fileA) == slotA);

  // The same after a restart with no card.
  ppArtStoreInit(store, &fd, nullptr);
  ppArtStoreWant(store, "pmd", 11, false, 12, true);
  CHECK(run(store, steps) == PP_ARTSTORE_READY && !ppArtStoreNextReady(store));
  CHECK(flash.erases == erases);

  // With the card back the form after it replaces the old pet's file, not the pet's.
  card.present = true;
  ppArtStoreInit(store, &fd, &cd);
  ppArtStoreWant(store, "pmd", 11, false, 12, true);
  CHECK(run(store, steps) == PP_ARTSTORE_READY && ppArtStoreNextReady(store));
  CHECK(slotHolding(flash, fileB) == slotB && slotHolding(flash, fileC) == slotA && slotHolding(flash, fileA) < 0);

  // Only the next form changes: the pet's file stays in use throughout.
  ppArtStoreWant(store, "pmd", 11, false, 10, false);
  CHECK(store.state == PP_ARTSTORE_READY && !ppArtStoreNextReady(store) && ppArtStoreBusy(store));
  CHECK(run(store, steps) == PP_ARTSTORE_READY && ppArtStoreNextReady(store));
  CHECK(slotHolding(flash, fileB) == slotB && slotHolding(flash, fileA) == slotA);

  // No next form: one file, and the other slot is left alone.
  erases = flash.erases;
  ppArtStoreWant(store, "pmd", 11, false, 0, false);
  CHECK(run(store, steps) == PP_ARTSTORE_READY && !ppArtStoreNextReady(store));
  CHECK(flash.erases == erases && slotHolding(flash, fileA) == slotA);

  // A pet that is in neither slot, and no card: no art, and both slots untouched.
  card.present = false;
  ppArtStoreWant(store, "pmd", 12, true, 0, false);
  CHECK(run(store, steps) == PP_ARTSTORE_NONE && store.why == PP_ARTWHY_NO_FILE);
  CHECK(ppArtStoreSource(store).length == 0 && !ppArtStoreNextReady(store));
  CHECK(flash.erases == erases && slotHolding(flash, fileA) == slotA && slotHolding(flash, fileB) == slotB);
}

// The card has no file for the next form: the pet's art is ready all the same, the next form
// is tried once, and the store comes to rest.
static void testStoreNextFormMissing() {
  FakeFlash flash;
  flash.bytes.assign(64 * 1024, 0xFF);
  FakeCard card;
  const std::vector<uint8_t> fileA = makeArt("pmd", 10, false, sampleAnims());
  card.files[10 * 2] = fileA;
  PpArtFlash fd = flashOf(flash);
  PpArtCard cd = cardOf(card);
  int steps = 0;
  ppArtStoreInit(store, &fd, &cd);
  ppArtStoreWant(store, "pmd", 10, false, 11, false);
  CHECK(run(store, steps) == PP_ARTSTORE_READY);
  CHECK(!ppArtStoreBusy(store) && !ppArtStoreNextReady(store) && store.why == PP_ARTWHY_NOTHING);
  const int asked = card.asks;
  for (int i = 0; i < 50; ++i) {
    ppArtStoreStep(store);
  }
  ppArtStoreWant(store, "pmd", 10, false, 11, false);
  CHECK(card.asks == asked && store.state == PP_ARTSTORE_READY);
  // The card is put back in (the store is started again): one more try.
  ppArtStoreInit(store, &fd, &cd);
  ppArtStoreWant(store, "pmd", 10, false, 11, false);
  CHECK(run(store, steps) == PP_ARTSTORE_READY && !ppArtStoreNextReady(store));
  CHECK(card.asks > asked);
  // A next form whose file is too big for a slot is skipped the same way.
  std::vector<TestAnim> many;
  for (int i = 0; i < 12; ++i) {
    many.push_back({"Walk", 8, 4, 40, 40, 20, 40});
  }
  card.files[11 * 2] = makeArt("pmd", 11, false, many);
  if (card.files[11 * 2].size() > flash.bytes.size() / 2) {
    ppArtStoreInit(store, &fd, &cd);
    ppArtStoreWant(store, "pmd", 10, false, 11, false);
    CHECK(run(store, steps) == PP_ARTSTORE_READY && !ppArtStoreNextReady(store) && store.why == PP_ARTWHY_NOTHING);
  }
}

// Power lost while the next form is being copied: the pet's own file is never at risk.
static void testStoreNextFormCutShort() {
  FakeCard card;
  const std::vector<uint8_t> fileA = makeArt("pmd", 10, false, sampleAnims());
  const std::vector<uint8_t> fileB = makeArt("pmd", 11, false, sampleAnims());
  card.files[10 * 2] = fileA;
  card.files[11 * 2] = fileB;
  PpArtCard cd = cardOf(card);
  bool sawCutShort = false;
  bool sawWhole = false;
  for (int cut = 0; cut < 4000; cut += 64) {
    FakeFlash flash;
    flash.bytes.assign(64 * 1024, 0x00);
    PpArtFlash fd = flashOf(flash);
    ppArtStoreInit(store, &fd, &cd);
    ppArtStoreWant(store, "pmd", 10, false, 11, false);
    CHECK(runWanted(store) == PP_ARTSTORE_READY);
    for (int i = 0; i < cut && ppArtStoreBusy(store); ++i) {
      ppArtStoreStep(store);
    }
    const bool whole = !ppArtStoreBusy(store);
    // Power back, no card.
    int steps = 0;
    PpArt art;
    ppArtStoreInit(store, &fd, nullptr);
    ppArtStoreWant(store, "pmd", 10, false, 11, false);
    CHECK(run(store, steps) == PP_ARTSTORE_READY);
    CHECK(ppArtOpen(ppArtStoreSource(store), art) == PP_ART_OK && art.id.number == 10);
    CHECK(ppArtStoreNextReady(store) == whole);
    sawCutShort = sawCutShort || !whole;
    sawWhole = sawWhole || whole;
    // The pet evolves into the half-copied form, still no card: no art, not a broken file.
    if (!whole) {
      ppArtStoreWant(store, "pmd", 11, false, 0, false);
      CHECK(run(store, steps) == PP_ARTSTORE_NONE);
      CHECK(ppArtStoreSource(store).length == 0);
      // With the card back it is copied and used.
      ppArtStoreInit(store, &fd, &cd);
      ppArtStoreWant(store, "pmd", 11, false, 0, false);
      CHECK(run(store, steps) == PP_ARTSTORE_READY);
      CHECK(ppArtOpen(ppArtStoreSource(store), art) == PP_ART_OK && art.id.number == 11);
    }
  }
  CHECK(sawCutShort && sawWhole);
}

int main() {
  testLadderRoles();
  testOpen();
  testRefusals();
  testPools();
  testRich();
  testStoreCopy();
  testStoreTrouble();
  testStoreNextForm();
  testStoreNextFormMissing();
  testStoreNextFormCutShort();
  if (failures == 0) {
    std::printf("gachi_art: all passed\n");
  return 0;
  }
  std::printf("gachi_art: %d failure(s)\n", failures);
  return 1;
}
