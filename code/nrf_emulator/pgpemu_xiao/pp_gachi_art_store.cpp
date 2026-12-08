#include "pp_gachi_art_store.h"

#include <string.h>

namespace {

bool flashRead(void* ctx, uint32_t offset, void* out, uint32_t len)
{
  const PpArtFlash* f = static_cast<const PpArtFlash*>(ctx);
  return f->read(f->ctx, offset, out, len);
}

PpPackSource flashSource(const PpArtFlash& f, uint32_t length)
{
  PpPackSource s;
  s.read = flashRead;
  s.view = nullptr;
  s.ctx = const_cast<PpArtFlash*>(&f);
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

bool wantsThis(const PpArtStore& s, const PpArtId& id)
{
  return id.creature == s.creature && id.shiny == s.shiny && strcmp(id.packId, s.packId) == 0;
}

void finish(PpArtStore& s, PpArtStoreState state, PpArtStoreWhy why = PP_ARTWHY_NOTHING)
{
  closeCard(s);
  s.state = state;
  s.why = why;
}

// The card's file for the wanted pet, opened and its id read. False when there is none.
bool openCard(PpArtStore& s)
{
  if (!s.hasCard || s.card.open == nullptr) {
    return false;
  }
  if (!s.card.open(s.card.ctx, s.packId, s.creature, s.shiny, s.cardSrc)) {
    return false;
  }
  s.cardOpen = true;
  if (ppArtReadId(s.cardSrc, s.cardId) != PP_ART_OK || !wantsThis(s, s.cardId) || s.cardId.length > s.flash.size) {
    closeCard(s);
    s.why = PP_ARTWHY_WRONG_FILE;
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
  s.state = PP_ARTSTORE_ERASE;
}

void stepStart(PpArtStore& s)
{
  if (!s.hasFlash) {
    finish(s, PP_ARTSTORE_NONE, PP_ARTWHY_NO_CHIP);
    return;
  }
  s.why = PP_ARTWHY_NOTHING;
  const bool onCard = openCard(s);
  const bool onChip = ppArtReadId(flashSource(s.flash, s.flash.size), s.flashId) == PP_ART_OK && wantsThis(s, s.flashId);
  if (onChip && (!onCard || ppArtSameId(s.cardId, s.flashId))) {
    // The chip already holds it (or it is all there is): check it before use.
    ppArtCrcBegin(s.crc, s.flashId.length);
    s.state = PP_ARTSTORE_CHECK;
    return;
  }
  if (onCard) {
    beginCopy(s);
    return;
  }
  finish(s, PP_ARTSTORE_NONE, s.why == PP_ARTWHY_WRONG_FILE ? PP_ARTWHY_WRONG_FILE : PP_ARTWHY_NO_FILE);
}

void stepCheck(PpArtStore& s, bool afterCopy)
{
  const PpArtId& id = afterCopy ? s.cardId : s.flashId;
  const bool read = ppArtCrcStep(s.crc, flashSource(s.flash, id.length), PP_ARTSTORE_CHECK_BYTES);
  if (read && s.crc.pos < s.crc.length) {
    return;
  }
  if (read && s.crc.crc == id.crc) {
    s.flashId = id;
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
  if (!s.flash.eraseBlock(s.flash.ctx, s.pos)) {
    finish(s, PP_ARTSTORE_NONE, PP_ARTWHY_COPY_FAILED);
    return;
  }
  s.pos += s.flash.blockSize;
  if (s.pos >= s.cardId.length) {
    s.pos = PP_ARTSTORE_PAGE;
    s.state = s.cardId.length > PP_ARTSTORE_PAGE ? PP_ARTSTORE_PROGRAM : PP_ARTSTORE_FIRST_PAGE;
  }
}

void stepProgram(PpArtStore& s)
{
  uint8_t buf[PP_ARTSTORE_PAGE];
  uint32_t n = s.cardId.length - s.pos;
  if (n > PP_ARTSTORE_PAGE) {
    n = PP_ARTSTORE_PAGE;
  }
  if (!s.cardSrc.read(s.cardSrc.ctx, s.pos, buf, n) || !s.flash.program(s.flash.ctx, s.pos, buf, n)) {
    beginCopy(s);
    return;
  }
  s.pos += n;
  if (s.pos >= s.cardId.length) {
    s.state = PP_ARTSTORE_FIRST_PAGE;
  }
}

void stepFirstPage(PpArtStore& s)
{
  uint32_t n = s.cardId.length < PP_ARTSTORE_PAGE ? s.cardId.length : PP_ARTSTORE_PAGE;
  if (!s.cardSrc.read(s.cardSrc.ctx, 0, s.first, n) || !s.flash.program(s.flash.ctx, 0, s.first, n)) {
    beginCopy(s);
    return;
  }
  ppArtCrcBegin(s.crc, s.cardId.length);
  s.state = PP_ARTSTORE_VERIFY;
}

}  // namespace

void ppArtStoreInit(PpArtStore& s, const PpArtFlash* flash, const PpArtCard* card)
{
  s = PpArtStore();
  s.state = PP_ARTSTORE_OFF;
  s.hasFlash = flash != nullptr && flash->read != nullptr && flash->eraseBlock != nullptr &&
               flash->program != nullptr && flash->blockSize != 0 && flash->size >= flash->blockSize;
  if (s.hasFlash) {
    s.flash = *flash;
  }
  s.hasCard = card != nullptr && card->open != nullptr;
  if (s.hasCard) {
    s.card = *card;
  }
}

void ppArtStoreWant(PpArtStore& s, const char* packId, uint8_t creature, bool shiny)
{
  if (packId == nullptr || creature == 0) {
    ppArtStoreWantNone(s);
    return;
  }
  if (s.state != PP_ARTSTORE_OFF && s.creature == creature && s.shiny == shiny && strcmp(s.packId, packId) == 0) {
    return;
  }
  closeCard(s);
  strncpy(s.packId, packId, PP_PACK_ID_MAX);
  s.packId[PP_PACK_ID_MAX] = 0;
  s.creature = creature;
  s.shiny = shiny;
  s.tries = 0;
  s.state = PP_ARTSTORE_START;
}

void ppArtStoreWantNone(PpArtStore& s)
{
  closeCard(s);
  s.state = PP_ARTSTORE_OFF;
  s.creature = 0;
  s.packId[0] = 0;
}

PpArtStoreState ppArtStoreStep(PpArtStore& s)
{
  switch (s.state) {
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
  return s.state != PP_ARTSTORE_OFF && s.state != PP_ARTSTORE_READY && s.state != PP_ARTSTORE_NONE;
}

PpPackSource ppArtStoreSource(const PpArtStore& s)
{
  return flashSource(s.flash, s.state == PP_ARTSTORE_READY ? s.flashId.length : 0);
}
