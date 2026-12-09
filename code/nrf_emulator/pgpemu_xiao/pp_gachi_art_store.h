#pragma once
// Keeps the active pet's rich art file on the flash chip, and beside it the file of the
// form the pet evolves into, so an evolve away from the card still has its art. The chip is
// two equal slots, one file each. A file comes from the card; it is copied a small piece per
// step, so the main loop is never held for long, and the first page is written last, so a
// copy cut short by power loss leaves no file at all.
//
// Pure: no Arduino, no allocation. The chip and the card are reached through function
// tables, so host tests run the whole thing against memory.

#include <stdint.h>

#include "pp_gachi_art.h"

// The NOR flash region the store owns, starting at address 0 of the region.
struct PpArtFlash {
  bool (*read)(void* ctx, uint32_t addr, void* out, uint32_t len);
  bool (*eraseBlock)(void* ctx, uint32_t addr);                       // addr is a multiple of blockSize
  bool (*program)(void* ctx, uint32_t addr, const void* data, uint32_t len);   // at most a page, inside one page
  void* ctx;
  uint32_t size;        // bytes in the region: two slots when it holds two erase units or more
  uint32_t blockSize;   // erase unit
};

// Where art files are found by name (the card).
struct PpArtCard {
  // Opens the file of an art set's number. `out` reads it until close or the next open.
  bool (*open)(void* ctx, const char* set, uint16_t number, bool shiny, PpPackSource& out);
  void (*close)(void* ctx);
  void* ctx;
};

enum PpArtStoreState : uint8_t {
  PP_ARTSTORE_OFF,        // nothing is wanted
  PP_ARTSTORE_START,      // look at the card and the chip
  PP_ARTSTORE_CHECK,      // checksum of what the chip holds
  PP_ARTSTORE_ERASE,
  PP_ARTSTORE_PROGRAM,
  PP_ARTSTORE_FIRST_PAGE,
  PP_ARTSTORE_VERIFY,     // checksum of what was just written
  PP_ARTSTORE_READY,      // the chip holds the wanted file, checked
  PP_ARTSTORE_NONE        // no art for this pet: no card, no file, or it would not copy
};

// Why the store ended in NONE, for the log.
enum PpArtStoreWhy : uint8_t {
  PP_ARTWHY_NOTHING,
  PP_ARTWHY_NO_CHIP,       // no flash chip
  PP_ARTWHY_NO_FILE,       // no card, or the card has no file for this pet, and the chip holds another
  PP_ARTWHY_WRONG_FILE,    // the card's file is not rich art for this pet, or is too big for a slot
  PP_ARTWHY_CHIP_BAD,      // the chip's copy failed its check and there is no card file to copy again
  PP_ARTWHY_COPY_FAILED    // erasing, writing or the check after it failed, twice
};

static constexpr uint32_t PP_ARTSTORE_PAGE = 256;
static constexpr uint32_t PP_ARTSTORE_CHECK_BYTES = 1024;   // checksum bytes per step
static constexpr uint8_t PP_ARTSTORE_TRIES = 2;             // copies tried before giving up

// One of the chip's two halves, and the file found in it.
struct PpArtSlot {
  const PpArtFlash* flash;
  uint32_t base;
  PpArtId id;
  bool has;     // id is that of a file whose header reads (its bytes are checked before use)
};

struct PpArtStore {
  PpArtStoreState state;     // of the wanted file. The next form's work never changes it.
  PpArtFlash flash;
  bool hasFlash;
  PpArtCard card;
  bool hasCard;
  // what is wanted
  char set[PP_ART_SET_MAX + 1];
  uint16_t number;
  bool shiny;
  bool wanted;
  uint16_t nextNumber;       // the form after it, 0 = none
  bool nextShiny;
  // the chip
  PpArtSlot slots[2];
  uint8_t slotCount;
  uint32_t slotSize;
  uint8_t readySlot;         // the slot of the wanted file, while READY
  bool readyCopied;          // it was copied from the card this time, not found on the chip
  bool nextReady;
  // work in progress: one file at a time, the wanted one first
  PpArtStoreState phase;     // OFF when there is nothing to do
  bool onNext;               // the work is for the next form
  uint16_t jobNumber;
  bool jobShiny;
  uint8_t jobSlot;
  PpArtStoreWhy jobWhy;
  PpPackSource cardSrc;
  bool cardOpen;
  PpArtId cardId;
  PpArtId flashId;
  uint32_t pos;
  PpArtCrc crc;
  uint8_t tries;
  PpArtStoreWhy why;
  uint8_t first[PP_ARTSTORE_PAGE];
};

// flash or card may be nullptr (a board without one, or a part that did not start).
void ppArtStoreInit(PpArtStore& s, const PpArtFlash* flash, const PpArtCard* card);
// The pet whose art should be on the chip, and the form it evolves into (nextNumber 0: none).
// No change: nothing happens. A change of pet starts over; a change of only the next form
// leaves the pet's file in use. The pet's file is made READY first, in the slot that already
// holds it or else over the slot that holds neither file; then the next form is copied into
// the other slot. That is tried once per want (and per init): a card with no such file is
// not asked again.
void ppArtStoreWant(PpArtStore& s, const char* set, uint16_t number, bool shiny, uint16_t nextNumber = 0,
                    bool nextShiny = false);
void ppArtStoreWantNone(PpArtStore& s);
// One small piece of work. Returns the state after it.
PpArtStoreState ppArtStoreStep(PpArtStore& s);
bool ppArtStoreBusy(const PpArtStore& s);     // still working, on the wanted file or the next form's
// The next form's file is on the chip too, checked. Only while READY.
bool ppArtStoreNextReady(const PpArtStore& s);
// Reads the file on the chip. Meaningful while READY.
PpPackSource ppArtStoreSource(const PpArtStore& s);
