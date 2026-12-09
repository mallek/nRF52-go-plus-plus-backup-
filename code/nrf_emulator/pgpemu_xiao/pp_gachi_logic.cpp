#include "pp_gachi_logic.h"

#include <string.h>

static const uint32_t RNG_FALLBACK_SEED = 0x2545F491u;

// The creature of the current pet, or false when there is none (or the pack cannot say).
static bool petCreature(const PpGachiState& st, const PpPack& pack, PpCreature& out)
{
  return st.hasPet && pack.ok && ppPackCreatureById(pack, st.petDex, out);
}

// The nth line (0-based) among those the filter accepts. `mode`: 0 = starter lines,
// 1 = lines not complete, 2 = every line.
static uint16_t countLines(const PpGachiState& st, const PpPack& pack, uint8_t mode)
{
  uint16_t count = 0;
  for (uint16_t line = 0; line < pack.lineCount; ++line) {
    PpPackLine l;
    if (!ppPackLineAt(pack, line, l)) {
      continue;
    }
    bool take = (mode == 2) || (mode == 0 && l.starter) || (mode == 1 && !ppGachiLineComplete(st, pack, line));
    if (take) {
      ++count;
    }
  }
  return count;
}

static bool nthLine(const PpGachiState& st, const PpPack& pack, uint8_t mode, uint16_t n, PpPackLine& out)
{
  uint16_t seen = 0;
  for (uint16_t line = 0; line < pack.lineCount; ++line) {
    PpPackLine l;
    if (!ppPackLineAt(pack, line, l)) {
      continue;
    }
    bool take = (mode == 2) || (mode == 0 && l.starter) || (mode == 1 && !ppGachiLineComplete(st, pack, line));
    if (take) {
      if (seen == n) {
        out = l;
        return true;
      }
      ++seen;
    }
  }
  return false;
}

static bool pickLine(PpGachiState& st, const PpPack& pack, PpPackLine& out)
{
  uint8_t mode = 2;
  if (ppGachiDexEmpty(st)) {
    mode = 0;
  } else if (countLines(st, pack, 1) > 0) {
    mode = 1;
  }
  uint16_t count = countLines(st, pack, mode);
  if (count == 0) {
    mode = 2;
    count = countLines(st, pack, mode);
  }
  if (count == 0) {
    return false;
  }
  uint16_t n = (uint16_t)ppGachiRandom(st, count);
  return nthLine(st, pack, mode, n, out);
}

static bool deliverPet(PpGachiState& st, const PpPack& pack)
{
  PpPackLine line;
  if (!pickLine(st, pack, line)) {
    return false;
  }
  // Always rolled, so the random sequence does not depend on the pack's art.
  bool roll = ppGachiRandom(st, PP_GACHI_SHINY_ODDS) == 0;
  PpCreature base;
  bool hasShiny = ppPackCreatureById(pack, line.baseId, base) && base.hasShiny;
  bool shiny = roll && hasShiny;
  st.hasPet = true;
  st.petDex = line.baseId;
  st.petShiny = shiny;
  st.nutrition = 0;
  st.happiness = 0;
  st.experience = 0;
  st.petBattlesWon = 0;
  st.arrivalPending = true;
  ppGachiDexMark(st, st.petDex, shiny);
  st.petNext = 0;
  ppGachiPickNext(st, pack);
  return true;
}

void ppGachiInit(PpGachiState& st, uint32_t seed)
{
  memset(&st, 0, sizeof(st));
  st.rng = (seed == 0) ? RNG_FALLBACK_SEED : seed;
}

uint32_t ppGachiRandom(PpGachiState& st, uint32_t n)
{
  if (st.rng == 0) {
    st.rng = RNG_FALLBACK_SEED;
  }
  uint32_t x = st.rng;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  st.rng = x;
  if (n == 0) {
    return 0;
  }
  return x % n;
}

PpGachiGrant ppGachiOnEvent(PpGachiState& st, const PpPack& pack, PpFeedbackEvent event, bool enabled)
{
  if (!enabled || !pack.ok) {
    return PP_GACHI_GRANT_NONE;
  }
  if (event == PP_FEEDBACK_POKESTOP_SPUN) {
    if (st.berries < PP_GACHI_BERRY_CAP) {
      ++st.berries;
      return PP_GACHI_GRANT_BERRY;
    }
    return PP_GACHI_GRANT_NONE;
  }
  if (event == PP_FEEDBACK_CAUGHT) {
    if (!st.hasPet) {
      return deliverPet(st, pack) ? PP_GACHI_GRANT_PET : PP_GACHI_GRANT_NONE;
    }
    if (st.opponentCount < PP_GACHI_OPPONENT_CAP) {
      PpCreature c;
      if (!ppPackCreatureAt(pack, (uint16_t)ppGachiRandom(st, pack.creatureCount), c)) {
        return PP_GACHI_GRANT_NONE;
      }
      st.opponents[st.opponentCount] = c.id;
      ++st.opponentCount;
      return PP_GACHI_GRANT_OPPONENT;
    }
  }
  return PP_GACHI_GRANT_NONE;
}

static bool dexIdOk(PpCreatureId dex)
{
  return dex != 0 && dex <= PP_CREATURE_ID_MAX;
}

bool ppGachiDexRaised(const PpGachiState& st, PpCreatureId dex)
{
  return dexIdOk(dex) && ((st.dexRaised[dex >> 3] >> (dex & 7)) & 1u) != 0;
}

bool ppGachiDexShiny(const PpGachiState& st, PpCreatureId dex)
{
  return dexIdOk(dex) && ((st.dexShiny[dex >> 3] >> (dex & 7)) & 1u) != 0;
}

void ppGachiDexMark(PpGachiState& st, PpCreatureId dex, bool shiny)
{
  if (!dexIdOk(dex)) {
    return;
  }
  st.dexRaised[dex >> 3] = (uint8_t)(st.dexRaised[dex >> 3] | (1u << (dex & 7)));
  if (shiny) {
    st.dexShiny[dex >> 3] = (uint8_t)(st.dexShiny[dex >> 3] | (1u << (dex & 7)));
  }
}

bool ppGachiDexRaisedAt(const PpGachiState& st, const PpPack& pack, uint16_t n, PpCreature& out)
{
  if (!pack.ok) {
    return false;
  }
  for (uint16_t i = 0; i < pack.creatureCount; ++i) {
    if (!ppPackCreatureAt(pack, i, out) || !ppGachiDexRaised(st, out.id)) {
      continue;
    }
    if (n == 0) {
      return true;
    }
    --n;
  }
  return false;
}

uint16_t ppGachiDexRaisedCount(const PpGachiState& st, const PpPack& pack)
{
  uint16_t count = 0;
  for (uint16_t i = 0; i < pack.creatureCount; ++i) {
    PpCreature c;
    if (ppPackCreatureAt(pack, i, c) && ppGachiDexRaised(st, c.id)) {
      ++count;
    }
  }
  return count;
}

bool ppGachiDexEmpty(const PpGachiState& st)
{
  for (uint16_t i = 0; i < PP_GACHI_DEX_BYTES; ++i) {
    if (st.dexRaised[i] != 0) {
      return false;
    }
  }
  return true;
}

// Every final form of the line is raised. A plain line has one; a line that branches has
// one at the end of each branch.
bool ppGachiLineComplete(const PpGachiState& st, const PpPack& pack, uint16_t line)
{
  PpPackLine l;
  if (!ppPackLineAt(pack, line, l)) {
    return false;
  }
  bool any = false;
  for (uint16_t i = 0; i < pack.creatureCount; ++i) {
    PpCreature c;
    if (!ppPackCreatureAt(pack, i, c) || c.lineBase != l.baseId || c.evolvesTo != 0) {
      continue;
    }
    if (!ppGachiDexRaised(st, c.id)) {
      return false;
    }
    any = true;
  }
  return any;
}

void ppGachiPickNext(PpGachiState& st, const PpPack& pack)
{
  if (!st.hasPet || !pack.ok) {
    st.petNext = 0;
    return;
  }
  uint8_t count = ppPackBranchCount(pack, st.petDex);
  for (uint8_t i = 0; i < count; ++i) {
    if (st.petNext != 0 && ppPackBranchAt(pack, st.petDex, i) == st.petNext) {
      return;
    }
  }
  if (count == 0) {
    st.petNext = 0;
  } else if (count == 1) {
    st.petNext = ppPackBranchAt(pack, st.petDex, 0);
  } else {
    st.petNext = ppPackBranchAt(pack, st.petDex, (uint8_t)ppGachiRandom(st, count));
  }
}

uint8_t ppGachiNeed(const PpGachiState& st, const PpPack& pack)
{
  PpCreature c;
  return petCreature(st, pack, c) ? c.carePoints : 0;
}

bool ppGachiReady(const PpGachiState& st, const PpPack& pack)
{
  PpCreature c;
  if (!petCreature(st, pack, c)) {
    return false;
  }
  uint8_t need = c.carePoints;
  return st.nutrition >= need && st.happiness >= need && st.experience >= need;
}

bool ppGachiIsFinalForm(const PpGachiState& st, const PpPack& pack)
{
  PpCreature c;
  return petCreature(st, pack, c) && c.evolvesTo == 0;
}

PpGachiResult ppGachiFeed(PpGachiState& st, const PpPack& pack)
{
  if (!st.hasPet) {
    return PP_GACHI_NO_PET;
  }
  if (st.nutrition >= ppGachiNeed(st, pack)) {
    return PP_GACHI_NUTRITION_FULL;
  }
  if (st.berries == 0) {
    return PP_GACHI_NO_BERRIES;
  }
  --st.berries;
  ++st.nutrition;
  return PP_GACHI_OK;
}

PpGachiResult ppGachiPlay(PpGachiState& st, const PpPack& pack)
{
  if (!st.hasPet) {
    return PP_GACHI_NO_PET;
  }
  if (st.happiness >= ppGachiNeed(st, pack)) {
    return PP_GACHI_PLAY_FULL;
  }
  // Each track fills on its own: evolving already needs the berries and the
  // battle wins, so play does not wait for them.
  ++st.happiness;
  return PP_GACHI_OK;
}

PpGachiResult ppGachiBattleResult(PpGachiState& st, const PpPack& pack, bool won)
{
  if (!st.hasPet) {
    return PP_GACHI_NO_PET;
  }
  if (st.opponentCount == 0) {
    return PP_GACHI_NO_OPPONENT;
  }
  if (!won) {
    return PP_GACHI_OK;
  }
  for (uint8_t i = 1; i < st.opponentCount; ++i) {
    st.opponents[i - 1] = st.opponents[i];
  }
  --st.opponentCount;
  if (st.petBattlesWon < 65535) {
    ++st.petBattlesWon;
  }
  if (st.experience < ppGachiNeed(st, pack)) {
    ++st.experience;
  }
  return PP_GACHI_OK;
}

PpGachiResult ppGachiAdvance(PpGachiState& st, const PpPack& pack)
{
  if (!st.hasPet) {
    return PP_GACHI_NO_PET;
  }
  if (!ppGachiReady(st, pack)) {
    return PP_GACHI_NOT_READY;
  }
  PpCreature c;
  if (petCreature(st, pack, c) && c.evolvesTo != 0) {
    ppGachiPickNext(st, pack);   // a game from an older save has none picked yet
    st.petDex = st.petNext != 0 ? st.petNext : c.evolvesTo;
    st.petNext = 0;
    ppGachiPickNext(st, pack);
    st.nutrition = 0;
    st.happiness = 0;
    st.experience = 0;
    // The shiny mark follows the pet, even into a form without shiny art.
    ppGachiDexMark(st, st.petDex, st.petShiny);
    return PP_GACHI_EVOLVED;
  }
  if (st.sanctuaryCount >= PP_GACHI_SANCTUARY_CAP) {
    for (uint8_t i = 1; i < PP_GACHI_SANCTUARY_CAP; ++i) {
      st.sanctuary[i - 1] = st.sanctuary[i];
    }
    st.sanctuaryCount = PP_GACHI_SANCTUARY_CAP - 1;
  }
  PpGachiRetired& rec = st.sanctuary[st.sanctuaryCount];
  rec.dex = st.petDex;
  rec.shiny = st.petShiny;
  rec.battlesWon = st.petBattlesWon;
  ++st.sanctuaryCount;
  st.hasPet = false;
  st.petNext = 0;
  st.nutrition = 0;
  st.happiness = 0;
  st.experience = 0;
  return PP_GACHI_RETIRED;
}

void ppGachiReset(PpGachiState& st)
{
  uint32_t rng = st.rng;
  ppGachiInit(st, rng);
}
