#pragma once
// The text of the serial "status" command: what the device is doing right now, for a
// connection that was not there at boot. Plain logic, no Arduino: host tested (tests/diag).

#include <stddef.h>
#include <stdint.h>

enum PpDiagArt : uint8_t {
  PP_DIAG_ART_OFF,       // no art is wanted
  PP_DIAG_ART_WORKING,   // being checked or copied
  PP_DIAG_ART_READY,     // on the chip and played from there
  PP_DIAG_ART_NONE       // none for this pet
};

struct PpDiagStatus {
  const char* version;
  const char* board;
  uint32_t upSeconds;
  uint32_t heapFree;
  const char* pack;        // nullptr: no pack
  uint8_t saveLayout;
  bool unsaved;
  bool hasPet;
  uint16_t pet;
  bool petShiny;
  uint16_t petNext;        // 0: no next form
  bool flash;
  bool card;
  PpDiagArt art;
  uint16_t artNumber;
  bool artShiny;
  uint16_t artNextNumber;  // 0: none wanted
  bool artNextReady;
};

// Writes the lines, each starting "Status: " and ending in a newline, and a closing zero.
// What does not fit is cut off. Returns the length written, without the zero; 0 and
// nothing written when cap is 0.
size_t ppDiagStatusText(const PpDiagStatus& s, char* out, size_t cap);
