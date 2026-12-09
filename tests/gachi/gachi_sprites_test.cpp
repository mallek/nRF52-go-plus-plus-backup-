// Host tests for pp_gachi_sprites (the active pack for drawing and listing). Run from tests/gachi:
//   bash tests/run.sh gachisprites

#include <cstdio>
#include <cstring>

#include "pack_file.h"
#include "pp_gachi_pack.h"
#include "pp_gachi_sprites.h"
#include "pp_gachi_standin.h"

static int failures = 0;

#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) {                                                     \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);      \
      ++failures;                                                      \
    }                                                                  \
  } while (0)

static PpPack standin;
static PpPack trio;
static PpPack roster;

static void openAll() {
  CHECK(ppPackOpen(testPackSource(0, "../packs/standin.pgpk"), standin) == PP_PACK_OK);
  CHECK(ppPackOpen(testPackSource(1, "../packs/trio.pgpk"), trio) == PP_PACK_OK);
  CHECK(ppPackOpen(testPackSource(2, "../packs/roster.pgpk"), roster) == PP_PACK_OK);
}

static void testNoActivePack() {
  ppGachiSetActivePack(nullptr);
  CHECK(!ppGachiActivePack().ok && ppGachiSpriteFor(PP_ART_PET, 1, false) == nullptr);
  PpCreature c;
  CHECK(!ppGachiCreature(1, c));
}

static void testCreatureByValue() {
  ppGachiSetActivePack(&standin);
  PpCreature c;
  CHECK(ppGachiCreature(2, c) && std::strcmp(c.name, "BLOB") == 0 && c.carePoints == 10);
  CHECK(!ppGachiCreature(99, c) && !ppGachiCreature(0, c));
  CHECK(ppGachiActivePack().ok && std::strcmp(ppGachiActivePack().id, "standin") == 0);
}

static void testRolesAreSeparate() {
  ppGachiSetActivePack(&standin);
  const PpGachiSprite* pet = ppGachiSpriteFor(PP_ART_PET, 1, false);
  CHECK(pet != nullptr);
  const uint16_t* petMs = pet->anim[PP_SANIM_IDLE].ms;
  const PpGachiSprite* guest = ppGachiSpriteFor(PP_ART_GUEST, 4, false);
  CHECK(guest != nullptr);
  CHECK(pet != guest && pet->dex == 1 && guest->dex == 4 && pet->anim[PP_SANIM_IDLE].ms == petMs);
  CHECK(ppGachiSpriteFor(PP_ART_PET, 1, false) == pet);
}

static void testShinyFallsBackAndUnknownIsNull() {
  ppGachiSetActivePack(&standin);
  const PpGachiSprite* nub = ppGachiSpriteFor(PP_ART_PET, 6, true);
  CHECK(nub != nullptr && !nub->shiny);
  const PpGachiSprite* dot = ppGachiSpriteFor(PP_ART_PET, 1, true);
  CHECK(dot != nullptr && dot->shiny);
  CHECK(ppGachiSpriteFor(PP_ART_GUEST, 99, false) == nullptr);
  CHECK(ppGachiSpriteFor(PP_ART_GUEST, 0, false) == nullptr);
}

static void testChangingThePackForgetsTheArt() {
  ppGachiSetActivePack(&standin);
  const PpGachiSprite* a = ppGachiSpriteFor(PP_ART_PET, 1, false);
  CHECK(a != nullptr);
  const uint8_t* standinBytes = testPackBytes(0);
  const uint8_t* trioBytes = testPackBytes(1);
  CHECK(a->anim[PP_SANIM_IDLE].pixels >= standinBytes && a->anim[PP_SANIM_IDLE].pixels < standinBytes + 65536);
  ppGachiSetActivePack(&trio);
  const PpGachiSprite* b = ppGachiSpriteFor(PP_ART_PET, 1, false);
  CHECK(b != nullptr && b->dex == 1);
  CHECK(b->anim[PP_SANIM_IDLE].pixels >= trioBytes && b->anim[PP_SANIM_IDLE].pixels < trioBytes + 65536);
  CHECK(ppGachiSpriteFor(PP_ART_PET, 6, false) == nullptr);   // trio has no creature 6
}

static void testIdleOnlyCreatureAnswersIdleForEverything() {
  ppGachiSetActivePack(&standin);
  const PpGachiSprite* nub = ppGachiSpriteFor(PP_ART_PET, 6, false);
  CHECK(nub != nullptr);
  const PpGachiAnim* idle = ppGachiSpriteAnim(nub, PP_SANIM_IDLE);
  CHECK(idle != nullptr);
  for (uint8_t a = 0; a < PP_SANIM_COUNT; ++a) {
    CHECK(ppGachiSpriteAnim(nub, (PpStageAnim)a) == idle);
  }
  // A pack sprite has no rich art roles: whatever the caller's struct held, they are
  // cleared, so nothing reads a stale pointer.
  static const uint16_t kJunk[1] = {5};
  PpStageTimings t;
  for (uint8_t r = 0; r < PP_ROLE_COUNT; ++r) {
    t.role[r] = {7, kJunk};
  }
  ppGachiSpriteTimings(nub, t);
  CHECK(t.anim[PP_SANIM_IDLE].frames == 2 && t.anim[PP_SANIM_HOP].frames == 0);
  for (uint8_t r = 0; r < PP_ROLE_COUNT; ++r) {
    CHECK(t.role[r].frames == 0 && t.role[r].ms == nullptr);
  }
  ppGachiSpriteTimings(nullptr, t);
  CHECK(t.anim[PP_SANIM_IDLE].frames == 0);
}

// One scale for the whole pack: every frame fits at it, and some frame does not fit at one more.
static void testPackFitScale() {
  PpPack none;
  ppPackClear(none);
  CHECK(ppGachiPackFitScale(none, 156, 147) == 0);
  int16_t reach = 0;
  int16_t above = 0;
  PpCreature c;
  for (uint8_t i = 0; ppPackCreatureAt(standin, i, c); ++i) {
    for (int shiny = 0; shiny < 2; ++shiny) {
      PpGachiSprite sp;
      if (!ppPackSprite(standin, c.id, shiny != 0, sp)) {
        continue;
      }
      for (const PpGachiAnim& a : sp.anim) {
        if (a.frames == 0) {
          continue;
        }
        int16_t half = a.originX > a.w - a.originX ? a.originX : static_cast<int16_t>(a.w - a.originX);
        reach = half > reach ? half : reach;
        above = a.baseline > above ? a.baseline : above;
      }
    }
  }
  CHECK(reach > 0 && above > 0);
  uint8_t s = ppGachiPackFitScale(standin, 156, 147);
  CHECK(s >= 1 && s <= 8);
  // The height may run one art pixel (s screen pixels) over the box; the width may not.
  CHECK(2 * reach * s <= 156 && above * s <= 147 + s);
  CHECK(s == 8 || 2 * reach * (s + 1) > 156 || above * (s + 1) > 147 + (s + 1));
  // Exactly fitting boxes keep the scale; one pixel less across drops it.
  CHECK(ppGachiPackFitScale(standin, static_cast<int16_t>(2 * reach * s), static_cast<int16_t>(above * s)) == s);
  CHECK(ppGachiPackFitScale(standin, static_cast<int16_t>(2 * reach * s - 1), 147) < s);
  // A box one art pixel short in height keeps the scale; one screen pixel less than that drops it.
  CHECK(ppGachiPackFitScale(standin, static_cast<int16_t>(2 * reach * s), static_cast<int16_t>(above * s - s)) == s);
  CHECK(ppGachiPackFitScale(standin, static_cast<int16_t>(2 * reach * s), static_cast<int16_t>(above * s - s - 1)) < s);
  // Nothing fits a box smaller than the art at 1x.
  CHECK(ppGachiPackFitScale(standin, 1, 1) == 0);
}

// A roster pack has no pictures of its own: every creature of it is drawn as the built-in
// stand-in until its art is on the chip.
static void testRosterDrawsTheStandin() {
  const PpGachiSprite* egg = ppGachiStandin();
  CHECK(egg != nullptr && egg->palette != nullptr);
  const PpGachiAnim& idle = egg->anim[PP_SANIM_IDLE];
  CHECK(idle.frames == 2 && idle.w > 0 && idle.h > 0 && idle.ms != nullptr && idle.pixels != nullptr);
  CHECK(idle.ms[0] > 0 && idle.ms[1] > 0 && idle.baseline <= idle.h && idle.originX > 0 && idle.originX < idle.w);
  for (uint8_t a = 0; a < PP_SANIM_COUNT; ++a) {
    if (a != PP_SANIM_IDLE) {
      CHECK(egg->anim[a].frames == 0);
    }
  }
  // The frames differ (it bobs), and something is drawn on the ground line's row.
  const size_t frameBytes = (size_t)((idle.w + 1) / 2) * idle.h;
  CHECK(std::memcmp(idle.pixels, idle.pixels + frameBytes, frameBytes) != 0);

  ppGachiSetActivePack(&roster);
  const PpGachiSprite* pet = ppGachiSpriteFor(PP_ART_PET, 300, false);
  CHECK(pet != nullptr && pet->dex == 300 && !pet->shiny);
  CHECK(pet->anim[PP_SANIM_IDLE].pixels == idle.pixels && pet->palette == egg->palette);
  CHECK(ppGachiSpriteAnim(pet, PP_SANIM_HOP) == &pet->anim[PP_SANIM_IDLE]);
  const PpGachiSprite* guest = ppGachiSpriteFor(PP_ART_GUEST, 312, true);
  CHECK(guest != nullptr && guest->dex == 312 && guest->anim[PP_SANIM_IDLE].pixels == idle.pixels);
  CHECK(pet->dex == 300);   // the roles stay separate
  CHECK(ppGachiSpriteFor(PP_ART_PET, 999, false) == nullptr && ppGachiSpriteFor(PP_ART_PET, 0, false) == nullptr);
  // The stage scale of a roster is the one the stand-in fits at.
  const uint8_t scale = ppGachiPackFitScale(roster, 156, 147);
  CHECK(scale == 3);   // not the largest that fits: the egg would fill the stage
  PpPack scaled = roster;
  scaled.stageScale = 2;   // the pack's own scale, when it names one
  CHECK(ppGachiPackFitScale(scaled, 156, 147) == 2);
  scaled.stageScale = 8;   // but never one the stand-in does not fit at
  CHECK(ppGachiPackFitScale(scaled, 156, 147) < 8 && ppGachiPackFitScale(scaled, 156, 147) >= 3);
  CHECK(2 * (idle.w - idle.originX) * scale <= 156 && idle.baseline * scale <= 147 + scale);

  // A pack with pictures is drawn from its own, as before.
  ppGachiSetActivePack(&trio);
  const PpGachiSprite* own = ppGachiSpriteFor(PP_ART_PET, 1, false);
  CHECK(own != nullptr && own->anim[PP_SANIM_IDLE].pixels != idle.pixels);
}

int main() {
  openAll();
  testNoActivePack();
  testPackFitScale();
  testCreatureByValue();
  testRolesAreSeparate();
  testShinyFallsBackAndUnknownIsNull();
  testChangingThePackForgetsTheArt();
  testIdleOnlyCreatureAnswersIdleForEverything();
  testRosterDrawsTheStandin();
  if (failures == 0) {
    std::printf("gachi_sprites_test: all passed\n");
  }
  return failures == 0 ? 0 : 1;
}
