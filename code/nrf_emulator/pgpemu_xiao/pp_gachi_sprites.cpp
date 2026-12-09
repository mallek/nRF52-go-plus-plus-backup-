#include "pp_gachi_sprites.h"

namespace {

const PpPack* activePack = nullptr;

struct RoleSlot {
  PpGachiSprite sprite;
  bool valid;          // sprite holds the art asked for last
  PpCreatureId dex;    // what was asked for (a shiny that fell back still answers for shiny true)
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

bool ppGachiCreature(PpCreatureId dex, PpCreature& out)
{
  if (activePack == nullptr || !activePack->ok) {
    return false;
  }
  return ppPackCreatureById(*activePack, dex, out);
}

const PpGachiSprite* ppGachiSpriteFor(PpArtRole role, PpCreatureId dex, bool shiny)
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
  // A pack's sprite has no rich art: the roles are empty until the rich art fills them.
  for (uint8_t i = 0; i < PP_ROLE_COUNT; i++) {
    out.role[i].frames = 0;
    out.role[i].ms = nullptr;
  }
  for (uint8_t i = 0; i < PP_SANIM_COUNT; i++) {
    out.anim[i].frames = 0;
    out.anim[i].ms = nullptr;
    if (sprite != nullptr && sprite->palette != nullptr && usable(sprite->anim[i])) {
      out.anim[i].frames = sprite->anim[i].frames;
      out.anim[i].ms = sprite->anim[i].ms;
    }
  }
}

uint8_t ppGachiPackFitScale(const PpPack& p, int16_t boxW, int16_t boxH)
{
  static constexpr uint8_t kMaxScale = 8;
  if (!p.ok || boxW <= 0 || boxH <= 0) {
    return 0;
  }
  int16_t reach = 0;    // widest half-width about the frame's centre
  int16_t above = 0;    // tallest height above the ground line
  PpCreature c;
  for (uint8_t i = 0; ppPackCreatureAt(p, i, c); ++i) {
    for (uint8_t shiny = 0; shiny < 2; ++shiny) {
      PpGachiSprite sprite;
      if (!ppPackSprite(p, c.id, shiny != 0, sprite)) {
        continue;
      }
      for (uint8_t a = 0; a < PP_SANIM_COUNT; ++a) {
        const PpGachiAnim& anim = sprite.anim[a];
        if (!usable(anim)) {
          continue;
        }
        int16_t left = anim.originX;
        int16_t right = static_cast<int16_t>(anim.w - anim.originX);
        int16_t half = left > right ? left : right;
        if (half > reach) {
          reach = half;
        }
        if (anim.baseline > above) {
          above = anim.baseline;
        }
      }
    }
  }
  if (reach == 0 || above == 0) {
    return 0;
  }
  // The tallest frame may stand one art pixel over the box: that is the top of a hop,
  // and the stage lowers it to fit. Without this a single tall hop in a pack costs
  // every creature a whole scale step.
  uint8_t s = kMaxScale;
  while (s > 0 && (2 * reach * s > boxW || above * s > boxH + s)) {
    --s;
  }
  return s;
}
