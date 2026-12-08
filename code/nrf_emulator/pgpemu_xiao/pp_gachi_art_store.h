#pragma once
// Keeps the active pet's rich art file on the flash chip. The file comes from the card;
// it is copied a small piece per step, so the main loop is never held for long, and the
// first page is written last, so a copy cut short by power loss leaves no file at all.
//
// Pure: no Arduino, no allocation. The chip and the card are reached through function
// tables, so host tests run the whole thing against memory.

#include <stdint.h>

#include "pp_gachi_art.h"

// A NOR flash region for one file, starting at address 0 of the region.
struct PpArtFlash {
  bool (*read)(void* ctx, uint32_t addr, void* out, uint32_t len);
  bool (*eraseBlock)(void* ctx, uint32_t addr);                       // addr is a multiple of blockSize
  bool (*program)(void* ctx, uint32_t addr, const void* data, uint32_t len);   // at most a page, inside one page
  void* ctx;
  uint32_t size;        // bytes in the region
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
  PP_ARTWHY_WRONG_FILE,    // the card's file is not rich art for this pet, or is too big
  PP_ARTWHY_CHIP_BAD,      // the chip's copy failed its check and there is no card file to copy again
  PP_ARTWHY_COPY_FAILED    // erasing, writing or the check after it failed, twice
};

static constexpr uint32_t PP_ARTSTORE_PAGE = 256;
static constexpr uint32_t PP_ARTSTORE_CHECK_BYTES = 1024;   // checksum bytes per step
static constexpr uint8_t PP_ARTSTORE_TRIES = 2;             // copies tried before giving up

struct PpArtStore {
  PpArtStoreState state;
  PpArtFlash flash;
  bool hasFlash;
  PpArtCard card;
  bool hasCard;
  // what is wanted
  char set[PP_ART_SET_MAX + 1];
  uint16_t number;
  bool shiny;
  bool wanted;
  // work in progress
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
// The pet whose art should be on the chip. No change: nothing happens. A change starts over.
void ppArtStoreWant(PpArtStore& s, const char* set, uint16_t number, bool shiny);
void ppArtStoreWantNone(PpArtStore& s);
// One small piece of work. Returns the state after it.
PpArtStoreState ppArtStoreStep(PpArtStore& s);
bool ppArtStoreBusy(const PpArtStore& s);     // still working toward READY or NONE
// Reads the file on the chip. Meaningful while READY.
PpPackSource ppArtStoreSource(const PpArtStore& s);
