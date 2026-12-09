#include "pp_gachi_save.h"

#include <string.h>

namespace {

static constexpr size_t kHeader = 3;          // version + 2 length bytes
static constexpr size_t kTrailer = 2;         // Fletcher-16
static constexpr size_t kNarrowDexBytes = 32;   // a version 2 record's Pokedex bitmaps: ids 0..255
static constexpr size_t kFixedPayload = 8 + 24 + 2 * PP_GACHI_DEX_BYTES + 4 + 1;   // pack id, pet fields, dex, rng, sanctuary count; everything before the sanctuary records
static constexpr size_t kSanctuaryRecord = 5; // dex (2), shiny, battlesWon (2)
static constexpr size_t kNarrowSanctuaryRecord = 4;

uint16_t fletcher16(const uint8_t* bytes, size_t n)
{
  uint16_t a = 0;
  uint16_t b = 0;
  for (size_t i = 0; i < n; ++i) {
    a = static_cast<uint16_t>((a + bytes[i]) % 255);
    b = static_cast<uint16_t>((b + a) % 255);
  }
  return static_cast<uint16_t>((b << 8) | a);
}

// Bounds-checked sequential reader over the payload. A field that does not fit in
// what is left is absent: the caller keeps its default and later fields stay absent.
class Reader {
 public:
  Reader(const uint8_t* data, size_t n) : data_(data), n_(n), pos_(0) {}

  size_t left() const { return n_ - pos_; }

  bool u8(uint8_t& v)
  {
    if (left() < 1) {
      return false;
    }
    v = data_[pos_];
    pos_ += 1;
    return true;
  }

  bool u16(uint16_t& v)
  {
    if (left() < 2) {
      return false;
    }
    v = static_cast<uint16_t>(data_[pos_] | (data_[pos_ + 1] << 8));
    pos_ += 2;
    return true;
  }

  // A creature id: two bytes, or one in a version 2 record.
  bool id(PpCreatureId& v, bool wide)
  {
    if (wide) {
      return u16(v);
    }
    uint8_t b = 0;
    if (!u8(b)) {
      return false;
    }
    v = b;
    return true;
  }

  bool u32(uint32_t& v)
  {
    if (left() < 4) {
      return false;
    }
    v = static_cast<uint32_t>(data_[pos_]) | (static_cast<uint32_t>(data_[pos_ + 1]) << 8) |
        (static_cast<uint32_t>(data_[pos_ + 2]) << 16) | (static_cast<uint32_t>(data_[pos_ + 3]) << 24);
    pos_ += 4;
    return true;
  }

 private:
  const uint8_t* data_;
  size_t n_;
  size_t pos_;
};

class Writer {
 public:
  explicit Writer(uint8_t* out) : out_(out), pos_(0) {}

  size_t pos() const { return pos_; }
  void u8(uint8_t v) { out_[pos_++] = v; }
  void u16(uint16_t v)
  {
    u8(static_cast<uint8_t>(v & 0xFF));
    u8(static_cast<uint8_t>(v >> 8));
  }
  void u32(uint32_t v)
  {
    u16(static_cast<uint16_t>(v & 0xFFFF));
    u16(static_cast<uint16_t>(v >> 16));
  }

 private:
  uint8_t* out_;
  size_t pos_;
};

uint8_t minU8(uint8_t a, uint8_t b)
{
  return a < b ? a : b;
}

bool hasCreature(const PpPack& pack, PpCreatureId id)
{
  PpCreature c;
  return ppPackCreatureById(pack, id, c);
}

// Makes a loaded state safe for the rest of the game. Never rejects.
void makeSafe(PpGachiState& st, const PpPack& pack, uint32_t freshSeed)
{
  if (st.berries > PP_GACHI_BERRY_CAP) {
    st.berries = PP_GACHI_BERRY_CAP;
  }

  // Opponents: keep the ones the pack has, in order, within the cap.
  uint8_t count = minU8(st.opponentCount, PP_GACHI_OPPONENT_CAP);
  uint8_t kept = 0;
  for (uint8_t i = 0; i < count; ++i) {
    if (hasCreature(pack, st.opponents[i])) {
      st.opponents[kept] = st.opponents[i];
      ++kept;
    }
  }
  for (uint8_t i = kept; i < PP_GACHI_OPPONENT_CAP; ++i) {
    st.opponents[i] = 0;
  }
  st.opponentCount = kept;

  // Pet and tracks. A pet the pack no longer has is dropped; with no pet there is nothing to track.
  if (st.hasPet && !hasCreature(pack, st.petDex)) {
    st.hasPet = false;
  }
  if (!st.hasPet) {
    st.petDex = 0;
    st.petNext = 0;
    st.petShiny = false;
    st.petBattlesWon = 0;
    st.arrivalPending = false;
    st.nutrition = 0;
    st.happiness = 0;
    st.experience = 0;
  }
  uint8_t need = ppGachiNeed(st, pack);
  st.nutrition = minU8(st.nutrition, need);
  st.experience = minU8(st.experience, need);
  st.happiness = minU8(st.happiness, need);

  // The form the pet evolves into must be one of its next forms; otherwise it is picked again.
  if (st.hasPet && st.petNext != 0) {
    bool found = false;
    uint8_t branches = ppPackBranchCount(pack, st.petDex);
    for (uint8_t i = 0; i < branches && !found; ++i) {
      found = ppPackBranchAt(pack, st.petDex, i) == st.petNext;
    }
    if (!found) {
      st.petNext = 0;
    }
  }

  // Pokedex bits only for creatures of the pack (id 0 is never one). Only the bits that
  // are set are looked up, so a normal record costs a lookup per raised creature.
  for (uint16_t i = 0; i < PP_GACHI_DEX_BYTES; ++i) {
    uint8_t set = (uint8_t)(st.dexRaised[i] | st.dexShiny[i]);
    for (uint8_t bit = 0; bit < 8 && set != 0; ++bit) {
      uint8_t mask = (uint8_t)(1u << bit);
      if ((set & mask) == 0) {
        continue;
      }
      set = (uint8_t)(set & ~mask);
      if (!hasCreature(pack, (PpCreatureId)(i * 8u + bit))) {
        st.dexRaised[i] = (uint8_t)(st.dexRaised[i] & ~mask);
        st.dexShiny[i] = (uint8_t)(st.dexShiny[i] & ~mask);
      }
    }
  }

  // Sanctuary: drop entries the pack lacks, keep order.
  uint8_t sCount = minU8(st.sanctuaryCount, PP_GACHI_SANCTUARY_CAP);
  uint8_t sKept = 0;
  for (uint8_t i = 0; i < sCount; ++i) {
    if (hasCreature(pack, st.sanctuary[i].dex)) {
      st.sanctuary[sKept] = st.sanctuary[i];
      ++sKept;
    }
  }
  for (uint8_t i = sKept; i < PP_GACHI_SANCTUARY_CAP; ++i) {
    st.sanctuary[i].dex = 0;
    st.sanctuary[i].shiny = false;
    st.sanctuary[i].battlesWon = 0;
  }
  st.sanctuaryCount = sKept;

  if (st.location >= PP_GACHI_LOCATION_COUNT) {
    st.location = 0;
  }

  if (st.rng == 0) {
    PpGachiState fresh;
    ppGachiInit(fresh, freshSeed);
    st.rng = fresh.rng;
  }
}

}  // namespace

size_t ppGachiSaveWrite(const PpGachiState& st, const char* packId, uint8_t* out, size_t cap)
{
  uint8_t sCount = minU8(st.sanctuaryCount, PP_GACHI_SANCTUARY_CAP);
  size_t payload = kFixedPayload + kSanctuaryRecord * sCount + 1;   // + location
  size_t total = kHeader + payload + kTrailer;
  if (out == nullptr || cap < total) {
    return 0;
  }

  Writer w(out);
  w.u8(PP_GACHI_SAVE_VERSION);
  w.u16(static_cast<uint16_t>(payload));
  for (size_t i = 0; i < PP_GACHI_SAVE_ID_BYTES; ++i) {
    w.u8((packId != nullptr && i < strlen(packId)) ? static_cast<uint8_t>(packId[i]) : 0);
  }
  w.u8(st.hasPet ? 1 : 0);
  w.u16(st.petDex);
  w.u16(st.petNext);
  w.u8(st.petShiny ? 1 : 0);
  w.u8(st.nutrition);
  w.u8(st.happiness);
  w.u8(st.experience);
  w.u16(st.petBattlesWon);
  w.u8(st.arrivalPending ? 1 : 0);
  w.u8(st.berries);
  w.u8(st.opponentCount);
  for (uint8_t i = 0; i < PP_GACHI_OPPONENT_CAP; ++i) {
    w.u16(st.opponents[i]);
  }
  for (uint16_t i = 0; i < PP_GACHI_DEX_BYTES; ++i) {
    w.u8(st.dexRaised[i]);
  }
  for (uint16_t i = 0; i < PP_GACHI_DEX_BYTES; ++i) {
    w.u8(st.dexShiny[i]);
  }
  w.u32(st.rng);
  w.u8(sCount);
  for (uint8_t i = 0; i < sCount; ++i) {
    w.u16(st.sanctuary[i].dex);
    w.u8(st.sanctuary[i].shiny ? 1 : 0);
    w.u16(st.sanctuary[i].battlesWon);
  }
  w.u8(st.location);
  w.u16(fletcher16(out, w.pos()));
  return w.pos();
}

bool ppGachiSaveRead(const uint8_t* in, size_t len, const PpPack& pack, PpGachiState& out, uint32_t freshSeed,
                     uint8_t* versionRead)
{
  ppGachiInit(out, freshSeed);
  if (versionRead != nullptr) {
    *versionRead = 0;
  }
  if (!pack.ok || in == nullptr || len < kHeader + kTrailer) {
    return false;
  }
  if (in[0] != PP_GACHI_SAVE_VERSION && in[0] != PP_GACHI_SAVE_VERSION_NARROW) {
    return false;
  }
  // A version 2 record: one-byte ids, no petNext, 32-byte Pokedex bitmaps (ids 0..255, which
  // land in the low end of the wide ones).
  const bool wide = in[0] == PP_GACHI_SAVE_VERSION;
  const size_t dexBytes = wide ? static_cast<size_t>(PP_GACHI_DEX_BYTES) : kNarrowDexBytes;
  const size_t sanctuaryRecord = wide ? kSanctuaryRecord : kNarrowSanctuaryRecord;
  size_t n = static_cast<size_t>(in[1]) | (static_cast<size_t>(in[2]) << 8);
  if (kHeader + n + kTrailer > len) {
    return false;
  }
  uint16_t sum = fletcher16(in, kHeader + n);
  uint16_t stored = static_cast<uint16_t>(in[kHeader + n] | (in[kHeader + n + 1] << 8));
  if (sum != stored) {
    return false;
  }

  Reader r(in + kHeader, n);
  uint8_t b = 0;
  uint32_t d = 0;
  // The pack id comes first. Without all 8 bytes, or naming another pack, the record is not ours.
  for (size_t i = 0; i < PP_GACHI_SAVE_ID_BYTES; ++i) {
    uint8_t c = 0;
    if (!r.u8(c)) {
      return false;
    }
    uint8_t want = i < strlen(pack.id) ? static_cast<uint8_t>(pack.id[i]) : 0;
    if (c != want) {
      return false;
    }
  }
  // From here the record is ours and nothing rejects it, so it is read straight into `out`
  // (a fresh game so far): a field that is missing keeps its fresh value.
  PpGachiState& st = out;
  do {
    if (!r.u8(b)) { break; }
    st.hasPet = (b != 0);
    if (!r.id(st.petDex, wide)) { break; }
    if (wide && !r.u16(st.petNext)) { break; }
    if (!r.u8(b)) { break; }
    st.petShiny = (b != 0);
    if (!r.u8(st.nutrition)) { break; }
    if (!r.u8(st.happiness)) { break; }
    if (!r.u8(st.experience)) { break; }
    if (!r.u16(st.petBattlesWon)) { break; }
    if (!r.u8(b)) { break; }
    st.arrivalPending = (b != 0);
    if (!r.u8(st.berries)) { break; }
    if (!r.u8(st.opponentCount)) { break; }
    bool opponentsOk = true;
    for (uint8_t i = 0; i < PP_GACHI_OPPONENT_CAP; ++i) {
      if (!r.id(st.opponents[i], wide)) {
        opponentsOk = false;
        break;
      }
    }
    if (!opponentsOk) {
      // Opponent slots incomplete: the count is meaningless, keep none.
      st.opponentCount = 0;
      for (uint8_t i = 0; i < PP_GACHI_OPPONENT_CAP; ++i) {
        st.opponents[i] = 0;
      }
      break;
    }
    bool dexOk = true;
    for (size_t i = 0; i < dexBytes && dexOk; ++i) {
      dexOk = r.u8(st.dexRaised[i]);
    }
    for (size_t i = 0; i < dexBytes && dexOk; ++i) {
      dexOk = r.u8(st.dexShiny[i]);
    }
    if (!dexOk) {
      // Pokedex incomplete: take none of it.
      memset(st.dexRaised, 0, sizeof(st.dexRaised));
      memset(st.dexShiny, 0, sizeof(st.dexShiny));
      break;
    }
    if (!r.u32(d)) { break; }
    st.rng = d;
    uint8_t sCount = 0;
    if (!r.u8(sCount)) { break; }
    uint8_t take = minU8(sCount, PP_GACHI_SANCTUARY_CAP);
    uint8_t got = 0;
    while (got < take && r.left() >= sanctuaryRecord) {
      PpCreatureId dex = 0;
      uint8_t shiny = 0;
      uint16_t won = 0;
      r.id(dex, wide);
      r.u8(shiny);
      r.u16(won);
      st.sanctuary[got].dex = dex;
      st.sanctuary[got].shiny = (shiny != 0);
      st.sanctuary[got].battlesWon = won;
      ++got;
    }
    st.sanctuaryCount = got;
    if (got < take) {
      break;
    }
    // Appended after the sanctuary: an older record has none and stays in the meadow.
    if (!r.u8(st.location)) { break; }
  } while (false);

  makeSafe(st, pack, freshSeed);
  if (versionRead != nullptr) {
    *versionRead = in[0];
  }
  return true;
}
