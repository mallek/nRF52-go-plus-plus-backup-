#include "pp_gachi_art_store.h"

#include <string.h>

namespace {

bool slotRead(void* ctx, uint32_t offset, void* out, uint32_t len)
{
  const PpArtSlot* slot = static_cast<const PpArtSlot*>(ctx);
  return slot->flash->read(slot->flash->ctx, slot->base + offset, out, len);
}

PpPackSource slotSource(const PpArtSlot& slot, uint32_t length)
{
  PpPackSource s;
  s.read = slotRead;
  s.view = nullptr;
  s.ctx = const_cast<PpArtSlot*>(&slot);
  s.length = length;
  return s;
}

void closeCard(PpArtStore& s)
{
  if (s.cardOpen && s.hasCard && s.card.close != nullptr) {
    s.card.close(s.card.ctx);
  }
  s.cardOpen = false;
}

bool isFile(const PpArtStore& s, const PpArtId& id, uint16_t number, bool shiny)
{
  return id.number == number && id.shiny == shiny && strcmp(id.set, s.set) == 0;
}

bool slotHolds(const PpArtStore& s, uint8_t slot, uint16_t number, bool shiny)
{
  return slot < s.slotCount && s.slots[slot].has && isFile(s, s.slots[slot].id, number, shiny);
}

// What each slot says it holds. A file cut short has no first page, so it reads as nothing.
void readSlots(PpArtStore& s)
{
  for (uint8_t i = 0; i < s.slotCount; ++i) {
    s.slots[i].has = ppArtReadId(slotSource(s.slots[i], s.slotSize), s.slots[i].id) == PP_ART_OK;
  }
}

// The working phase. While the wanted file is the job, the public state follows it.
void setPhase(PpArtStore& s, PpArtStoreState phase)
{
  s.phase = phase;
  if (!s.onNext) {
    s.state = phase;
  }
}

void startNext(PpArtStore& s)
{
  s.nextReady = false;
  s.onNext = false;
  s.phase = PP_ARTSTORE_OFF;
  if (s.state != PP_ARTSTORE_READY || s.nextNumber == 0 || s.slotCount < 2) {
    return;
  }
  s.onNext = true;
  s.jobNumber = s.nextNumber;
  s.jobShiny = s.nextShiny;
  s.jobSlot = static_cast<uint8_t>(1 - s.readySlot);
  s.tries = 0;
  s.phase = PP_ARTSTORE_START;
}

// The job ends: READY or NONE.
void finish(PpArtStore& s, PpArtStoreState result, PpArtStoreWhy why = PP_ARTWHY_NOTHING)
{
  closeCard(s);
  if (s.onNext) {
    // The next form's file is a nicety: whatever became of it, the store stays READY and quiet.
    s.nextReady = result == PP_ARTSTORE_READY;
    s.onNext = false;
    s.phase = PP_ARTSTORE_OFF;
    return;
  }
  s.phase = PP_ARTSTORE_OFF;
  s.state = result;
  s.why = why;
  if (result == PP_ARTSTORE_READY) {
    s.readySlot = s.jobSlot;
    s.readyCopied = s.tries != 0;
    s.flashId = s.slots[s.jobSlot].id;
    startNext(s);
  }
}

// The card's file for the job, opened and its id read. False when there is none.
bool openCard(PpArtStore& s)
{
  if (!s.hasCard || s.card.open == nullptr) {
    return false;
  }
  if (!s.card.open(s.card.ctx, s.set, s.jobNumber, s.jobShiny, s.cardSrc)) {
    return false;
  }
  s.cardOpen = true;
  if (ppArtReadId(s.cardSrc, s.cardId) != PP_ART_OK || !isFile(s, s.cardId, s.jobNumber, s.jobShiny) ||
      s.cardId.length > s.slotSize) {
    closeCard(s);
    s.jobWhy = PP_ARTWHY_WRONG_FILE;
    return false;
  }
  return true;
}

void beginCopy(PpArtStore& s)
{
  if (s.tries >= PP_ARTSTORE_TRIES) {
    finish(s, PP_ARTSTORE_NONE, PP_ARTWHY_COPY_FAILED);
    return;
  }
  ++s.tries;
  s.pos = 0;
  s.slots[s.jobSlot].has = false;   // from the first erase on, the slot holds no file
  setPhase(s, PP_ARTSTORE_ERASE);
}

// The slot the wanted file goes to: the one that holds it, else one that holds neither it nor
// the next form (an empty one first).
uint8_t slotForWanted(const PpArtStore& s)
{
  for (uint8_t i = 0; i < s.slotCount; ++i) {
    if (slotHolds(s, i, s.number, s.shiny)) {
      return i;
    }
  }
  if (s.slotCount < 2) {
    return 0;
  }
  const bool next0 = s.nextNumber != 0 && slotHolds(s, 0, s.nextNumber, s.nextShiny);
  const bool next1 = s.nextNumber != 0 && slotHolds(s, 1, s.nextNumber, s.nextShiny);
  if (next0 != next1) {
    return next0 ? 1 : 0;
  }
  return (s.slots[0].has && !s.slots[1].has) ? 1 : 0;
}

void stepStart(PpArtStore& s)
{
  if (!s.hasFlash) {
    finish(s, PP_ARTSTORE_NONE, PP_ARTWHY_NO_CHIP);
    return;
  }
  s.jobWhy = PP_ARTWHY_NOTHING;
  readSlots(s);
  if (!s.onNext) {
    s.jobSlot = slotForWanted(s);
  }
  const bool onCard = openCard(s);
  const bool onChip = slotHolds(s, s.jobSlot, s.jobNumber, s.jobShiny);
  if (onChip && (!onCard || ppArtSameId(s.cardId, s.slots[s.jobSlot].id))) {
    // The chip already holds it (or it is all there is): check it before use.
    ppArtCrcBegin(s.crc, s.slots[s.jobSlot].id.length);
    setPhase(s, PP_ARTSTORE_CHECK);
    return;
  }
  if (onCard) {
    beginCopy(s);
    return;
  }
  finish(s, PP_ARTSTORE_NONE, s.jobWhy == PP_ARTWHY_WRONG_FILE ? PP_ARTWHY_WRONG_FILE : PP_ARTWHY_NO_FILE);
}

void stepCheck(PpArtStore& s, bool afterCopy)
{
  PpArtSlot& slot = s.slots[s.jobSlot];
  const PpArtId& id = afterCopy ? s.cardId : slot.id;
  const bool read = ppArtCrcStep(s.crc, slotSource(slot, id.length), PP_ARTSTORE_CHECK_BYTES);
  if (read && s.crc.pos < s.crc.length) {
    return;
  }
  if (read && s.crc.crc == id.crc) {
    slot.id = id;
    slot.has = true;
    finish(s, PP_ARTSTORE_READY);
    return;
  }
  // Bad bytes on the chip. With the card's file at hand, copy it (again).
  if (s.cardOpen) {
    beginCopy(s);
  } else {
    finish(s, PP_ARTSTORE_NONE, PP_ARTWHY_CHIP_BAD);
  }
}

void stepErase(PpArtStore& s)
{
  if (!s.flash.eraseBlock(s.flash.ctx, s.slots[s.jobSlot].base + s.pos)) {
    finish(s, PP_ARTSTORE_NONE, PP_ARTWHY_COPY_FAILED);
    return;
  }
  s.pos += s.flash.blockSize;
  if (s.pos >= s.cardId.length) {
    s.pos = PP_ARTSTORE_PAGE;
    setPhase(s, s.cardId.length > PP_ARTSTORE_PAGE ? PP_ARTSTORE_PROGRAM : PP_ARTSTORE_FIRST_PAGE);
  }
}

void stepProgram(PpArtStore& s)
{
  uint8_t buf[PP_ARTSTORE_PAGE];
  uint32_t n = s.cardId.length - s.pos;
  if (n > PP_ARTSTORE_PAGE) {
    n = PP_ARTSTORE_PAGE;
  }
  if (!s.cardSrc.read(s.cardSrc.ctx, s.pos, buf, n) ||
      !s.flash.program(s.flash.ctx, s.slots[s.jobSlot].base + s.pos, buf, n)) {
    beginCopy(s);
    return;
  }
  s.pos += n;
  if (s.pos >= s.cardId.length) {
    setPhase(s, PP_ARTSTORE_FIRST_PAGE);
  }
}

void stepFirstPage(PpArtStore& s)
{
  uint32_t n = s.cardId.length < PP_ARTSTORE_PAGE ? s.cardId.length : PP_ARTSTORE_PAGE;
  if (!s.cardSrc.read(s.cardSrc.ctx, 0, s.first, n) ||
      !s.flash.program(s.flash.ctx, s.slots[s.jobSlot].base, s.first, n)) {
    beginCopy(s);
    return;
  }
  ppArtCrcBegin(s.crc, s.cardId.length);
  setPhase(s, PP_ARTSTORE_VERIFY);
}

}  // namespace

void ppArtStoreInit(PpArtStore& s, const PpArtFlash* flash, const PpArtCard* card)
{
  s = PpArtStore();
  s.state = PP_ARTSTORE_OFF;
  s.phase = PP_ARTSTORE_OFF;
  s.hasFlash = flash != nullptr && flash->read != nullptr && flash->eraseBlock != nullptr &&
               flash->program != nullptr && flash->blockSize != 0 && flash->size >= flash->blockSize;
  if (s.hasFlash) {
    s.flash = *flash;
    // Two equal slots of whole erase units, or one when the region is too small to halve.
    const uint32_t half = (s.flash.size / 2) / s.flash.blockSize * s.flash.blockSize;
    s.slotCount = half != 0 ? 2 : 1;
    s.slotSize = half != 0 ? half : s.flash.size / s.flash.blockSize * s.flash.blockSize;
    for (uint8_t i = 0; i < s.slotCount; ++i) {
      s.slots[i].flash = &s.flash;
      s.slots[i].base = i * s.slotSize;
      s.slots[i].has = false;
    }
  }
  s.hasCard = card != nullptr && card->open != nullptr;
  if (s.hasCard) {
    s.card = *card;
  }
}

void ppArtStoreWant(PpArtStore& s, const char* set, uint16_t number, bool shiny, uint16_t nextNumber, bool nextShiny)
{
  if (set == nullptr || set[0] == 0) {
    ppArtStoreWantNone(s);
    return;
  }
  if (nextNumber == 0 || (nextNumber == number && nextShiny == shiny)) {
    nextNumber = 0;
    nextShiny = false;
  }
  if (s.wanted && s.number == number && s.shiny == shiny && strcmp(s.set, set) == 0) {
    if (s.nextNumber == nextNumber && s.nextShiny == nextShiny) {
      return;
    }
    // Only the next form changed: the wanted file is left as it is.
    s.nextNumber = nextNumber;
    s.nextShiny = nextShiny;
    if (s.onNext || s.state == PP_ARTSTORE_READY) {
      closeCard(s);
      startNext(s);
    }
    return;
  }
  closeCard(s);
  strncpy(s.set, set, PP_ART_SET_MAX);
  s.set[PP_ART_SET_MAX] = 0;
  s.number = number;
  s.shiny = shiny;
  s.nextNumber = nextNumber;
  s.nextShiny = nextShiny;
  s.wanted = true;
  s.tries = 0;
  s.onNext = false;
  s.nextReady = false;
  s.jobNumber = number;
  s.jobShiny = shiny;
  s.state = PP_ARTSTORE_START;
  s.phase = PP_ARTSTORE_START;
}

void ppArtStoreWantNone(PpArtStore& s)
{
  closeCard(s);
  s.state = PP_ARTSTORE_OFF;
  s.phase = PP_ARTSTORE_OFF;
  s.onNext = false;
  s.nextReady = false;
  s.wanted = false;
  s.number = 0;
  s.nextNumber = 0;
  s.set[0] = 0;
}

PpArtStoreState ppArtStoreStep(PpArtStore& s)
{
  switch (s.phase) {
    case PP_ARTSTORE_START: {
      stepStart(s);
      break;
    }
    case PP_ARTSTORE_CHECK: {
      stepCheck(s, false);
      break;
    }
    case PP_ARTSTORE_ERASE: {
      stepErase(s);
      break;
    }
    case PP_ARTSTORE_PROGRAM: {
      stepProgram(s);
      break;
    }
    case PP_ARTSTORE_FIRST_PAGE: {
      stepFirstPage(s);
      break;
    }
    case PP_ARTSTORE_VERIFY: {
      stepCheck(s, true);
      break;
    }
    case PP_ARTSTORE_OFF:
    case PP_ARTSTORE_READY:
    case PP_ARTSTORE_NONE:
    default: {
      break;
    }
  }
  return s.state;
}

bool ppArtStoreBusy(const PpArtStore& s)
{
  return s.phase != PP_ARTSTORE_OFF && s.phase != PP_ARTSTORE_READY && s.phase != PP_ARTSTORE_NONE;
}

bool ppArtStoreNextReady(const PpArtStore& s)
{
  return s.state == PP_ARTSTORE_READY && s.nextReady;
}

PpPackSource ppArtStoreSource(const PpArtStore& s)
{
  const bool ready = s.state == PP_ARTSTORE_READY;
  return slotSource(s.slots[ready ? s.readySlot : 0], ready ? s.flashId.length : 0);
}
