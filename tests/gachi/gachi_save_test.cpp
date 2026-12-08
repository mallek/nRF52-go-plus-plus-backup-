// Host tests for pp_gachi_save. Run from tests/gachi (fixtures are ../packs/*.pgpk):
//   bash tests/run.sh gachisave
// Stand-in ids: 1 DOT -> 2 BLOB -> 3 GLOB, 4 PIP -> 5 POP, 6 NUB.

#include <cstdio>
#include <cstring>

#include "pack_file.h"
#include "pp_gachi_logic.h"
#include "pp_gachi_pack.h"
#include "pp_gachi_save.h"
#include "pp_gachi_tuning.h"

static int failures = 0;

#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) {                                                     \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);      \
      ++failures;                                                      \
    }                                                                  \
  } while (0)

static const uint32_t kFresh = 0x1234ABCDu;

static PpPack standin;

static PpPack loadPack(uint8_t slot, const char* name)
{
  char path[64];
  std::snprintf(path, sizeof(path), "../packs/%s.pgpk", name);
  PpPack p;
  if (ppPackOpen(testPackSource(slot, path), p) != PP_PACK_OK) {
    std::printf("FAIL: cannot open pack %s\n", name);
    ++failures;
  }
  return p;
}

static bool inPack(const PpPack& pack, uint8_t id)
{
  PpCreature c;
  return ppPackCreatureById(pack, id, c);
}

static uint16_t fletcher16(const uint8_t* p, size_t n)
{
  uint16_t a = 0;
  uint16_t b = 0;
  for (size_t i = 0; i < n; ++i) {
    a = (uint16_t)((a + p[i]) % 255);
    b = (uint16_t)((b + a) % 255);
  }
  return (uint16_t)((b << 8) | a);
}

// Builds a record around a payload with a correct checksum.
static size_t seal(uint8_t version, const uint8_t* payload, size_t n, uint8_t* out)
{
  out[0] = version;
  out[1] = (uint8_t)(n & 0xFF);
  out[2] = (uint8_t)(n >> 8);
  std::memcpy(out + 3, payload, n);
  uint16_t c = fletcher16(out, 3 + n);
  out[3 + n] = (uint8_t)(c & 0xFF);
  out[4 + n] = (uint8_t)(c >> 8);
  return 5 + n;
}

static void refix(uint8_t* rec, size_t len)
{
  uint16_t c = fletcher16(rec, len - 2);
  rec[len - 2] = (uint8_t)(c & 0xFF);
  rec[len - 1] = (uint8_t)(c >> 8);
}

static bool sameState(const PpGachiState& a, const PpGachiState& b)
{
  if (a.hasPet != b.hasPet || a.petDex != b.petDex || a.petShiny != b.petShiny ||
      a.nutrition != b.nutrition || a.happiness != b.happiness ||
      a.experience != b.experience || a.petBattlesWon != b.petBattlesWon ||
      a.arrivalPending != b.arrivalPending || a.berries != b.berries ||
      a.opponentCount != b.opponentCount || a.sanctuaryCount != b.sanctuaryCount || a.rng != b.rng ||
      a.location != b.location) {
    return false;
  }
  if (std::memcmp(a.dexRaised, b.dexRaised, PP_GACHI_DEX_BYTES) != 0 ||
      std::memcmp(a.dexShiny, b.dexShiny, PP_GACHI_DEX_BYTES) != 0) {
    return false;
  }
  for (uint8_t i = 0; i < PP_GACHI_OPPONENT_CAP; ++i) {
    if (a.opponents[i] != b.opponents[i]) {
      return false;
    }
  }
  for (uint8_t i = 0; i < a.sanctuaryCount; ++i) {
    if (a.sanctuary[i].dex != b.sanctuary[i].dex || a.sanctuary[i].shiny != b.sanctuary[i].shiny ||
        a.sanctuary[i].battlesWon != b.sanctuary[i].battlesWon) {
      return false;
    }
  }
  return true;
}

static bool isFresh(const PpGachiState& st)
{
  PpGachiState f;
  ppGachiInit(f, kFresh);
  return sameState(st, f);
}

// Everything the rest of the game assumes about a state read against `pack`.
static bool invariantsHold(const PpGachiState& st, const PpPack& pack)
{
  if (st.rng == 0 || st.berries > PP_GACHI_BERRY_CAP || st.opponentCount > PP_GACHI_OPPONENT_CAP ||
      st.sanctuaryCount > PP_GACHI_SANCTUARY_CAP) {
    return false;
  }
  if (st.hasPet) {
    if (!inPack(pack, st.petDex)) {
      return false;
    }
  } else if (st.nutrition != 0 || st.happiness != 0 || st.experience != 0 || st.arrivalPending) {
    return false;
  }
  uint8_t need = ppGachiNeed(st, pack);
  if (st.nutrition > need || st.experience > need || st.happiness > need) {
    return false;
  }
  for (uint8_t i = 0; i < st.opponentCount; ++i) {
    if (!inPack(pack, st.opponents[i])) {
      return false;
    }
  }
  for (uint8_t i = 0; i < st.sanctuaryCount; ++i) {
    if (!inPack(pack, st.sanctuary[i].dex)) {
      return false;
    }
  }
  for (uint16_t id = 0; id <= 255; ++id) {
    if (!inPack(pack, (uint8_t)id) && (ppGachiDexRaised(st, (uint8_t)id) || ppGachiDexShiny(st, (uint8_t)id))) {
      return false;
    }
  }
  return true;
}

static void fillFull(PpGachiState& st)
{
  ppGachiInit(st, 99);
  st.hasPet = true;
  st.petDex = 2;
  st.petShiny = true;
  uint8_t need = ppGachiNeed(st, standin);
  st.nutrition = need;
  st.experience = need;
  st.happiness = need;
  st.petBattlesWon = 300;
  st.arrivalPending = true;
  st.berries = PP_GACHI_BERRY_CAP;
  st.opponentCount = PP_GACHI_OPPONENT_CAP;
  for (uint8_t i = 0; i < PP_GACHI_OPPONENT_CAP; ++i) {
    st.opponents[i] = (uint8_t)(i + 1);
  }
  for (uint8_t id = 1; id <= 5; ++id) {
    ppGachiDexMark(st, id, id == 1 || id == 3);
  }
  st.sanctuaryCount = PP_GACHI_SANCTUARY_CAP;
  for (uint8_t i = 0; i < PP_GACHI_SANCTUARY_CAP; ++i) {
    st.sanctuary[i].dex = (uint8_t)(1 + (i % 6));
    st.sanctuary[i].shiny = (i % 3) == 0;
    st.sanctuary[i].battlesWon = (uint16_t)(1000 + i);
  }
  st.rng = 0xDEADBEEFu;
  st.location = 7;
}

static void testRoundTripFresh()
{
  PpGachiState st;
  ppGachiInit(st, 5);
  uint8_t buf[PP_GACHI_SAVE_MAX];
  size_t n = ppGachiSaveWrite(st, "standin", buf, sizeof(buf));
  CHECK(n > 0);
  PpGachiState out;
  CHECK(ppGachiSaveRead(buf, n, standin, out, kFresh));
  CHECK(sameState(st, out));
}

static void testRoundTripKeepsEveryField()
{
  PpGachiState st;
  fillFull(st);
  uint8_t buf[PP_GACHI_SAVE_MAX];
  size_t n = ppGachiSaveWrite(st, "standin", buf, sizeof(buf));
  CHECK(n > 0 && n <= PP_GACHI_SAVE_MAX);
  CHECK(buf[0] == 2);
  PpGachiState out;
  CHECK(ppGachiSaveRead(buf, n, standin, out, kFresh));
  CHECK(sameState(st, out));
  CHECK(out.sanctuaryCount == PP_GACHI_SANCTUARY_CAP);
  CHECK(ppGachiDexShiny(out, 3) && !ppGachiDexShiny(out, 2));
  std::printf("gachi_save: full record is %u bytes (max %u)\n", (unsigned)n, (unsigned)PP_GACHI_SAVE_MAX);
}

static void testWriteTooSmall()
{
  PpGachiState st;
  ppGachiInit(st, 5);
  uint8_t buf[10];
  CHECK(ppGachiSaveWrite(st, "standin", buf, sizeof(buf)) == 0);
  uint8_t full[PP_GACHI_SAVE_MAX];
  size_t n = ppGachiSaveWrite(st, "standin", full, sizeof(full));
  CHECK(ppGachiSaveWrite(st, "standin", full, n - 1) == 0);
  CHECK(ppGachiSaveWrite(st, "standin", full, n) == n);
}

static void testDamagedShortAndEmpty()
{
  PpGachiState st;
  fillFull(st);
  uint8_t buf[PP_GACHI_SAVE_MAX];
  size_t n = ppGachiSaveWrite(st, "standin", buf, sizeof(buf));
  PpGachiState out;

  std::memset(&out, 0x77, sizeof(out));
  CHECK(!ppGachiSaveRead(buf, 0, standin, out, kFresh));
  CHECK(isFresh(out));

  std::memset(&out, 0x77, sizeof(out));
  CHECK(!ppGachiSaveRead(nullptr, 0, standin, out, kFresh));
  CHECK(isFresh(out));

  for (size_t cut = 1; cut <= 6; ++cut) {
    std::memset(&out, 0x77, sizeof(out));
    CHECK(!ppGachiSaveRead(buf, n - cut, standin, out, kFresh));
    CHECK(isFresh(out));
  }

  uint8_t bad[PP_GACHI_SAVE_MAX];
  std::memcpy(bad, buf, n);
  bad[n - 1] ^= 0x01;
  std::memset(&out, 0x77, sizeof(out));
  CHECK(!ppGachiSaveRead(bad, n, standin, out, kFresh));
  CHECK(isFresh(out));

  // A flipped payload byte with the old checksum.
  std::memcpy(bad, buf, n);
  bad[20] ^= 0x10;
  std::memset(&out, 0x77, sizeof(out));
  CHECK(!ppGachiSaveRead(bad, n, standin, out, kFresh));
  CHECK(isFresh(out));

  // N claims more than the data holds, checksum otherwise valid for the bytes given.
  std::memcpy(bad, buf, n);
  bad[1] = (uint8_t)(bad[1] + 20);
  refix(bad, n);
  std::memset(&out, 0x77, sizeof(out));
  CHECK(!ppGachiSaveRead(bad, n, standin, out, kFresh));
  CHECK(isFresh(out));

  // N huge.
  std::memcpy(bad, buf, n);
  bad[1] = 0xFF;
  bad[2] = 0xFF;
  refix(bad, n);
  std::memset(&out, 0x77, sizeof(out));
  CHECK(!ppGachiSaveRead(bad, n, standin, out, kFresh));
  CHECK(isFresh(out));

  // A pack that is not ok reads nothing.
  PpPack broken;
  ppPackClear(broken);
  std::memset(&out, 0x77, sizeof(out));
  CHECK(!ppGachiSaveRead(buf, n, broken, out, kFresh));
  CHECK(isFresh(out));
}

static void testVersionOneRecordIsRefused()
{
  PpGachiState st;
  fillFull(st);
  uint8_t buf[PP_GACHI_SAVE_MAX];
  size_t n = ppGachiSaveWrite(st, "standin", buf, sizeof(buf));
  buf[0] = 1;
  refix(buf, n);
  PpGachiState out;
  std::memset(&out, 0x77, sizeof(out));
  CHECK(!ppGachiSaveRead(buf, n, standin, out, kFresh));
  CHECK(isFresh(out));
  buf[0] = 3;
  refix(buf, n);
  CHECK(!ppGachiSaveRead(buf, n, standin, out, kFresh));
  CHECK(isFresh(out));
}

static void testAnotherPacksRecordIsRefused()
{
  PpGachiState st;
  fillFull(st);
  uint8_t buf[PP_GACHI_SAVE_MAX];
  size_t n = ppGachiSaveWrite(st, "trio", buf, sizeof(buf));
  CHECK(n > 0);
  PpGachiState out;
  std::memset(&out, 0x77, sizeof(out));
  CHECK(!ppGachiSaveRead(buf, n, standin, out, kFresh));
  CHECK(isFresh(out));
  // An id that only differs by being a prefix is another pack too.
  n = ppGachiSaveWrite(st, "standi", buf, sizeof(buf));
  CHECK(!ppGachiSaveRead(buf, n, standin, out, kFresh));
  CHECK(isFresh(out));
  n = ppGachiSaveWrite(st, "standin", buf, sizeof(buf));
  CHECK(ppGachiSaveRead(buf, n, standin, out, kFresh));
}

static void testPetWhoseCreatureIsGone()
{
  PpGachiState st;
  ppGachiInit(st, 5);
  st.hasPet = true;
  st.petDex = 9;
  st.petShiny = true;
  st.nutrition = 3;
  st.happiness = 2;
  st.experience = 1;
  st.petBattlesWon = 40;
  st.arrivalPending = true;
  st.berries = 4;
  ppGachiDexMark(st, 1, true);
  st.sanctuaryCount = 1;
  st.sanctuary[0].dex = 3;
  st.sanctuary[0].battlesWon = 7;
  uint8_t buf[PP_GACHI_SAVE_MAX];
  size_t n = ppGachiSaveWrite(st, "standin", buf, sizeof(buf));
  PpGachiState out;
  CHECK(ppGachiSaveRead(buf, n, standin, out, kFresh));
  CHECK(!out.hasPet);
  CHECK(out.nutrition == 0 && out.happiness == 0 && out.experience == 0);
  CHECK(!out.arrivalPending && out.petBattlesWon == 0 && !out.petShiny);
  CHECK(out.berries == 4);
  CHECK(out.sanctuaryCount == 1 && out.sanctuary[0].dex == 3 && out.sanctuary[0].battlesWon == 7);
  CHECK(ppGachiDexRaised(out, 1) && ppGachiDexShiny(out, 1));
  CHECK(invariantsHold(out, standin));
}

static void testOpponentsAndRetiredOfGoneCreaturesAreDropped()
{
  PpGachiState st;
  ppGachiInit(st, 5);
  st.opponentCount = 4;
  st.opponents[0] = 4;
  st.opponents[1] = 77;
  st.opponents[2] = 6;
  st.opponents[3] = 200;
  st.sanctuaryCount = 4;
  st.sanctuary[0] = {1, false, 3};
  st.sanctuary[1] = {250, true, 9};
  st.sanctuary[2] = {4, true, 5};
  st.sanctuary[3] = {7, false, 1};
  uint8_t buf[PP_GACHI_SAVE_MAX];
  size_t n = ppGachiSaveWrite(st, "standin", buf, sizeof(buf));
  PpGachiState out;
  CHECK(ppGachiSaveRead(buf, n, standin, out, kFresh));
  CHECK(out.opponentCount == 2 && out.opponents[0] == 4 && out.opponents[1] == 6);
  CHECK(out.opponents[2] == 0 && out.opponents[3] == 0);
  CHECK(out.sanctuaryCount == 2);
  CHECK(out.sanctuary[0].dex == 1 && out.sanctuary[1].dex == 4 && out.sanctuary[1].shiny);
  CHECK(invariantsHold(out, standin));
}

static void testDexBitsOutsideThePackAreCleared()
{
  PpGachiState st;
  ppGachiInit(st, 5);
  for (uint16_t id = 1; id <= 255; ++id) {
    ppGachiDexMark(st, (uint8_t)id, (id % 2) == 0);
  }
  uint8_t buf[PP_GACHI_SAVE_MAX];
  size_t n = ppGachiSaveWrite(st, "standin", buf, sizeof(buf));
  PpGachiState out;
  CHECK(ppGachiSaveRead(buf, n, standin, out, kFresh));
  CHECK(ppGachiDexRaisedCount(out, standin) == 6);
  for (uint8_t id = 1; id <= 6; ++id) {
    CHECK(ppGachiDexRaised(out, id));
    CHECK(ppGachiDexShiny(out, id) == ((id % 2) == 0));
  }
  CHECK(!ppGachiDexRaised(out, 7) && !ppGachiDexRaised(out, 255) && !ppGachiDexShiny(out, 8));
  CHECK(invariantsHold(out, standin));
}

// Payload layout offsets (see the header): 8 bytes of pack id first.
enum {
  O_HASPET = 8, O_DEX = 9, O_SHINY = 10, O_NUT = 11, O_HAP = 12, O_EXP = 13, O_WON = 14, O_ARR = 16,
  O_BERRIES = 17, O_OPPCOUNT = 18, O_OPP = 19, O_RAISED = 24, O_DSHINY = 56, O_RNG = 88,
  O_SANCCOUNT = 92, O_SANC = 93
};

static void testOutOfRangeMadeSafe()
{
  PpGachiState st;
  fillFull(st);
  uint8_t buf[PP_GACHI_SAVE_MAX];
  size_t n = ppGachiSaveWrite(st, "standin", buf, sizeof(buf));
  uint8_t* p = buf + 3;
  p[O_BERRIES] = 99;
  p[O_OPPCOUNT] = 9;
  p[O_NUT] = 200;
  p[O_HAP] = 200;
  p[O_EXP] = 3;
  p[O_OPP + 1] = 77;
  p[O_SANCCOUNT] = 60;
  p[O_RNG] = p[O_RNG + 1] = p[O_RNG + 2] = p[O_RNG + 3] = 0;
  p[O_RAISED + 31] = 0xFF;
  p[O_DSHINY + 31] = 0xFF;
  refix(buf, n);
  PpGachiState out;
  CHECK(ppGachiSaveRead(buf, n, standin, out, kFresh));
  CHECK(out.berries == PP_GACHI_BERRY_CAP);
  CHECK(out.opponentCount <= PP_GACHI_OPPONENT_CAP);
  CHECK(out.nutrition == ppGachiNeed(out, standin));
  CHECK(out.happiness <= ppGachiNeed(out, standin));
  CHECK(out.sanctuaryCount <= PP_GACHI_SANCTUARY_CAP);
  CHECK(out.rng == kFresh);
  CHECK(invariantsHold(out, standin));
  CHECK(out.opponentCount == 4);  // one of five dropped for id 77
}

static void testLocation()
{
  PpGachiState st;
  ppGachiInit(st, 5);
  CHECK(st.location == 0);
  st.location = 4;
  uint8_t buf[PP_GACHI_SAVE_MAX];
  size_t n = ppGachiSaveWrite(st, "standin", buf, sizeof(buf));
  PpGachiState out;
  CHECK(ppGachiSaveRead(buf, n, standin, out, kFresh));
  CHECK(out.location == 4);
  // A record from before the location: the same payload less its last byte. The meadow.
  uint8_t old[PP_GACHI_SAVE_MAX];
  size_t payload = n - 5;
  size_t m = seal(PP_GACHI_SAVE_VERSION, buf + 3, payload - 1, old);
  CHECK(ppGachiSaveRead(old, m, standin, out, kFresh));
  CHECK(out.location == 0);
  CHECK(out.rng == st.rng);
  // Out of range: the meadow.
  buf[3 + payload - 1] = 200;
  refix(buf, n);
  CHECK(ppGachiSaveRead(buf, n, standin, out, kFresh));
  CHECK(out.location == 0);
}

static void testOlderShortRecord()
{
  // Pack id, then the pet fields up to berries.
  uint8_t payload[18] = {'s', 't', 'a', 'n', 'd', 'i', 'n', 0, 1, 1, 0, 2, 1, 1, 0, 0, 0, 7};
  uint8_t rec[48];
  size_t n = seal(PP_GACHI_SAVE_VERSION, payload, sizeof(payload), rec);
  PpGachiState out;
  CHECK(ppGachiSaveRead(rec, n, standin, out, kFresh));
  CHECK(out.hasPet && out.petDex == 1);
  CHECK(out.berries == 7);
  CHECK(out.opponentCount == 0);
  CHECK(ppGachiDexEmpty(out));
  CHECK(out.sanctuaryCount == 0);
  CHECK(out.rng == kFresh);
  CHECK(invariantsHold(out, standin));

  // Not even the whole pack id.
  CHECK(!ppGachiSaveRead(rec, seal(PP_GACHI_SAVE_VERSION, payload, 5, rec), standin, out, kFresh));
  CHECK(isFresh(out));
}

static void testSanctuaryCountPastData()
{
  PpGachiState st;
  ppGachiInit(st, 5);
  st.sanctuaryCount = 2;
  st.sanctuary[0] = {1, false, 3};
  st.sanctuary[1] = {4, true, 9};
  uint8_t buf[PP_GACHI_SAVE_MAX];
  size_t n = ppGachiSaveWrite(st, "standin", buf, sizeof(buf));
  buf[3 + O_SANCCOUNT] = 5;
  refix(buf, n);
  PpGachiState out;
  CHECK(ppGachiSaveRead(buf, n, standin, out, kFresh));
  CHECK(out.sanctuaryCount == 2);
  CHECK(out.sanctuary[1].dex == 4 && out.sanctuary[1].shiny && out.sanctuary[1].battlesWon == 9);
  CHECK(invariantsHold(out, standin));
}

// Flip every byte of a valid record every way, re-checksum, read: the result must
// always satisfy the invariants and a short or inflated length must never read past len.
static void testFuzzFlips()
{
  PpGachiState st;
  fillFull(st);
  uint8_t base[PP_GACHI_SAVE_MAX];
  size_t n = ppGachiSaveWrite(st, "standin", base, sizeof(base));
  CHECK(n > 0);
  int accepted = 0;
  for (size_t i = 0; i < n - 2; ++i) {
    for (int v = 0; v < 256; ++v) {
      uint8_t rec[PP_GACHI_SAVE_MAX];
      std::memcpy(rec, base, n);
      rec[i] = (uint8_t)v;
      refix(rec, n);
      PpGachiState out;
      std::memset(&out, 0x77, sizeof(out));
      bool ok = ppGachiSaveRead(rec, n, standin, out, kFresh);
      if (ok) {
        ++accepted;
      } else {
        CHECK(isFresh(out));
      }
      CHECK(invariantsHold(out, standin));
    }
  }
  CHECK(accepted > 0);
  for (size_t len = 0; len <= n; ++len) {
    PpGachiState out;
    ppGachiSaveRead(base, len, standin, out, kFresh);
    CHECK(invariantsHold(out, standin));
  }
  for (size_t m = 0; m < n - 5; ++m) {
    uint8_t rec[PP_GACHI_SAVE_MAX];
    size_t len = seal(PP_GACHI_SAVE_VERSION, base + 3, m, rec);
    PpGachiState out;
    ppGachiSaveRead(rec, len, standin, out, kFresh);
    CHECK(invariantsHold(out, standin));
  }
}

int main()
{
  standin = loadPack(0, "standin");
  testLocation();
  testRoundTripFresh();
  testRoundTripKeepsEveryField();
  testWriteTooSmall();
  testDamagedShortAndEmpty();
  testVersionOneRecordIsRefused();
  testAnotherPacksRecordIsRefused();
  testPetWhoseCreatureIsGone();
  testOpponentsAndRetiredOfGoneCreaturesAreDropped();
  testDexBitsOutsideThePackAreCleared();
  testOutOfRangeMadeSafe();
  testOlderShortRecord();
  testSanctuaryCountPastData();
  testFuzzFlips();
  if (failures == 0) {
    std::printf("gachi_save: all passed\n");
    return 0;
  }
  std::printf("gachi_save: %d failure(s)\n", failures);
  return 1;
}
