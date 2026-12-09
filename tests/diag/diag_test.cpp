// Host tests for pp_diag_log (the lines kept for the "log" command) and pp_diag_text (the
// "status" text). Run from tests/diag:
//   bash tests/run.sh diag

#include <cstdio>
#include <cstring>
#include <string>

#include "pp_diag_log.h"
#include "pp_diag_text.h"

static int failures = 0;

#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) {                                                     \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);      \
      ++failures;                                                      \
    }                                                                  \
  } while (0)

static void sink(void* ctx, const char* text, size_t n) {
  static_cast<std::string*>(ctx)->append(text, n);
}

static std::string replay(const PpDiagLog& log) {
  std::string out;
  ppDiagLogReplay(log, sink, &out);
  return out;
}

static void put(PpDiagLog& log, const std::string& text) {
  ppDiagLogPut(log, text.data(), text.size());
}

static PpDiagLog gLog;   // 2.5 KB: static, as on the device

static void testKeepsWhatWasPut() {
  ppDiagLogClear(gLog);
  CHECK(replay(gLog).empty());
  put(gLog, "one\n");
  put(gLog, "tw");
  put(gLog, "o\n");
  CHECK(replay(gLog) == "one\ntwo\n");
}

static void testRunsOnPastTheBootPart() {
  ppDiagLogClear(gLog);
  std::string all;
  int n = 0;
  while (all.size() < PP_DIAG_FIRST + 200) {
    std::string line = "line " + std::to_string(n++) + "\n";
    all += line;
    put(gLog, line);
  }
  // Nothing has been dropped yet: it reads as one piece, no marker.
  CHECK(replay(gLog) == all);
}

static void testBootStaysAndOldLinesDrop() {
  ppDiagLogClear(gLog);
  std::string all;
  for (int n = 0; n < 600; ++n) {
    std::string line = "line " + std::to_string(n) + "\n";
    all += line;
    put(gLog, line);
  }
  const std::string got = replay(gLog);
  CHECK(got.size() <= PP_DIAG_FIRST + PP_DIAG_RING + 8);
  // The start of the boot is still there.
  CHECK(got.compare(0, 14, "line 0\nline 1\n") == 0);
  // The newest line is last.
  CHECK(got.size() > 9 && got.compare(got.size() - 9, 9, "line 599\n") == 0);
  // Where lines were dropped there is a marker on its own line, and whole lines after it.
  const size_t mark = got.find("\n...\n");
  CHECK(mark != std::string::npos);
  if (mark != std::string::npos) {
    CHECK(got.compare(mark + 5, 5, "line ") == 0);
    CHECK(got.find("\n...\n", mark + 1) == std::string::npos);
  }
  // Every line after the marker is one that was put, in order, up to the end.
  if (mark != std::string::npos) {
    const std::string tail = got.substr(mark + 5);
    CHECK(all.size() >= tail.size() && all.compare(all.size() - tail.size(), tail.size(), tail) == 0);
  }
}

static void testOnePutLargerThanTheRing() {
  ppDiagLogClear(gLog);
  std::string big(PP_DIAG_FIRST + PP_DIAG_RING + 500, 'x');
  big += "\nend\n";
  put(gLog, big);
  const std::string got = replay(gLog);
  CHECK(got.size() <= PP_DIAG_FIRST + PP_DIAG_RING + 8);
  CHECK(got.size() > 4 && got.compare(got.size() - 4, 4, "end\n") == 0);
}

static void testClear() {
  ppDiagLogClear(gLog);
  put(gLog, "something\n");
  ppDiagLogClear(gLog);
  CHECK(replay(gLog).empty());
}

static PpDiagStatus base() {
  PpDiagStatus s;
  std::memset(&s, 0, sizeof(s));
  s.version = "1.2.3";
  s.board = "testboard";
  s.upSeconds = 75;
  s.heapFree = 4321;
  s.pack = "critters";
  s.saveLayout = 3;
  return s;
}

static void testStatusWithPetAndArt() {
  PpDiagStatus s = base();
  s.hasPet = true;
  s.pet = 300;
  s.petShiny = true;
  s.petNext = 301;
  s.unsaved = true;
  s.flash = true;
  s.card = true;
  s.art = PP_DIAG_ART_READY;
  s.artNumber = 300;
  s.artShiny = true;
  s.artNextNumber = 301;
  s.artNextReady = true;
  char out[400];
  const size_t n = ppDiagStatusText(s, out, sizeof(out));
  CHECK(n == std::strlen(out));
  CHECK(std::string(out) ==
        "Status: firmware 1.2.3 on testboard, up 75 s, heap free 4321\n"
        "Status: pack critters, save layout 3, unsaved changes\n"
        "Status: pet 300 shiny, next form 301\n"
        "Status: flash ok, card ok\n"
        "Status: art 300 shiny ready, next form 301 on the chip\n");
}

static void testStatusPlain() {
  PpDiagStatus s = base();
  s.hasPet = true;
  s.pet = 7;
  s.flash = true;
  s.art = PP_DIAG_ART_NONE;
  s.artNumber = 7;
  char out[400];
  ppDiagStatusText(s, out, sizeof(out));
  CHECK(std::string(out) ==
        "Status: firmware 1.2.3 on testboard, up 75 s, heap free 4321\n"
        "Status: pack critters, save layout 3\n"
        "Status: pet 7, no next form\n"
        "Status: flash ok, card none\n"
        "Status: art 7 none\n");
}

static void testStatusNoPetNoPack() {
  PpDiagStatus s = base();
  s.pack = nullptr;
  s.art = PP_DIAG_ART_OFF;
  char out[400];
  ppDiagStatusText(s, out, sizeof(out));
  CHECK(std::string(out) ==
        "Status: firmware 1.2.3 on testboard, up 75 s, heap free 4321\n"
        "Status: no pack\n"
        "Status: no pet\n"
        "Status: flash missing, card none\n"
        "Status: art off\n");
}

static void testStatusWorkingAndNextPending() {
  PpDiagStatus s = base();
  s.hasPet = true;
  s.pet = 9;
  s.petNext = 10;
  s.flash = true;
  s.card = true;
  s.art = PP_DIAG_ART_WORKING;
  s.artNumber = 9;
  s.artNextNumber = 10;
  char out[400];
  ppDiagStatusText(s, out, sizeof(out));
  CHECK(std::strstr(out, "Status: art 9 copying, next form 10 not on the chip\n") != nullptr);
}

static void testStatusNeverOverruns() {
  PpDiagStatus s = base();
  s.hasPet = true;
  s.pet = 300;
  char out[40];
  std::memset(out, 'Z', sizeof(out));
  const size_t n = ppDiagStatusText(s, out, 24);
  CHECK(n < 24);
  CHECK(out[n] == 0);
  CHECK(out[24] == 'Z');
  CHECK(ppDiagStatusText(s, out, 0) == 0);
  CHECK(out[0] != 0);
}

int main() {
  testKeepsWhatWasPut();
  testRunsOnPastTheBootPart();
  testBootStaysAndOldLinesDrop();
  testOnePutLargerThanTheRing();
  testClear();
  testStatusWithPetAndArt();
  testStatusPlain();
  testStatusNoPetNoPack();
  testStatusWorkingAndNextPending();
  testStatusNeverOverruns();
  if (failures == 0) {
    std::printf("diag: all passed\n");
    return 0;
  }
  std::printf("diag: %d failure(s)\n", failures);
  return 1;
}
