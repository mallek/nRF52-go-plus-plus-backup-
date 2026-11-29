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
  PpStageTimings t;
  ppGachiSpriteTimings(nub, t);
  CHECK(t.anim[PP_SANIM_IDLE].frames == 2 && t.anim[PP_SANIM_HOP].frames == 0);
  ppGachiSpriteTimings(nullptr, t);
  CHECK(t.anim[PP_SANIM_IDLE].frames == 0);
}

int main() {
  openAll();
  testNoActivePack();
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
