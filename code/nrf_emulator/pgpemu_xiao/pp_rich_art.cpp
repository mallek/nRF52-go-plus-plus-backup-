#include "pp_rich_art.h"
#include "pp_diag.h"

#if PP_HAS_RICH_ART

#include <Arduino.h>
#include <Adafruit_SPIFlash.h>
#include <SdFat.h>
#include <string.h>

#include "pp_gachi_art_store.h"
#include "pp_gachi_rich.h"

namespace {

// The 2 MB chip on the XIAO Plus. The flash library does not know it by itself.
const SPIFlash_Device_t kFlashChip = {
  .total_size = (1UL << 21),
  .start_up_time_us = 5000,
  .manufacturer_id = 0x85,
  .memory_type = 0x60,
  .capacity = 0x15,
  .max_clock_speed_mhz = 55,
  .quad_enable_bit_mask = 0x02,
  .has_sector_protection = false,
  .supports_fast_read = true,
  .supports_qspi = true,
  .supports_qspi_writes = true,
  .write_status_register_split = false,
  .single_status_byte = false,
  .is_fram = false,
};

constexpr uint8_t kCmdDeepPowerDown = 0xB9;
constexpr uint8_t kCmdRelease = 0xAB;
constexpr uint32_t kBlockSize = 65536;
// The chip holds two files, a half each: the pet's and its next form's.
constexpr uint32_t kRegionSize = 2 * PP_ART_MAX_FILE;
constexpr uint8_t kPinSdCs = D6;   // the card socket on the display board, on the panel's SPI bus
constexpr uint32_t kStepBudgetMs = 4;

Adafruit_FlashTransport_QSPI flashTransport;
Adafruit_SPIFlash flash(&flashTransport);
SdFs sd;
FsFile cardFile;

bool flashUp = false;
bool cardUp = false;
bool begun = false;
bool attachTried = false;
PpArtStore store;
PpRich rich;
PpArtStoreState loggedState = PP_ARTSTORE_OFF;
char lastPath[40] = "";     // the last card file asked for, for the log
bool lastOpened = false;
char wantSet[PP_ART_SET_MAX + 1] = "";
uint16_t wantNumber = 0;
PpCreatureId wantCreature = 0;   // the pack's id of the pet, 0 = none
bool wantShiny = false;
uint8_t wantReach = 0;
uint16_t wantNext = 0;      // the art number of the form the pet evolves into, 0 = none
bool wantNextShiny = false;
bool loggedNext = false;

// The QSPI block moves whole words between word-aligned memory and word-aligned chip
// addresses, and the flash library does not make up for a caller that offers anything
// else. So everything goes through this aligned buffer, a page at a time.
alignas(4) uint8_t bounce[256];

bool flashRead(void*, uint32_t addr, void* out, uint32_t len)
{
  uint8_t* dst = static_cast<uint8_t*>(out);
  while (len > 0) {
    const uint32_t base = addr & ~3u;
    const uint32_t skip = addr - base;
    uint32_t take = sizeof(bounce) - skip;
    if (take > len) {
      take = len;
    }
    const uint32_t span = (skip + take + 3u) & ~3u;
    if (flash.readBuffer(base, bounce, span) != span) {
      return false;
    }
    memcpy(dst, bounce + skip, take);
    dst += take;
    addr += take;
    len -= take;
  }
  return true;
}

bool flashErase(void*, uint32_t addr)
{
  if (!flash.eraseBlock(addr / kBlockSize)) {
    return false;
  }
  flash.waitUntilReady();
  return true;
}

// addr is the start of a page and len at most a page (the store's contract).
bool flashProgram(void*, uint32_t addr, const void* data, uint32_t len)
{
  if ((addr & 3u) != 0 || len > sizeof(bounce)) {
    return false;
  }
  const uint32_t span = (len + 3u) & ~3u;
  memset(bounce, 0xFF, sizeof(bounce));   // unwritten flash is all ones: padding changes nothing
  memcpy(bounce, data, len);
  if (flash.writeBuffer(addr, bounce, span) != span) {
    return false;
  }
  flash.waitUntilReady();
  return true;
}

bool cardRead(void*, uint32_t offset, void* out, uint32_t len)
{
  if (!cardFile.isOpen() || !cardFile.seekSet(offset)) {
    return false;
  }
  return cardFile.read(out, len) == static_cast<int>(len);
}

// /PGACHI/<SET>/<number, four digits>.PGA, with S before the dot for the shiny.
bool cardOpen(void*, const char* set, uint16_t number, bool shiny, PpPackSource& out)
{
  char path[40];
  char folder[PP_ART_SET_MAX + 1];
  size_t n = 0;
  for (; set[n] != 0 && n < PP_ART_SET_MAX; ++n) {
    char c = set[n];
    folder[n] = (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
  }
  folder[n] = 0;
  snprintf(path, sizeof(path), "/PGACHI/%s/%04u%s.PGA", folder, static_cast<unsigned>(number), shiny ? "S" : "");
  strncpy(lastPath, path, sizeof(lastPath) - 1);
  lastOpened = false;
  cardFile.close();
  if (!cardFile.open(&sd, path, O_RDONLY)) {
    return false;
  }
  lastOpened = true;
  uint64_t size = cardFile.fileSize();
  if (size == 0 || size > PP_ART_MAX_FILE) {
    cardFile.close();
    return false;
  }
  out.read = cardRead;
  out.view = nullptr;
  out.ctx = nullptr;
  out.length = static_cast<uint32_t>(size);
  return true;
}

void cardClose(void*)
{
  cardFile.close();
}

bool startFlash()
{
  // After a System OFF the chip may still be in deep power-down: release it first.
  flashTransport.begin();
  flashTransport.runCommand(kCmdRelease);
  delay(1);
  flashTransport.end();
  return flash.begin(&kFlashChip, 1);
}

void startStore()
{
  PpArtFlash f;
  f.read = flashRead;
  f.eraseBlock = flashErase;
  f.program = flashProgram;
  f.ctx = nullptr;
  f.size = kRegionSize;
  f.blockSize = kBlockSize;
  PpArtCard c;
  c.open = cardOpen;
  c.close = cardClose;
  c.ctx = nullptr;
  ppArtStoreInit(store, flashUp ? &f : nullptr, cardUp ? &c : nullptr);
  loggedState = PP_ARTSTORE_OFF;
  loggedNext = false;
  attachTried = false;
  if (wantCreature != 0) {
    ppArtStoreWant(store, wantSet, wantNumber, wantShiny, wantNext, wantNextShiny);
  }
}

void logState()
{
  const bool next = ppArtStoreNextReady(store);
  if (next != loggedNext) {
    loggedNext = next;
    if (next) {
      ppLog().print("Rich art: next form ");
      ppLog().print(wantNext);
      ppLog().println(" on the chip too");
    }
  }
  if (store.state == loggedState) {
    return;
  }
  const PpArtStoreState was = loggedState;
  loggedState = store.state;
  (void)was;
  if (store.state == PP_ARTSTORE_READY) {
    ppLog().print("Rich art: ready, ");
    ppLog().print(store.readyCopied ? "copied from the card" : "already on the chip");
    ppLog().print(", ");
    ppLog().print(store.flashId.length);
    ppLog().println(" bytes");
  } else if (store.state == PP_ARTSTORE_NONE) {
    static const char* const kWhy[] = {"", "no flash chip", "no file", "wrong file", "chip copy bad", "copy failed"};
    ppLog().print("Rich art: none for ");
    ppLog().print(wantSet);
    ppLog().print(" ");
    ppLog().print(wantNumber);
    ppLog().print(wantShiny ? " shiny (" : " (");
    ppLog().print(kWhy[store.why]);
    ppLog().print(", looked for ");
    ppLog().print(lastPath);
    ppLog().println(lastOpened ? ", opened)" : ", not found)");
  }
}

}  // namespace

void ppRichArtBegin()
{
  ppRichInit(rich);
  flashUp = startFlash();
  // The panel driver parked the card's chip select high; the card shares the panel's bus.
  cardUp = sd.begin(SdSpiConfig(kPinSdCs, SHARED_SPI, SD_SCK_MHZ(16)));
  ppLog().print("Rich art: flash ");
  ppLog().print(flashUp ? "ok" : "missing");
  ppLog().print(", card ");
  ppLog().print(cardUp ? "ok" : "none");
  // The screen buffer and this art's buffers share the RAM: keep an eye on what is left.
  ppLog().print(", heap free ");
  ppLog().println(dbgHeapFree());
  if (cardUp) {
    ppLog().print("Rich art: card folder /PGACHI ");
    ppLog().println(sd.exists("/PGACHI") ? "found" : "missing");
  }
  begun = true;
  startStore();
}

void ppRichArtWant(PpCreatureId creature, const char* set, uint16_t number, bool shiny, uint8_t maxReach,
                   uint16_t nextNumber, bool nextShiny)
{
  if (set == nullptr || set[0] == 0) {
    creature = 0;
    set = "";
    nextNumber = 0;
  }
  if (creature == wantCreature && number == wantNumber && shiny == wantShiny && maxReach == wantReach &&
      strcmp(set, wantSet) == 0) {
    if (nextNumber != wantNext || nextShiny != wantNextShiny) {
      // Only the next form changed: the pet's art stays as it is.
      wantNext = nextNumber;
      wantNextShiny = nextShiny;
      if (begun && creature != 0) {
        ppArtStoreWant(store, wantSet, number, shiny, wantNext, wantNextShiny);
      }
    }
    return;
  }
  wantNext = nextNumber;
  wantNextShiny = nextShiny;
  strncpy(wantSet, set, PP_ART_SET_MAX);
  wantSet[PP_ART_SET_MAX] = 0;
  wantNumber = number;
  wantCreature = creature;
  wantShiny = shiny;
  wantReach = maxReach;
  ppRichDetach(rich);
  attachTried = false;
  if (!begun) {
    return;
  }
  if (creature == 0) {
    ppArtStoreWantNone(store);
  } else {
    ppArtStoreWant(store, wantSet, number, shiny, wantNext, wantNextShiny);
  }
}

bool ppRichArtUpdate()
{
  if (!begun) {
    return false;
  }
  const uint32_t t0 = millis();
  while (ppArtStoreBusy(store) && static_cast<uint32_t>(millis() - t0) < kStepBudgetMs) {
    ppArtStoreStep(store);
  }
  logState();
  if (store.state == PP_ARTSTORE_READY && !rich.on && !attachTried) {
    attachTried = true;
    if (ppRichAttach(rich, ppArtStoreSource(store), micros() | 1u, wantReach)) {
      return true;
    }
    ppLog().println("Rich art: the file has nothing this pet can stand on");
    return false;
  }
  return false;
}

void ppRichArtTimings(PpStageTimings& out)
{
  ppRichTimings(rich, out);
}

bool ppRichArtPosed(uint8_t role, bool quiet)
{
  return ppRichShown(rich, role, quiet);
}

const PpGachiAnim* ppRichArtAnim(PpCreatureId dex, bool shiny, uint8_t role, uint8_t facing, bool& mirror)
{
  if (!rich.on || wantCreature != dex || wantShiny != shiny) {
    return nullptr;
  }
  return ppRichAnim(rich, role, facing, mirror);
}

const PpGachiSprite* ppRichArtSprite()
{
  return ppRichSprite(rich);
}

const uint8_t* ppRichArtLift()
{
  return ppRichLift(rich);
}

void ppRichArtInfo(PpRichArtInfo& out)
{
  out.flash = flashUp;
  out.card = cardUp;
  out.state = 1;
  if (!store.wanted || store.state == PP_ARTSTORE_OFF) {
    out.state = 0;
  } else if (store.state == PP_ARTSTORE_READY) {
    out.state = 2;
  } else if (store.state == PP_ARTSTORE_NONE) {
    out.state = 3;
  }
  out.number = store.number;
  out.shiny = store.shiny;
  out.nextNumber = store.nextNumber;
  out.nextReady = ppArtStoreNextReady(store);
}

bool ppRichArtOn()
{
  return rich.on;
}

uint32_t ppRichArtRolesHad()
{
  return ppRichRolesHad(rich);
}

bool ppRichArtPrefer(uint8_t role, const char* name)
{
  return ppRichPrefer(rich, static_cast<PpAnimRole>(role), name);
}

void ppRichArtReseed(uint32_t seed)
{
  ppRichReseed(rich, seed);
}

void ppRichArtPowerDown()
{
  if (!begun) {
    return;
  }
  ppRichDetach(rich);
  cardFile.close();
  if (flashUp) {
    flash.waitUntilReady();
    flashTransport.runCommand(kCmdDeepPowerDown);
    flashTransport.end();
    flashUp = false;
  }
}

void ppRichArtResume()
{
  if (!begun) {
    return;
  }
  flashUp = startFlash();
  startStore();
}

#else

void ppRichArtBegin() {}
void ppRichArtWant(PpCreatureId, const char*, uint16_t, bool, uint8_t, uint16_t, bool) {}
bool ppRichArtUpdate()
{
  return false;
}
void ppRichArtTimings(PpStageTimings& out)
{
  for (uint8_t i = 0; i < PP_ROLE_COUNT; ++i) {
    out.role[i].frames = 0;
    out.role[i].ms = nullptr;
  }
}
bool ppRichArtPosed(uint8_t, bool)
{
  return false;
}
const PpGachiAnim* ppRichArtAnim(uint8_t, bool, uint8_t, uint8_t, bool&)
{
  return nullptr;
}
const PpGachiSprite* ppRichArtSprite()
{
  return nullptr;
}
const uint8_t* ppRichArtLift()
{
  return nullptr;
}
void ppRichArtInfo(PpRichArtInfo& out)
{
  out = PpRichArtInfo();
}
bool ppRichArtOn()
{
  return false;
}
uint32_t ppRichArtRolesHad()
{
  return 0;
}
bool ppRichArtPrefer(uint8_t, const char*)
{
  return false;
}
void ppRichArtReseed(uint32_t) {}
void ppRichArtPowerDown() {}
void ppRichArtResume() {}

#endif
