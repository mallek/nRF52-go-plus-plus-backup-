#include "pp_gachi_sprites.h"

namespace {

const PpPack* activePack = nullptr;

struct RoleSlot {
  PpGachiSprite sprite;
  bool valid;          // sprite holds the art asked for last
  uint8_t dex;         // what was asked for (a shiny that fell back still answers for shiny true)
  bool shinyAsked;
};
RoleSlot slots[PP_ART_ROLE_COUNT];

void forgetArt()
{
  for (uint8_t i = 0; i < PP_ART_ROLE_COUNT; i++) {
    slots[i].valid = false;
    slots[i].dex = 0;
    slots[i].shinyAsked = false;
  }
}

}  // namespace

void ppGachiSetActivePack(const PpPack* pack)
{
  activePack = pack;
  forgetArt();
}

const PpPack& ppGachiActivePack()
{
  static PpPack none;
  if (activePack != nullptr) {
    return *activePack;
  }
  ppPackClear(none);
  return none;
}

bool ppGachiCreature(uint8_t dex, PpCreature& out)
{
  if (activePack == nullptr || !activePack->ok) {
    return false;
  }
  return ppPackCreatureById(*activePack, dex, out);
}

const PpGachiSprite* ppGachiSpriteFor(PpArtRole role, uint8_t dex, bool shiny)
{
  if (role >= PP_ART_ROLE_COUNT || activePack == nullptr || !activePack->ok) {
    return nullptr;
  }
  RoleSlot& s = slots[role];
  if (s.valid && s.dex == dex && s.shinyAsked == shiny) {
    return &s.sprite;
  }
  s.valid = false;
  if (!ppPackSprite(*activePack, dex, shiny, s.sprite)) {
    return nullptr;
  }
  s.valid = true;
  s.dex = dex;
  s.shinyAsked = shiny;
  return &s.sprite;
}

static bool usable(const PpGachiAnim& a)
{
  return a.frames > 0 && a.w > 0 && a.h > 0 && a.ms != nullptr && a.pixels != nullptr;
}

const PpGachiAnim* ppGachiSpriteAnim(const PpGachiSprite* sprite, PpStageAnim anim)
{
  if (sprite == nullptr || sprite->palette == nullptr) {
    return nullptr;
  }
  if (anim < PP_SANIM_COUNT && usable(sprite->anim[anim])) {
    return &sprite->anim[anim];
  }
  if (usable(sprite->anim[PP_SANIM_IDLE])) {
    return &sprite->anim[PP_SANIM_IDLE];
  }
  return nullptr;
}

void ppGachiSpriteTimings(const PpGachiSprite* sprite, PpStageTimings& out)
{
  for (uint8_t i = 0; i < PP_SANIM_COUNT; i++) {
    out.anim[i].frames = 0;
    out.anim[i].ms = nullptr;
    if (sprite != nullptr && sprite->palette != nullptr && usable(sprite->anim[i])) {
      out.anim[i].frames = sprite->anim[i].frames;
      out.anim[i].ms = sprite->anim[i].ms;
    }
  }
}
