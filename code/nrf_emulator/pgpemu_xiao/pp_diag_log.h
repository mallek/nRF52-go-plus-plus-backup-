#pragma once
// The lines the firmware printed, kept in RAM for the serial "log" command: what a late
// connection missed. Two parts: the first bytes since boot, which are never dropped, and
// a ring of the most recent ones. Only text handed to ppDiagLogPut is kept, so nothing
// that is printed straight to the serial port can come back out of here.
// Plain logic, no Arduino: host tested (tests/diag).

#include <stddef.h>
#include <stdint.h>

static constexpr uint16_t PP_DIAG_FIRST = 1024;
static constexpr uint16_t PP_DIAG_RING = 1536;

struct PpDiagLog {
  char first[PP_DIAG_FIRST];
  uint16_t firstUsed;
  char ring[PP_DIAG_RING];
  uint16_t ringStart;   // index of the oldest byte
  uint16_t ringUsed;
  bool dropped;         // the ring has let go of bytes
};

typedef void (*PpDiagSink)(void* ctx, const char* text, size_t n);

void ppDiagLogClear(PpDiagLog& log);
void ppDiagLogPut(PpDiagLog& log, const char* text, size_t n);
// Oldest first. Where bytes were dropped: a line "..." and then whole lines only.
void ppDiagLogReplay(const PpDiagLog& log, PpDiagSink sink, void* ctx);
