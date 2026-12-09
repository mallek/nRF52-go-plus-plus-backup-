#include "pp_gachi_files.h"
#include <Arduino.h>
#include <string.h>
#include <Adafruit_LittleFS.h>
#include <InternalFileSystem.h>

#include "pp_diag.h"
#include "pp_gachi.h"
#include "pp_gachi_baked.h"
#include "pp_gachi_sprites.h"
#include "pp_gachi_save.h"
#include "pp_gachi_session.h"
#include "pp_gachi_tuning.h"
#include "pp_settings.h"

using namespace Adafruit_LittleFS_Namespace;

namespace {

static PpGachiSession session;
static bool sessionReady = false;
// What the last catcher event granted; the display reads it to tell a spin whose
// berry did not fit.
static PpGachiGrant lastGrant = PP_GACHI_GRANT_NONE;

static uint32_t hardwareSeed()
{
  uint32_t seed = NRF_FICR->DEVICEID[0] ^ (NRF_FICR->DEVICEID[1] * 2654435761u);
  seed ^= micros();
  return seed == 0 ? 1u : seed;
}

// soon: a menu action, saved when the screen goes dark. Otherwise a catcher grant, saved
// with the 30 minute batch.
static void markDirty(bool soon)
{
  ppSessionMarkDirty(session, millis(), soon);
}

// The pack whose save was read from an older layout and still has to be written in
// today's; "" when none.
static char convertPack[PP_PACK_ID_MAX + 1] = "";

static const PpPack* packById(const char* packId)
{
  for (uint8_t i = 0; i < session.packCount; i++) {
    if (strcmp(session.packs[i].id, packId) == 0) {
      return &session.packs[i];
    }
  }
  return nullptr;
}

// The internal file system, for pp_gachi_files (which decides what is read and replaced).
static bool fsExists(void*, const char* path)
{
  return InternalFS.exists(path);
}

static bool fsRemove(void*, const char* path)
{
  return InternalFS.remove(path);
}

static bool fsRename(void*, const char* from, const char* to)
{
  return InternalFS.rename(from, to);
}

static int fsRead(void*, const char* path, uint8_t* out, size_t cap)
{
  int n = -1;
  File file(InternalFS);
  if (file.open(path, FILE_O_READ)) {
    n = file.read(out, cap);
    file.close();
  }
  return n;
}

static bool fsWrite(void*, const char* path, const uint8_t* data, size_t n)
{
  File file(InternalFS);
  if (!file.open(path, FILE_O_WRITE)) {
    return false;
  }
  const size_t written = file.write(data, n);
  file.close();
  return written == n;
}

static const PpSaveFs kFs = {fsExists, fsRemove, fsRename, fsRead, fsWrite, nullptr};

// A record that reads as a game of the pack: its layout version, else 0.
static uint8_t checkRecord(void*, const char* packId, const uint8_t* record, size_t n)
{
  const PpPack* pack = packById(packId);
  if (pack == nullptr) {
    return 0;
  }
  static PpGachiState check;   // not on the stack: the loop task's is small
  uint8_t version = 0;
  return ppGachiSaveRead(record, n, *pack, check, 1, &version) ? version : 0;
}

static void logNotes(const char* packId, uint8_t notes)
{
  if ((notes & PP_SAVEFILE_SET_ASIDE) != 0) {
    ppLog().print("Gachi: a save of ");
    ppLog().print(packId);
    ppLog().println(" does not read, kept as .bad");
  }
  if ((notes & PP_SAVEFILE_KEPT_OLD) != 0) {
    ppLog().print("Gachi: save of ");
    ppLog().print(packId);
    ppLog().println(" converted, the old record is kept");
  }
  if ((notes & PP_SAVEFILE_RENAME_FAILED) != 0) {
    ppLog().println("Gachi: rename failed, kept the .new file");
  }
}

// The session's store.
static size_t storeLoad(void*, const char* packId, uint8_t* out, size_t cap)
{
  uint8_t version = 0;
  uint8_t notes = 0;
  const size_t n = ppSaveFilesLoad(kFs, packId, checkRecord, nullptr, out, cap, version, notes);
  logNotes(packId, notes);
  if (n > 0 && version != PP_GACHI_SAVE_VERSION) {
    // An older record: it reads as the same game. Once this pack is the one being played it
    // is marked unsaved, and the ordinary save writes today's layout (ppGachiUpdate).
    snprintf(convertPack, sizeof(convertPack), "%s", packId);
  }
  return n;
}

static bool storeSave(void*, const char* packId, const uint8_t* record, size_t n)
{
  static uint8_t back[PP_GACHI_SAVE_MAX];   // not on the stack: the loop task's is small
  uint8_t notes = 0;
  const bool ok = ppSaveFilesStore(kFs, packId, record, n, PP_GACHI_SAVE_VERSION, back, sizeof(back), notes);
  logNotes(packId, notes);
  return ok;
}

static const PpGachiStore kStore = {storeLoad, storeSave, nullptr};

// A failed write leaves the state marked unsaved so the next flush or timer retries it.
static bool saveNow()
{
  if (!sessionReady) {
    return false;
  }
  if (ppSessionSave(session, kStore)) {
    return true;
  }
  ppLog().println("Gachi: could not save");
  // The retry comes one interval after this failure, not at once.
  ppSessionSaveFailed(session, millis());
  return false;
}

// When the game differs from the snapshot taken before an action, asks for a save soon.
// Not at once: a flash save stalls the screen and the buttons, so it waits for the screen to
// go dark (ppGachiUpdate), 10 minutes at most. The change is live in memory meanwhile, and a
// flush (disconnect, power off, identity switch) still writes it.
static void saveIfChanged(const uint8_t* before, size_t beforeLen)
{
  static uint8_t after[PP_GACHI_SAVE_MAX];   // not on the stack: the loop task's is small
  size_t n = ppGachiSaveWrite(session.game, ppSessionPack(session).id, after, sizeof(after));
  if (n != beforeLen || memcmp(before, after, n) != 0) {
    markDirty(true);
  }
}

// The record before an action, for saveIfChanged. One at a time: no action runs inside another.
static uint8_t before[PP_GACHI_SAVE_MAX];

static size_t snapshot(uint8_t* out, size_t cap)
{
  return ppGachiSaveWrite(session.game, ppSessionPack(session).id, out, cap);
}

}  // namespace

void ppGachiBegin()
{
  ppSessionInit(session);
  ppGachiSetActivePack(nullptr);
  sessionReady = false;
  for (uint8_t i = 0; i < ppGachiBakedCount(); i++) {
    PpPackSource src = ppGachiBakedSource(i);
    if (ppSessionAddPack(session, src)) {
      // A pack that opens is opened (and its CRC read) once, by the session.
      ppLog().print("Gachi: pack ");
      ppLog().print(session.packs[session.packCount - 1].id);
      ppLog().println(" ok");
    } else {
      // Refused: open once more, only to learn why (the session reports no code).
      PpPack probe;
      PpPackError err = ppPackOpen(src, probe);
      ppLog().print("Gachi: pack ");
      ppLog().print(i);
      ppLog().print(" refused (");
      ppLog().print(err == PP_PACK_OK ? 255 : static_cast<int>(err));  // 255: duplicate id or too many packs
      ppLog().println(")");
    }
  }
  if (!ppSessionStart(session, ppSettings().pack, kStore, hardwareSeed())) {
    ppLog().println("Gachi: no packs");
    return;
  }
  sessionReady = true;
  ppGachiSetActivePack(&session.packs[session.active]);
  // A game from an older save names no next form for its pet: pick it now.
  ppGachiPickNext(session.game, ppSessionPack(session));
  ppLog().print("Gachi: playing ");
  ppLog().println(session.packs[session.active].id);
}

void ppGachiOnEvent(PpFeedbackEvent event)
{
  PpGachiGrant grant = PP_GACHI_GRANT_NONE;
  if (sessionReady) {
    grant = ppGachiOnEvent(session.game, ppSessionPack(session), event, ppGachiEnabled());
  }
  lastGrant = grant;
  if (grant != PP_GACHI_GRANT_NONE) {
    markDirty(false);
  }
  if (event == PP_FEEDBACK_DISCONNECTED) {
    ppGachiFlush();
  }
}

PpGachiGrant ppGachiLastGrant()
{
  return lastGrant;
}

void ppGachiUpdate(uint32_t now, bool dark)
{
  if (sessionReady && convertPack[0] != 0) {
    // A save read from an older layout. The pack being played: unsaved, so the ordinary
    // save (and its retry interval) writes today's. Another pack's converts when played.
    if (strcmp(convertPack, ppSessionPack(session).id) == 0) {
      markDirty(true);
    }
    convertPack[0] = 0;
  }
  if (sessionReady && ppSessionSaveDue(session, now, dark)) {
    saveNow();  // a failed write restamps the session itself, so the retry comes after another interval
  }
}

void ppGachiFlush()
{
  if (sessionReady && session.dirty) {
    saveNow();
  }
}

bool ppGachiAvailable()
{
  return sessionReady;
}

bool ppGachiEnabled()
{
  return ppSettings().pokegachi && ppGachiAvailable();
}

void ppGachiSetEnabled(bool on)
{
  ppSettingsSetPokegachi(on);
  ppGachiFlush();
}

const PpGachiState& ppGachiState()
{
  return session.game;
}

bool ppGachiUnsaved()
{
  return sessionReady && session.dirty;
}

uint8_t ppGachiPackCount()
{
  return session.packCount;
}

const PpPack& ppGachiPackAt(uint8_t index)
{
  if (index < session.packCount) {
    return session.packs[index];
  }
  static PpPack none;
  ppPackClear(none);
  return none;
}

uint8_t ppGachiActivePackIndex()
{
  return session.packCount > 0 ? session.active : 0;
}

bool ppGachiSwitchPack(uint8_t index)
{
  if (!sessionReady || !ppSessionSwitch(session, index, kStore, hardwareSeed())) {
    return false;
  }
  ppSettingsSetPack(session.packs[session.active].id);
  ppGachiSetActivePack(&session.packs[session.active]);
  ppGachiPickNext(session.game, ppSessionPack(session));
  lastGrant = PP_GACHI_GRANT_NONE;
  return true;
}

bool ppGachiPackDex(uint8_t index, uint16_t& raised, uint16_t& total)
{
  return sessionReady && ppSessionDexCount(session, index, kStore, raised, total);
}

PpGachiResult ppGachiDoFeed()
{
  if (!ppGachiEnabled()) {
    return PP_GACHI_NO_PET;
  }
  size_t n = snapshot(before, sizeof(before));
  PpGachiResult r = ppGachiFeed(session.game, ppSessionPack(session));
  saveIfChanged(before, n);
  return r;
}

PpGachiResult ppGachiDoPlay()
{
  if (!ppGachiEnabled()) {
    return PP_GACHI_NO_PET;
  }
  size_t n = snapshot(before, sizeof(before));
  PpGachiResult r = ppGachiPlay(session.game, ppSessionPack(session));
  saveIfChanged(before, n);
  return r;
}

void ppGachiSetLocation(uint8_t location)
{
  if (location >= PP_GACHI_LOCATION_COUNT || location == session.game.location) {
    return;
  }
  size_t n = snapshot(before, sizeof(before));
  session.game.location = location;
  saveIfChanged(before, n);
}

PpGachiResult ppGachiDoAdvance()
{
  if (!ppGachiEnabled()) {
    return PP_GACHI_NO_PET;
  }
  size_t n = snapshot(before, sizeof(before));
  PpGachiResult r = ppGachiAdvance(session.game, ppSessionPack(session));
  saveIfChanged(before, n);
  return r;
}

bool ppGachiBattleOpponent(PpCreatureId& dex)
{
  if (!ppGachiEnabled() || !session.game.hasPet || session.game.opponentCount == 0) {
    return false;
  }
  dex = session.game.opponents[0];
  return true;
}

PpGachiPick ppGachiOpponentPick()
{
  return static_cast<PpGachiPick>(ppGachiRandom(session.game, PP_PICK_COUNT));
}

void ppGachiBattleFinish(bool won)
{
  if (!ppGachiEnabled()) {
    return;
  }
  size_t n = snapshot(before, sizeof(before));
  ppGachiBattleResult(session.game, ppSessionPack(session), won);
  saveIfChanged(before, n);
}

void ppGachiAckArrival()
{
  if (!sessionReady || !session.game.arrivalPending) {
    return;
  }
  session.game.arrivalPending = false;
  markDirty(false);
  saveNow();
}

bool ppGachiDebugSetPet(PpCreatureId creature, bool shiny)
{
  PpCreature c;
  if (!sessionReady || !session.game.hasPet || !ppPackCreatureById(ppSessionPack(session), creature, c)) {
    return false;
  }
  session.game.petDex = creature;
  session.game.petNext = 0;
  ppGachiPickNext(session.game, ppSessionPack(session));
  session.game.petShiny = shiny;
  saveNow();   // at once: the board may be switched off before the next timed save
  return true;
}

void ppGachiResetGame()
{
  if (!sessionReady) {
    return;
  }
  ppSessionResetGame(session);
  saveNow();
}
