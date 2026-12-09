#include "pp_diag.h"

#include <Adafruit_LittleFS.h>
#include <InternalFileSystem.h>
#include <string.h>

#include "pp_board.h"
#include "pp_diag_log.h"
#include "pp_diag_text.h"
#include "pp_gachi.h"
#include "pp_gachi_save.h"
#include "pp_rich_art.h"
#include "pp_version.h"

using namespace Adafruit_LittleFS_Namespace;

namespace {

PpDiagLog kept;   // zeroed at start: empty

class LogPrint : public Print {
public:
  size_t write(uint8_t c) override
  {
    return write(&c, 1);
  }
  size_t write(const uint8_t* buffer, size_t size) override
  {
    ppDiagLogPut(kept, reinterpret_cast<const char*>(buffer), size);
    return Serial.write(buffer, size);
  }
};

LogPrint logPrint;

void toSerial(void*, const char* text, size_t n)
{
  Serial.write(reinterpret_cast<const uint8_t*>(text), n);
}

void status()
{
  static char text[420];
  PpDiagStatus s;
  memset(&s, 0, sizeof(s));
  s.version = PP_FIRMWARE_VERSION;
  s.board = PP_BOARD_NAME;
  s.upSeconds = millis() / 1000;
  s.heapFree = static_cast<uint32_t>(dbgHeapFree());
  s.saveLayout = PP_GACHI_SAVE_VERSION;
  if (ppGachiAvailable()) {
    s.pack = ppGachiPackAt(ppGachiActivePackIndex()).id;
    const PpGachiState& st = ppGachiState();
    s.unsaved = ppGachiUnsaved();
    s.hasPet = st.hasPet;
    s.pet = st.petDex;
    s.petShiny = st.petShiny;
    s.petNext = st.petNext;
  }
  PpRichArtInfo art;
  ppRichArtInfo(art);
  s.flash = art.flash;
  s.card = art.card;
  s.art = static_cast<PpDiagArt>(art.state);
  s.artNumber = art.number;
  s.artShiny = art.shiny;
  s.artNextNumber = art.nextNumber;
  s.artNextReady = art.nextReady;
  ppDiagStatusText(s, text, sizeof(text));
  Serial.print(text);
}

// The top folder only: names and sizes, never what is in a file.
void files()
{
  File dir(InternalFS);
  if (!dir.open("/", FILE_O_READ)) {
    Serial.println("Files: the internal flash does not open");
    return;
  }
  uint16_t count = 0;
  File file = dir.openNextFile(FILE_O_READ);
  while (file) {
    Serial.print("Files: ");
    Serial.print(file.name());
    if (file.isDirectory()) {
      Serial.println(" (folder)");
    } else {
      Serial.print(" ");
      Serial.println(file.size());
    }
    ++count;
    file.close();
    file = dir.openNextFile(FILE_O_READ);
  }
  dir.close();
  Serial.print("Files: ");
  Serial.print(count);
  Serial.println(" in all");
}

}  // namespace

Print& ppLog()
{
  return logPrint;
}

bool ppDiagCommand(const char* cmd)
{
  if (strcmp(cmd, "status") == 0) {
    status();
    return true;
  }
  if (strcmp(cmd, "files") == 0) {
    files();
    return true;
  }
  if (strcmp(cmd, "log") == 0) {
    Serial.println("=== LOG ===");
    ppDiagLogReplay(kept, toSerial, nullptr);
    Serial.println("=== END LOG ===");
    return true;
  }
  return false;
}
