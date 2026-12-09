#include "pp_diag_text.h"

#include <stdarg.h>
#include <stdio.h>

namespace {

struct Out {
  char* at;
  size_t cap;   // room left, with the closing zero
  size_t used;
};

void add(Out& o, const char* format, ...)
{
  if (o.cap <= 1) {
    return;
  }
  va_list args;
  va_start(args, format);
  const int n = vsnprintf(o.at, o.cap, format, args);
  va_end(args);
  if (n <= 0) {
    return;
  }
  size_t took = static_cast<size_t>(n);
  if (took > o.cap - 1) {
    took = o.cap - 1;
  }
  o.at += took;
  o.cap -= took;
  o.used += took;
}

}  // namespace

size_t ppDiagStatusText(const PpDiagStatus& s, char* out, size_t cap)
{
  if (cap == 0) {
    return 0;
  }
  out[0] = 0;
  Out o = {out, cap, 0};
  add(o, "Status: firmware %s on %s, up %lu s, heap free %lu\n", s.version, s.board,
      static_cast<unsigned long>(s.upSeconds), static_cast<unsigned long>(s.heapFree));
  if (s.pack == nullptr) {
    add(o, "Status: no pack\n");
  } else {
    add(o, "Status: pack %s, save layout %u%s\n", s.pack, static_cast<unsigned>(s.saveLayout),
        s.unsaved ? ", unsaved changes" : "");
  }
  if (!s.hasPet) {
    add(o, "Status: no pet\n");
  } else {
    add(o, "Status: pet %u%s, ", static_cast<unsigned>(s.pet), s.petShiny ? " shiny" : "");
    if (s.petNext == 0) {
      add(o, "no next form\n");
    } else {
      add(o, "next form %u\n", static_cast<unsigned>(s.petNext));
    }
  }
  add(o, "Status: flash %s, card %s\n", s.flash ? "ok" : "missing", s.card ? "ok" : "none");
  if (s.art == PP_DIAG_ART_OFF) {
    add(o, "Status: art off\n");
  } else {
    static const char* const kArt[] = {"off", "copying", "ready", "none"};
    add(o, "Status: art %u%s %s", static_cast<unsigned>(s.artNumber), s.artShiny ? " shiny" : "", kArt[s.art]);
    if (s.artNextNumber != 0) {
      add(o, ", next form %u %s", static_cast<unsigned>(s.artNextNumber),
          s.artNextReady ? "on the chip" : "not on the chip");
    }
    add(o, "\n");
  }
  return o.used;
}
