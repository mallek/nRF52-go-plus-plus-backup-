#include "pp_gachi_session.h"

#include <string.h>

#include "pp_gachi_save.h"

namespace {

// Reads the game of pack `p` from the store into `out`. A missing record or one that does not read
// leaves a fresh game seeded by `seed`. Returns true only when a record was read.
bool loadGame(const PpPack& p, const PpGachiStore& store, uint32_t seed, PpGachiState& out)
{
  static uint8_t buf[PP_GACHI_SAVE_MAX];   // not on the stack: the loop task's is small
  size_t n = 0;
  if (store.load != nullptr) {
    n = store.load(store.ctx, p.id, buf, sizeof(buf));
    if (n > sizeof(buf)) {
      n = 0;
    }
  }
  if (n == 0) {
    ppGachiInit(out, seed);
    return false;
  }
  return ppGachiSaveRead(buf, n, p, out, seed);
}

}  // namespace

void ppSessionInit(PpGachiSession& s)
{
  memset(&s, 0, sizeof(s));
  for (uint8_t i = 0; i < PP_GACHI_MAX_PACKS; ++i) {
    ppPackClear(s.packs[i]);
  }
  ppGachiInit(s.game, 1);
}

bool ppSessionAddPack(PpGachiSession& s, const PpPackSource& src)
{
  if (s.packCount >= PP_GACHI_MAX_PACKS) {
    return false;
  }
  PpPack p;
  if (ppPackOpen(src, p) != PP_PACK_OK) {
    return false;
  }
  for (uint8_t i = 0; i < s.packCount; ++i) {
    if (strcmp(s.packs[i].id, p.id) == 0) {
      return false;
    }
  }
  s.packs[s.packCount] = p;
  ++s.packCount;
  return true;
}

bool ppSessionStart(PpGachiSession& s, const char* wantId, const PpGachiStore& store, uint32_t seed)
{
  if (s.packCount == 0) {
    return false;
  }
  uint8_t pick = 0;
  if (wantId != nullptr && wantId[0] != '\0') {
    for (uint8_t i = 0; i < s.packCount; ++i) {
      if (strcmp(s.packs[i].id, wantId) == 0) {
        pick = i;
        break;
      }
    }
  }
  s.active = pick;
  loadGame(s.packs[pick], store, seed, s.game);
  s.dirty = false;
  s.saveSoon = false;
  return true;
}

const PpPack& ppSessionPack(const PpGachiSession& s)
{
  if (s.packCount == 0 || s.active >= s.packCount) {
    static PpPack none;
    ppPackClear(none);
    return none;
  }
  return s.packs[s.active];
}

bool ppSessionSave(PpGachiSession& s, const PpGachiStore& store)
{
  if (s.packCount == 0 || s.active >= s.packCount || store.save == nullptr) {
    return false;
  }
  static uint8_t buf[PP_GACHI_SAVE_MAX];   // not on the stack: the loop task's is small
  size_t n = ppGachiSaveWrite(s.game, s.packs[s.active].id, buf, sizeof(buf));
  if (n == 0) {
    return false;
  }
  if (!store.save(store.ctx, s.packs[s.active].id, buf, n)) {
    return false;
  }
  s.dirty = false;
  s.saveSoon = false;
  return true;
}

void ppSessionMarkDirty(PpGachiSession& s, uint32_t now, bool soon)
{
  if (!s.dirty) {
    s.dirty = true;
    s.dirtySince = now;
  }
  if (soon && !s.saveSoon) {
    s.saveSoon = true;
    s.soonSince = now;
  }
}

bool ppSessionSaveDue(const PpGachiSession& s, uint32_t now, bool dark)
{
  if (!s.dirty) {
    return false;
  }
  if (s.saveSoon && (dark || now - s.soonSince >= PP_GACHI_ACTION_SAVE_MS)) {
    return true;
  }
  return now - s.dirtySince >= PP_GACHI_GRANT_SAVE_MS;
}

void ppSessionSaveFailed(PpGachiSession& s, uint32_t now)
{
  s.dirty = true;
  s.saveSoon = false;
  s.dirtySince = now;
}

bool ppSessionSwitch(PpGachiSession& s, uint8_t index, const PpGachiStore& store, uint32_t seed)
{
  if (index >= s.packCount || index == s.active) {
    return false;
  }
  if (!ppSessionSave(s, store)) {
    return false;
  }
  loadGame(s.packs[index], store, seed, s.game);
  s.active = index;
  s.dirty = false;
  s.saveSoon = false;
  return true;
}

bool ppSessionDexCount(const PpGachiSession& s, uint8_t index, const PpGachiStore& store, uint16_t& raised, uint16_t& total)
{
  raised = 0;
  total = 0;
  if (index >= s.packCount) {
    return false;
  }
  const PpPack& p = s.packs[index];
  total = p.creatureCount;
  if (index == s.active) {
    raised = ppGachiDexRaisedCount(s.game, p);
    return true;
  }
  static PpGachiState other;   // not on the stack: the loop task's is small
  if (loadGame(p, store, 1, other)) {
    raised = ppGachiDexRaisedCount(other, p);
  }
  return true;
}

void ppSessionResetGame(PpGachiSession& s)
{
  ppGachiReset(s.game);
  s.dirty = true;
}
