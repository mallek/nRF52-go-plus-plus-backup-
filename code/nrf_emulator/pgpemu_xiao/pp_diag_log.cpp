#include "pp_diag_log.h"

void ppDiagLogClear(PpDiagLog& log)
{
  log.firstUsed = 0;
  log.ringStart = 0;
  log.ringUsed = 0;
  log.dropped = false;
}

void ppDiagLogPut(PpDiagLog& log, const char* text, size_t n)
{
  for (size_t i = 0; i < n; ++i) {
    if (log.firstUsed < PP_DIAG_FIRST) {
      log.first[log.firstUsed++] = text[i];
      continue;
    }
    if (log.ringUsed == PP_DIAG_RING) {
      log.ringStart = static_cast<uint16_t>((log.ringStart + 1) % PP_DIAG_RING);
      --log.ringUsed;
      log.dropped = true;
    }
    log.ring[(log.ringStart + log.ringUsed) % PP_DIAG_RING] = text[i];
    ++log.ringUsed;
  }
}

void ppDiagLogReplay(const PpDiagLog& log, PpDiagSink sink, void* ctx)
{
  if (log.firstUsed > 0) {
    sink(ctx, log.first, log.firstUsed);
  }
  uint16_t skip = 0;
  if (log.dropped) {
    if (log.firstUsed > 0 && log.first[log.firstUsed - 1] != '\n') {
      sink(ctx, "\n", 1);
    }
    sink(ctx, "...\n", 4);
    // The oldest line in the ring has lost its start: begin after it.
    for (uint16_t i = 0; i < log.ringUsed; ++i) {
      if (log.ring[(log.ringStart + i) % PP_DIAG_RING] == '\n') {
        skip = static_cast<uint16_t>(i + 1);
        break;
      }
    }
  }
  const uint16_t from = static_cast<uint16_t>((log.ringStart + skip) % PP_DIAG_RING);
  const uint16_t count = static_cast<uint16_t>(log.ringUsed - skip);
  const uint16_t toEnd = static_cast<uint16_t>(PP_DIAG_RING - from);
  if (count <= toEnd) {
    if (count > 0) {
      sink(ctx, log.ring + from, count);
    }
  } else {
    sink(ctx, log.ring + from, toEnd);
    sink(ctx, log.ring, static_cast<size_t>(count - toEnd));
  }
}
