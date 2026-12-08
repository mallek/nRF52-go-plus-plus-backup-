#include "pp_gachi_rich.h"

#include <string.h>

namespace {

// Picks an animation for `role` that can be shown (its times and one facing fit the
// buffers), trying the pool a few times. Leaves -1 when nothing can.
bool pick(PpRich& r, PpAnimRole role)
{
  const int16_t before = r.current[role];
  int16_t got = -1;
  int16_t last = before;
  for (uint8_t tries = 0; tries < 4; ++tries) {
    const int16_t i = ppArtPick(r.art, role, last, r.rng);
    if (i < 0) {
      break;
    }
    if (ppArtFacingBytes(r.art.anim[i]) <= PP_RICH_PIXEL_CAP &&
        ppArtReadTimes(r.art, static_cast<uint8_t>(i), r.ms[role], PP_ART_MAX_FRAMES)) {
      got = i;
      break;
    }
    last = i;
  }
  if (got < 0 && before >= 0) {
    // Keep what worked: its times may have been overwritten by a failed try.
    if (ppArtReadTimes(r.art, static_cast<uint8_t>(before), r.ms[role], PP_ART_MAX_FRAMES)) {
      got = before;
    }
  }
  r.current[role] = got;
  return got != before;
}

}  // namespace

void ppRichInit(PpRich& r)
{
  r.on = false;
  ppArtClear(r.art);
  r.rng = 0x9E3779B9u;
  for (uint8_t i = 0; i < PP_ROLE_COUNT; ++i) {
    r.current[i] = -1;
  }
  r.shown = PP_ROLE_NONE;
  r.stale = 0;
  r.cacheAnim = -1;
  r.cacheFacing = 0;
  for (uint8_t i = 0; i < PP_ART_MAX_FRAMES; ++i) {
    r.lift[i] = 0;
  }
  r.view = PpGachiAnim();
  r.sprite = PpGachiSprite();
}

bool ppRichAttach(PpRich& r, const PpPackSource& src, uint32_t seed, uint8_t maxReach)
{
  ppRichInit(r);
  if (ppArtOpen(src, r.art) != PP_ART_OK) {
    return false;
  }
  ppArtLimitReach(r.art, maxReach);
  r.rng = seed != 0 ? seed : 0x9E3779B9u;
  for (uint8_t i = 0; i < PP_ROLE_COUNT; ++i) {
    pick(r, static_cast<PpAnimRole>(i));
  }
  if (r.current[PP_ROLE_IDLE] < 0) {
    // Nothing to stand on: the pack's art is better than half a pet.
    ppRichInit(r);
    return false;
  }
  r.sprite.dex = 0;
  r.sprite.shiny = r.art.id.shiny;
  r.sprite.palette = r.art.palette;
  r.on = true;
  return true;
}

void ppRichDetach(PpRich& r)
{
  ppRichInit(r);
}

void ppRichTimings(const PpRich& r, PpStageTimings& out)
{
  for (uint8_t i = 0; i < PP_ROLE_COUNT; ++i) {
    out.role[i].frames = 0;
    out.role[i].ms = nullptr;
    if (r.on && r.current[i] >= 0) {
      out.role[i].frames = r.art.anim[r.current[i]].frames;
      out.role[i].ms = r.ms[i];
    }
  }
}

bool ppRichShown(PpRich& r, uint8_t role, bool quiet)
{
  if (!r.on) {
    return false;
  }
  if (role != r.shown) {
    const uint8_t ended = r.shown;
    r.shown = role;
    if (ended < PP_ROLE_COUNT && ppArtPoolSize(r.art, static_cast<PpAnimRole>(ended)) >= 2) {
      r.stale |= 1u << ended;
    }
  }
  if (!quiet || r.stale == 0) {
    return false;
  }
  bool changed = false;
  for (uint8_t i = 0; i < PP_ROLE_COUNT; ++i) {
    if ((r.stale & (1u << i)) != 0 && i != r.shown) {
      r.stale &= ~(1u << i);
      changed = pick(r, static_cast<PpAnimRole>(i)) || changed;
    }
  }
  return changed;
}

const PpGachiAnim* ppRichAnim(PpRich& r, uint8_t role, uint8_t facing, bool& mirror)
{
  if (!r.on || role >= PP_ROLE_COUNT || r.current[role] < 0) {
    return nullptr;
  }
  const int16_t index = r.current[role];
  const PpArtAnim& a = r.art.anim[index];
  uint8_t f = 0;
  bool m = mirror;
  if (a.facings == PP_FACING_COUNT) {
    f = static_cast<uint8_t>(facing % PP_FACING_COUNT);
    if (m) {
      // The art has the other side drawn: use it and do not flip.
      f = static_cast<uint8_t>((PP_FACING_COUNT - f) % PP_FACING_COUNT);
      m = false;
    }
  }
  if (r.cacheAnim != index || r.cacheFacing != f) {
    r.cacheAnim = -1;
    if (!ppArtReadPixels(r.art, static_cast<uint8_t>(index), f, r.pixels, PP_RICH_PIXEL_CAP) ||
        !ppArtReadLift(r.art, static_cast<uint8_t>(index), f, r.lift, PP_ART_MAX_FRAMES)) {
      return nullptr;
    }
    r.cacheAnim = index;
    r.cacheFacing = f;
  }
  r.view.w = a.w;
  r.view.h = a.h;
  r.view.frames = a.frames;
  r.view.originX = a.originX;
  r.view.baseline = a.baseline;
  r.view.ms = r.ms[role];
  r.view.pixels = r.pixels;
  mirror = m;
  return &r.view;
}

const PpGachiSprite* ppRichSprite(const PpRich& r)
{
  return r.on ? &r.sprite : nullptr;
}

const uint8_t* ppRichLift(const PpRich& r)
{
  return r.on ? r.lift : nullptr;
}

const char* ppRichAnimName(const PpRich& r, uint8_t role)
{
  if (!r.on || role >= PP_ROLE_COUNT || r.current[role] < 0) {
    return "";
  }
  return r.art.anim[r.current[role]].name;
}

uint32_t ppRichRolesHad(const PpRich& r)
{
  uint32_t had = 0;
  if (!r.on) {
    return had;
  }
  for (uint8_t i = 0; i < PP_ROLE_COUNT; ++i) {
    if (r.current[i] >= 0) {
      had |= 1u << i;
    }
  }
  return had;
}

bool ppRichPrefer(PpRich& r, PpAnimRole role, const char* name)
{
  if (!r.on || role >= PP_ROLE_COUNT || name == nullptr || role == r.shown) {
    return false;
  }
  for (uint8_t i = 0; i < r.art.animCount; ++i) {
    const PpArtAnim& a = r.art.anim[i];
    if ((a.roles & (1u << role)) == 0 || strcmp(a.name, name) != 0) {
      continue;
    }
    if (r.current[role] == i) {
      r.stale &= ~(1u << role);
      return true;
    }
    if (ppArtFacingBytes(a) > PP_RICH_PIXEL_CAP) {
      return false;
    }
    uint16_t ms[PP_ART_MAX_FRAMES];
    if (!ppArtReadTimes(r.art, i, ms, PP_ART_MAX_FRAMES)) {
      return false;
    }
    memcpy(r.ms[role], ms, sizeof(ms));
    r.current[role] = i;
    r.stale &= ~(1u << role);
    return true;
  }
  return false;
}

void ppRichReseed(PpRich& r, uint32_t seed)
{
  if (!r.on) {
    return;
  }
  r.rng = seed != 0 ? seed : 0x9E3779B9u;
  r.stale = 0;
  r.cacheAnim = -1;
  for (uint8_t i = 0; i < PP_ROLE_COUNT; ++i) {
    const int16_t before = r.current[i];
    r.current[i] = -1;
    pick(r, static_cast<PpAnimRole>(i));
    if (r.current[i] < 0 && before >= 0) {
      // Never lose a role to a failed read: back to what worked.
      r.current[i] = before;
      ppArtReadTimes(r.art, static_cast<uint8_t>(before), r.ms[i], PP_ART_MAX_FRAMES);
    }
  }
}
