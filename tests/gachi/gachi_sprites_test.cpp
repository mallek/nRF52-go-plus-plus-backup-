// Host tests for pp_gachi_sprites (the active pack for drawing and listing). Run from tests/gachi:
//   bash tests/run.sh gachisprites

#include <cstdio>
#include <cstring>

#include "pack_file.h"
#include "pp_gachi_pack.h"
#include "pp_gachi_sprites.h"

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

static void openAll() {
  CHECK(ppPackOpen(testPackSource(0, "../packs/standin.pgpk"), standin) == PP_PACK_OK);
  CHECK(ppPackOpen(testPackSource(1, "../packs/trio.pgpk"), trio) == PP_PACK_OK);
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

int main() {
  openAll();
  testNoActivePack();
  testPackFitScale();
  testCreatureByValue();
  testRolesAreSeparate();
  testShinyFallsBackAndUnknownIsNull();
  testChangingThePackForgetsTheArt();
  testIdleOnlyCreatureAnswersIdleForEverything();
  if (failures == 0) {
    std::printf("gachi_sprites_test: all passed\n");
  }
  return failures == 0 ? 0 : 1;
}
