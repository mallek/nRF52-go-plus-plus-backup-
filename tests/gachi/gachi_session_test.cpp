// Host tests for pp_gachi_session. Run from tests/gachi (fixtures are ../packs/*.pgpk):
//   bash tests/run.sh gachisession
// Stand-in ids: 1 DOT -> 2 BLOB -> 3 GLOB, 4 PIP -> 5 POP, 6 NUB. Trio has ids 1..3.

#include <cstdio>
#include <cstring>

#include "pack_file.h"
#include "pp_gachi_logic.h"
#include "pp_gachi_pack.h"
#include "pp_gachi_save.h"
#include "pp_gachi_session.h"

static int failures = 0;

#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) {                                                     \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);      \
      ++failures;                                                      \
    }                                                                  \
  } while (0)

static const uint32_t kSeed = 0x1234ABCDu;

// ---- an in-memory store with four slots keyed by pack id ----

struct MemStore {
  struct Slot {
    bool used;
    char id[PP_PACK_ID_MAX + 1];
    uint8_t rec[PP_GACHI_SAVE_MAX];
    size_t n;
  };
  Slot slots[4];
  bool failSave;
  int loads, saves;
  char log[16][16];   // "L:<id>" and "S:<id>"
  int logCount;
};


static MemStore::Slot* findSlot(MemStore* m, const char* id, bool create)
{
  for (int i = 0; i < 4; ++i) {
    if (m->slots[i].used && std::strcmp(m->slots[i].id, id) == 0) {
      return &m->slots[i];
    }
  }
  if (!create) {
    return nullptr;
  }
  for (int i = 0; i < 4; ++i) {
    if (!m->slots[i].used) {
      m->slots[i].used = true;
      std::strcpy(m->slots[i].id, id);
      m->slots[i].n = 0;
      return &m->slots[i];
    }
  }
  return nullptr;
}

static void logCall(MemStore* m, char kind, const char* id)
{
  if (m->logCount < 16) {
    std::snprintf(m->log[m->logCount], sizeof(m->log[0]), "%c:%s", kind, id);
    ++m->logCount;
  }
}

static size_t memLoad(void* ctx, const char* id, uint8_t* out, size_t cap)
{
  MemStore* m = static_cast<MemStore*>(ctx);
  ++m->loads;
  logCall(m, 'L', id);
  MemStore::Slot* s = findSlot(m, id, false);
  if (s == nullptr || s->n == 0 || s->n > cap) {
    return 0;
  }
  std::memcpy(out, s->rec, s->n);
  return s->n;
}

static bool memSave(void* ctx, const char* id, const uint8_t* rec, size_t n)
{
  MemStore* m = static_cast<MemStore*>(ctx);
  ++m->saves;
  logCall(m, 'S', id);
  if (m->failSave) {
    return false;
  }
  MemStore::Slot* s = findSlot(m, id, true);
  if (s == nullptr || n > sizeof(s->rec)) {
    return false;
  }
  std::memcpy(s->rec, rec, n);
  s->n = n;
  return true;
}

static void storeInit(MemStore& m)
{
  std::memset(&m, 0, sizeof(m));
}

static PpGachiStore asStore(MemStore& m)
{
  PpGachiStore st;
  st.load = memLoad;
  st.save = memSave;
  st.ctx = &m;
  return st;
}

// ---- helpers ----

static PpPackSource fixture(uint8_t slot, const char* name)
{
  char path[64];
  std::snprintf(path, sizeof(path), "../packs/%s.pgpk", name);
  return testPackSource(slot, path);
}

// Opens the named fixtures, in order, into a session (slot index = position).
static void build(PpGachiSession& s, const char* a, const char* b = nullptr, const char* c = nullptr, const char* d = nullptr)
{
  ppSessionInit(s);
  const char* names[4] = { a, b, c, d };
  for (uint8_t i = 0; i < 4; ++i) {
    if (names[i] != nullptr) {
      if (!ppSessionAddPack(s, fixture(i, names[i]))) {
        std::printf("FAIL: cannot add pack %s\n", names[i]);
        ++failures;
      }
    }
  }
}

static size_t gameBytes(const PpGachiSession& s, uint8_t* out)
{
  return ppGachiSaveWrite(s.game, s.packs[s.active].id, out, PP_GACHI_SAVE_MAX);
}

static void spin(PpGachiSession& s, int times)
{
  for (int i = 0; i < times; ++i) {
    ppGachiOnEvent(s.game, ppSessionPack(s), PP_FEEDBACK_POKESTOP_SPUN, true);
  }
  s.dirty = true;
}

static void catchOnce(PpGachiSession& s)
{
  ppGachiOnEvent(s.game, ppSessionPack(s), PP_FEEDBACK_CAUGHT, true);
  s.dirty = true;
}

// ---- tests ----

static void testStartPicksWantedElseFirst()
{
  MemStore m; storeInit(m);
  PpGachiStore st = asStore(m);
  PpGachiSession s;
  build(s, "standin", "trio");
  CHECK(ppSessionStart(s, "trio", st, kSeed));
  CHECK(s.active == 1);
  CHECK(std::strcmp(ppSessionPack(s).id, "trio") == 0);
  CHECK(ppSessionStart(s, "gone", st, kSeed));
  CHECK(s.active == 0);
  CHECK(ppSessionStart(s, "", st, kSeed));
  CHECK(s.active == 0);
  CHECK(ppSessionStart(s, nullptr, st, kSeed));
  CHECK(s.active == 0);
  CHECK(!s.dirty);

  PpGachiSession none;
  ppSessionInit(none);
  CHECK(!ppSessionStart(none, "standin", st, kSeed));
  CHECK(!ppSessionPack(none).ok);
  CHECK(!ppSessionSave(none, st));
}

static void testStartLoadsTheStoredGame()
{
  MemStore m; storeInit(m);
  PpGachiStore st = asStore(m);
  PpGachiSession s;
  build(s, "standin", "trio");
  CHECK(ppSessionStart(s, "standin", st, kSeed));
  spin(s, 3);
  CHECK(ppSessionSave(s, st));
  CHECK(!s.dirty);
  PpGachiSession t;
  build(t, "standin", "trio");
  CHECK(ppSessionStart(t, "standin", st, 99));
  CHECK(t.game.berries == 3);
  CHECK(!t.dirty);
}

static void testAddRefusesBadFullAndDuplicate()
{
  PpGachiSession s;
  ppSessionInit(s);
  uint8_t junk[10] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10 };
  CHECK(!ppSessionAddPack(s, ppPackMemorySource(junk, sizeof(junk))));
  CHECK(s.packCount == 0);
  CHECK(ppSessionAddPack(s, fixture(0, "standin")));
  CHECK(!ppSessionAddPack(s, fixture(1, "standin")));
  CHECK(s.packCount == 1);
  CHECK(ppSessionAddPack(s, fixture(1, "trio")));
  CHECK(ppSessionAddPack(s, fixture(2, "odd")));
  CHECK(ppSessionAddPack(s, fixture(3, "solo")));
  CHECK(s.packCount == 4);
  CHECK(!ppSessionAddPack(s, fixture(4, "limit")));
  CHECK(s.packCount == 4);
}

static void testSwitchKeepsBothGames()
{
  MemStore m; storeInit(m);
  PpGachiStore st = asStore(m);
  PpGachiSession s;
  build(s, "standin", "trio");
  CHECK(ppSessionStart(s, "standin", st, kSeed));
  catchOnce(s);
  spin(s, 3);
  CHECK(s.game.hasPet && s.game.berries == 3);
  uint8_t standinBefore[PP_GACHI_SAVE_MAX];
  size_t standinLen = gameBytes(s, standinBefore);

  CHECK(ppSessionSwitch(s, 1, st, kSeed));
  CHECK(s.active == 1);
  CHECK(!s.dirty);
  CHECK(!s.game.hasPet);
  CHECK(s.game.berries == 0);

  catchOnce(s);
  spin(s, 1);
  CHECK(s.game.hasPet && s.game.berries == 1);
  uint8_t trioBefore[PP_GACHI_SAVE_MAX];
  size_t trioLen = gameBytes(s, trioBefore);

  CHECK(ppSessionSwitch(s, 0, st, kSeed));
  uint8_t standinAfter[PP_GACHI_SAVE_MAX];
  size_t standinAfterLen = gameBytes(s, standinAfter);
  CHECK(standinAfterLen == standinLen);
  CHECK(std::memcmp(standinAfter, standinBefore, standinLen) == 0);
  CHECK(s.game.hasPet && s.game.berries == 3);

  CHECK(ppSessionSwitch(s, 1, st, kSeed));
  uint8_t trioAfter[PP_GACHI_SAVE_MAX];
  size_t trioAfterLen = gameBytes(s, trioAfter);
  CHECK(trioAfterLen == trioLen);
  CHECK(std::memcmp(trioAfter, trioBefore, trioLen) == 0);
  CHECK(s.game.hasPet && s.game.berries == 1);
}

static void testSwitchSavesBeforeItLoads()
{
  MemStore m; storeInit(m);
  PpGachiStore st = asStore(m);
  PpGachiSession s;
  build(s, "standin", "trio");
  CHECK(ppSessionStart(s, "standin", st, kSeed));
  m.logCount = 0;
  CHECK(ppSessionSwitch(s, 1, st, kSeed));
  CHECK(m.logCount == 2);
  CHECK(std::strcmp(m.log[0], "S:standin") == 0);
  CHECK(std::strcmp(m.log[1], "L:trio") == 0);
}

static void testSwitchDoesNotHappenWhenTheSaveFails()
{
  MemStore m; storeInit(m);
  PpGachiStore st = asStore(m);
  PpGachiSession s;
  build(s, "standin", "trio");
  CHECK(ppSessionStart(s, "standin", st, kSeed));
  catchOnce(s);
  spin(s, 2);
  uint8_t before[PP_GACHI_SAVE_MAX];
  size_t n = gameBytes(s, before);
  m.failSave = true;
  m.loads = 0;
  CHECK(!ppSessionSwitch(s, 1, st, kSeed));
  CHECK(s.active == 0);
  CHECK(s.dirty);
  CHECK(m.loads == 0);          // the incoming game was never read
  uint8_t after[PP_GACHI_SAVE_MAX];
  CHECK(gameBytes(s, after) == n);
  CHECK(std::memcmp(before, after, n) == 0);
  // once the store works again the switch goes through and nothing was lost
  m.failSave = false;
  CHECK(ppSessionSwitch(s, 1, st, kSeed));
  CHECK(ppSessionSwitch(s, 0, st, kSeed));
  CHECK(s.game.berries == 2 && s.game.hasPet);
}

static void testSwitchToActiveOrBadIndexIsNothing()
{
  MemStore m; storeInit(m);
  PpGachiStore st = asStore(m);
  PpGachiSession s;
  build(s, "standin", "trio");
  CHECK(ppSessionStart(s, "standin", st, kSeed));
  spin(s, 1);
  m.loads = 0;
  m.saves = 0;
  CHECK(!ppSessionSwitch(s, 0, st, kSeed));
  CHECK(!ppSessionSwitch(s, 2, st, kSeed));
  CHECK(!ppSessionSwitch(s, 255, st, kSeed));
  CHECK(m.loads == 0 && m.saves == 0);
  CHECK(s.active == 0 && s.dirty && s.game.berries == 1);
}

static void testGrantsReachOnlyTheActivePack()
{
  MemStore m; storeInit(m);
  PpGachiStore st = asStore(m);
  PpGachiSession s;
  build(s, "standin", "trio");
  CHECK(ppSessionStart(s, "standin", st, kSeed));
  catchOnce(s);
  spin(s, 3);
  uint16_t raised = 9, total = 0;
  CHECK(ppSessionDexCount(s, 1, st, raised, total));
  CHECK(raised == 0 && total == 3);
  CHECK(findSlot(&m, "trio", false) == nullptr);   // nothing was written for trio
  CHECK(ppSessionSave(s, st));
  CHECK(findSlot(&m, "trio", false) == nullptr);
  CHECK(ppSessionDexCount(s, 1, st, raised, total));
  CHECK(raised == 0 && total == 3);
}

static void testResetWipesOnlyTheActivePack()
{
  MemStore m; storeInit(m);
  PpGachiStore st = asStore(m);
  PpGachiSession s;
  build(s, "standin", "trio");
  CHECK(ppSessionStart(s, "standin", st, kSeed));
  catchOnce(s);
  spin(s, 3);
  CHECK(ppSessionSwitch(s, 1, st, kSeed));
  catchOnce(s);
  spin(s, 2);
  CHECK(ppSessionSwitch(s, 0, st, kSeed));
  MemStore::Slot* trio = findSlot(&m, "trio", false);
  CHECK(trio != nullptr);
  uint8_t trioRec[PP_GACHI_SAVE_MAX];
  size_t trioLen = trio->n;
  std::memcpy(trioRec, trio->rec, trioLen);

  m.saves = 0;
  s.dirty = false;
  ppSessionResetGame(s);
  CHECK(s.dirty);
  CHECK(m.saves == 0);          // the reset itself does not touch the store
  CHECK(!s.game.hasPet && s.game.berries == 0);
  CHECK(ppGachiDexEmpty(s.game));
  CHECK(ppSessionSave(s, st));
  CHECK(trio->n == trioLen);
  CHECK(std::memcmp(trio->rec, trioRec, trioLen) == 0);

  CHECK(ppSessionSwitch(s, 1, st, kSeed));
  CHECK(s.game.hasPet && s.game.berries == 2);
}

static void testDexCount()
{
  MemStore m; storeInit(m);
  PpGachiStore st = asStore(m);
  PpGachiSession s;
  build(s, "standin", "trio", "solo");
  CHECK(ppSessionStart(s, "standin", st, kSeed));
  uint16_t raised = 9, total = 9;
  // a pack with no record: raised 0, total = creatureCount
  CHECK(ppSessionDexCount(s, 1, st, raised, total));
  CHECK(raised == 0 && total == s.packs[1].creatureCount && total == 3);
  CHECK(ppSessionDexCount(s, 2, st, raised, total));
  CHECK(raised == 0 && total == 1);
  // the active pack counts the live game even when dirty
  catchOnce(s);
  CHECK(s.dirty);
  CHECK(ppSessionDexCount(s, 0, st, raised, total));
  CHECK(raised == 1 && total == s.packs[0].creatureCount);
  CHECK(m.saves == 0);
  // the other pack reads its record
  CHECK(ppSessionSwitch(s, 1, st, kSeed));
  catchOnce(s);
  CHECK(ppSessionSwitch(s, 0, st, kSeed));
  m.loads = 0;
  CHECK(ppSessionDexCount(s, 1, st, raised, total));
  CHECK(raised == 1 && total == 3);
  CHECK(m.loads == 1);
  CHECK(s.active == 0);         // peeking never changes the session
  // a record that does not read counts as none
  MemStore::Slot* trio = findSlot(&m, "trio", false);
  trio->rec[trio->n - 1] ^= 0xFF;
  CHECK(ppSessionDexCount(s, 1, st, raised, total));
  CHECK(raised == 0 && total == 3);
  // bad index
  CHECK(!ppSessionDexCount(s, 3, st, raised, total));
}

static void testPendingArrivalSurvivesASwitch()
{
  MemStore m; storeInit(m);
  PpGachiStore st = asStore(m);
  PpGachiSession s;
  build(s, "standin", "trio");
  CHECK(ppSessionStart(s, "standin", st, kSeed));
  catchOnce(s);
  CHECK(s.game.arrivalPending);
  CHECK(ppSessionSwitch(s, 1, st, kSeed));
  CHECK(!s.game.arrivalPending);
  CHECK(ppSessionSwitch(s, 0, st, kSeed));
  CHECK(s.game.arrivalPending);
  CHECK(s.game.hasPet);
}

static void testARecordOfAnotherPackUnderThisIdStartsFresh()
{
  MemStore m; storeInit(m);
  PpGachiStore st = asStore(m);
  // play trio and save it
  PpGachiSession t;
  build(t, "trio");
  CHECK(ppSessionStart(t, "trio", st, kSeed));
  catchOnce(t);
  spin(t, 4);
  CHECK(ppSessionSave(t, st));
  // copy that record under the key "standin"
  MemStore::Slot* trio = findSlot(&m, "trio", false);
  MemStore::Slot* wrong = findSlot(&m, "standin", true);
  std::memcpy(wrong->rec, trio->rec, trio->n);
  wrong->n = trio->n;

  PpGachiSession s;
  build(s, "standin", "trio");
  CHECK(ppSessionStart(s, "standin", st, kSeed));
  CHECK(!s.game.hasPet && s.game.berries == 0);
  CHECK(!s.dirty);
  uint16_t raised = 9, total = 0;
  CHECK(ppSessionDexCount(s, 0, st, raised, total));
  CHECK(raised == 0);
}

static void testSaveFailureKeepsDirty()
{
  MemStore m; storeInit(m);
  PpGachiStore st = asStore(m);
  PpGachiSession s;
  build(s, "standin");
  CHECK(ppSessionStart(s, "standin", st, kSeed));
  spin(s, 1);
  m.failSave = true;
  CHECK(!ppSessionSave(s, st));
  CHECK(s.dirty);
  m.failSave = false;
  CHECK(ppSessionSave(s, st));
  CHECK(!s.dirty);
}

// A menu action's save waits for the screen to go dark, or PP_GACHI_ACTION_SAVE_MS at most. A
// grant waits the 30 minute batch even when the screen is dark.
static void testActionSaveWaitsForDark()
{
  MemStore m; storeInit(m);
  PpGachiStore st = asStore(m);
  PpGachiSession s;
  build(s, "standin");
  CHECK(ppSessionStart(s, "standin", st, kSeed));
  CHECK(!ppSessionSaveDue(s, 0, true));          // nothing changed

  const uint32_t t0 = 1000;
  ppSessionMarkDirty(s, t0, true);
  CHECK(s.dirty && s.saveSoon);
  CHECK(!ppSessionSaveDue(s, t0 + 100, false));  // still playing
  CHECK(ppSessionSaveDue(s, t0 + 100, true));    // the screen went dark
  CHECK(!ppSessionSaveDue(s, t0 + PP_GACHI_ACTION_SAVE_MS - 1, false));
  CHECK(ppSessionSaveDue(s, t0 + PP_GACHI_ACTION_SAVE_MS, false));  // never stuck behind a lit screen

  // A second action does not push the deadline back.
  ppSessionMarkDirty(s, t0 + 5000, true);
  CHECK(s.soonSince == t0);

  CHECK(ppSessionSave(s, st));
  CHECK(!s.dirty && !s.saveSoon);
  CHECK(!ppSessionSaveDue(s, t0 + 100000, true));

  // A grant alone waits the batch, dark or not.
  ppSessionMarkDirty(s, t0, false);
  CHECK(s.dirty && !s.saveSoon);
  CHECK(!ppSessionSaveDue(s, t0 + 100, true));
  CHECK(ppSessionSaveDue(s, t0 + PP_GACHI_GRANT_SAVE_MS, false));

  // An action after a grant: soon, timed from the action, the batch still timed from the grant.
  ppSessionMarkDirty(s, t0 + 2000, true);
  CHECK(s.dirtySince == t0 && s.soonSince == t0 + 2000);
  CHECK(!ppSessionSaveDue(s, t0 + 2000 + PP_GACHI_ACTION_SAVE_MS - 1, false));
  CHECK(ppSessionSaveDue(s, t0 + 2000, true));

  // millis wraps after 49 days; the deadlines still work across it.
  ppSessionSave(s, st);
  const uint32_t nearWrap = 0xFFFFFF00u;
  ppSessionMarkDirty(s, nearWrap, true);
  CHECK(!ppSessionSaveDue(s, nearWrap + 0x200u, false));
  CHECK(ppSessionSaveDue(s, nearWrap + PP_GACHI_ACTION_SAVE_MS, false));
}

// A failed action save does not retry on every dark loop: it waits a whole grant interval.
static void testFailedSoonSaveBacksOff()
{
  MemStore m; storeInit(m);
  PpGachiStore st = asStore(m);
  PpGachiSession s;
  build(s, "standin");
  CHECK(ppSessionStart(s, "standin", st, kSeed));
  ppSessionMarkDirty(s, 1000, true);
  m.failSave = true;
  CHECK(!ppSessionSave(s, st));
  ppSessionSaveFailed(s, 1200);
  CHECK(s.dirty && !s.saveSoon);
  CHECK(!ppSessionSaveDue(s, 1300, true));
  CHECK(ppSessionSaveDue(s, 1200 + PP_GACHI_GRANT_SAVE_MS, true));
}

// Switching saves the game being left, so nothing is left waiting for the new one.
static void testSwitchClearsSoonSave()
{
  MemStore m; storeInit(m);
  PpGachiStore st = asStore(m);
  PpGachiSession s;
  build(s, "standin", "trio");
  CHECK(ppSessionStart(s, "standin", st, kSeed));
  spin(s, 1);
  ppSessionMarkDirty(s, 1000, true);
  CHECK(ppSessionSwitch(s, 1, st, kSeed));
  CHECK(!s.dirty && !s.saveSoon);
  CHECK(!ppSessionSaveDue(s, 1100, true));
}

int main()
{
  testStartPicksWantedElseFirst();
  testStartLoadsTheStoredGame();
  testAddRefusesBadFullAndDuplicate();
  testSwitchKeepsBothGames();
  testSwitchSavesBeforeItLoads();
  testSwitchDoesNotHappenWhenTheSaveFails();
  testSwitchToActiveOrBadIndexIsNothing();
  testGrantsReachOnlyTheActivePack();
  testResetWipesOnlyTheActivePack();
  testDexCount();
  testPendingArrivalSurvivesASwitch();
  testARecordOfAnotherPackUnderThisIdStartsFresh();
  testSaveFailureKeepsDirty();
  testActionSaveWaitsForDark();
  testFailedSoonSaveBacksOff();
  testSwitchClearsSoonSave();
  if (failures == 0) {
    std::printf("gachi_session: all passed\n");
    return 0;
  }
  std::printf("gachi_session: %d failure(s)\n", failures);
  return 1;
}
