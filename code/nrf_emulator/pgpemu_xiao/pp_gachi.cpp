#include <Arduino.h>
#include <string.h>
#include <Adafruit_LittleFS.h>
#include <InternalFileSystem.h>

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

// Files for a pack: /g-<pack id>.bin (the save) and /g-<pack id>.new (the save being written).
// The old /gachi.bin and /gachi.new are never touched.
static void pathFor(const char* packId, const char* ext, char* out, size_t cap)
{
  snprintf(out, cap, "/g-%s.%s", packId, ext);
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

// Reads one save file into `out`. Returns the bytes read, 0 when missing, short or not a valid
// record of this pack (the checks are the save reader's).
static size_t readFile(const char* path, const char* packId, uint8_t* out, size_t cap)
{
  const PpPack* pack = packById(packId);
  if (pack == nullptr) {
    return 0;
  }
  int n = 0;
  File file(InternalFS);
  if (file.open(path, FILE_O_READ)) {
    n = file.read(out, cap);
    file.close();
  }
  if (n <= 0) {
    return 0;
  }
  static PpGachiState check;   // not on the stack: the loop task's is small
  uint8_t version = 0;
  if (!ppGachiSaveRead(out, static_cast<size_t>(n), *pack, check, 1, &version)) {
    return 0;
  }
  if (version != PP_GACHI_SAVE_VERSION) {
    // An older record: it reads as the same game. It is written again in today's layout
    // once this pack is the one being played (ppGachiUpdate).
    snprintf(convertPack, sizeof(convertPack), "%s", packId);
  }
  return static_cast<size_t>(n);
}

// A save file that is there but does not read is set aside as /g-<pack id>.bad, so the
// fresh game that starts in its place never writes over it.
static void setAsideBad(const char* packId, const char* path)
{
  if (!InternalFS.exists(path)) {
    return;
  }
  char badPath[24];
  pathFor(packId, "bad", badPath, sizeof(badPath));
  InternalFS.remove(badPath);
  Serial.print("Gachi: save of ");
  Serial.print(packId);
  Serial.println(InternalFS.rename(path, badPath) ? " does not read, kept as .bad" : " does not read");
}

// The session's store: load gives the .bin, or the .new when the .bin is missing or bad.
static size_t storeLoad(void*, const char* packId, uint8_t* out, size_t cap)
{
  char binPath[24];
  char newPath[24];
  pathFor(packId, "bin", binPath, sizeof(binPath));
  pathFor(packId, "new", newPath, sizeof(newPath));
  size_t n = readFile(binPath, packId, out, cap);
  if (n > 0) {
    return n;
  }
  n = readFile(newPath, packId, out, cap);
  if (n > 0) {
    // Only the .new was good (a swap cut short, or a bad .bin): promote it, so the next
    // save cannot start by deleting the only good copy.
    InternalFS.remove(binPath);
    if (!InternalFS.rename(newPath, binPath)) {
      Serial.println("Gachi: rename failed, kept the .new file");
    }
  }
  if (n == 0) {
    setAsideBad(packId, binPath);
    InternalFS.remove(newPath);   // it did not read either
  }
  return n;
}

// Never destroys the last good save: the new record is complete on the .new file before
// the .bin is touched, and a load falls back to the .new file if the rename was cut short.
static bool storeSave(void*, const char* packId, const uint8_t* record, size_t n)
{
  char binPath[24];
  char newPath[24];
  pathFor(packId, "bin", binPath, sizeof(binPath));
  pathFor(packId, "new", newPath, sizeof(newPath));
  // With no .bin, the .new may hold the last good save (an earlier swap was cut short):
  // make it the .bin before the .new is written over.
  if (!InternalFS.exists(binPath) && InternalFS.exists(newPath) && !InternalFS.rename(newPath, binPath)) {
    Serial.println("Gachi: kept the .new file");
    return false;
  }
  InternalFS.remove(newPath);
  File file(InternalFS);
  if (!file.open(newPath, FILE_O_WRITE)) {
    return false;
  }
  size_t written = file.write(record, n);
  file.close();
  if (written != n) {
    InternalFS.remove(newPath);
    return false;
  }
  // Only a record that reads back the same replaces the save.
  static uint8_t back[PP_GACHI_SAVE_MAX];   // not on the stack: the loop task's is small
  size_t got = 0;
  File check(InternalFS);
  if (check.open(newPath, FILE_O_READ)) {
    int r = check.read(back, sizeof(back));
    check.close();
    got = r > 0 ? static_cast<size_t>(r) : 0;
  }
  if (got != n || memcmp(back, record, n) != 0) {
    InternalFS.remove(newPath);
    return false;
  }
  InternalFS.remove(binPath);
  if (!InternalFS.rename(newPath, binPath)) {
    Serial.println("Gachi: rename failed, kept the .new file");
    return false;
  }
  return true;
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
  Serial.println("Gachi: could not save");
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
      Serial.print("Gachi: pack ");
      Serial.print(session.packs[session.packCount - 1].id);
      Serial.println(" ok");
    } else {
      // Refused: open once more, only to learn why (the session reports no code).
      PpPack probe;
      PpPackError err = ppPackOpen(src, probe);
      Serial.print("Gachi: pack ");
      Serial.print(i);
      Serial.print(" refused (");
      Serial.print(err == PP_PACK_OK ? 255 : static_cast<int>(err));  // 255: duplicate id or too many packs
      Serial.println(")");
    }
  }
  if (!ppSessionStart(session, ppSettings().pack, kStore, hardwareSeed())) {
    Serial.println("Gachi: no packs");
    return;
  }
  sessionReady = true;
  ppGachiSetActivePack(&session.packs[session.active]);
  // A game from an older save names no next form for its pet: pick it now.
  ppGachiPickNext(session.game, ppSessionPack(session));
  Serial.print("Gachi: playing ");
  Serial.println(session.packs[session.active].id);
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
    if (strcmp(convertPack, ppSessionPack(session).id) == 0) {
      // The pack being played was read from an older save layout: write today's now.
      if (saveNow()) {
        Serial.print("Gachi: save of ");
        Serial.print(convertPack);
        Serial.println(" converted to version 3");
        convertPack[0] = 0;
      }
    } else {
      // Another pack's (its Pokedex count was looked at): it converts when it is played.
      convertPack[0] = 0;
    }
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
