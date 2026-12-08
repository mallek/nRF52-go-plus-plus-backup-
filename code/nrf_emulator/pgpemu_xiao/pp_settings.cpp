#include <Arduino.h>
#include <string.h>
#include <Adafruit_LittleFS.h>
#include <InternalFileSystem.h>

#include "pp_settings.h"

using namespace Adafruit_LittleFS_Namespace;

namespace {

static constexpr char kSettingsPath[] = "/settings.bin";

static PpSettings current = ppSettingsDefaults();

static void save()
{
  uint8_t record[PP_SETTINGS_MAX_RECORD];
  size_t n = ppSettingsPack(current, record, sizeof(record));
  if (n == 0) {
    Serial.println("Settings: could not save");
    return;
  }
  InternalFS.remove(kSettingsPath);
  File file(InternalFS);
  if (!file.open(kSettingsPath, FILE_O_WRITE)) {
    Serial.println("Settings: could not save");
    return;
  }
  file.write(record, n);
  file.close();
}

}  // namespace

void ppSettingsBegin()
{
  uint8_t record[PP_SETTINGS_MAX_RECORD];
  int n = 0;
  File file(InternalFS);
  if (file.open(kSettingsPath, FILE_O_READ)) {
    n = file.read(record, sizeof(record));
    file.close();
  }
  bool ok = n > 0 && ppSettingsUnpack(record, static_cast<size_t>(n), current);
  if (!ok) {
    current = ppSettingsDefaults();
  }
  Serial.println(ok ? "Settings: loaded" : "Settings: defaults (no valid record)");
}

const PpSettings& ppSettings()
{
  return current;
}

void ppSettingsSetAnimations(bool on)
{
  if (current.animations == on) {
    return;
  }
  current.animations = on;
  save();
}

void ppSettingsSetPokegachi(bool on)
{
  if (current.pokegachi == on) {
    return;
  }
  current.pokegachi = on;
  save();
}

void ppSettingsSetScreenSleep(uint8_t index)
{
  if (index >= PP_SCREEN_SLEEP_COUNT || current.screenSleep == index) {
    return;
  }
  current.screenSleep = index;
  save();
}

void ppSettingsSetBacklight(uint8_t index)
{
  if (index >= PP_BACKLIGHT_COUNT || current.backlight == index) {
    return;
  }
  current.backlight = index;
  save();
}

void ppSettingsSetPack(const char* id)
{
  if (id == nullptr) {
    return;
  }
  size_t len = strlen(id);
  if (len > PP_SETTINGS_PACK_ID_MAX) {
    return;
  }
  for (size_t i = 0; i < len; i++) {
    char c = id[i];
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))) {
      return;
    }
  }
  if (strcmp(current.pack, id) == 0) {
    return;
  }
  memset(current.pack, 0, sizeof(current.pack));
  memcpy(current.pack, id, len);
  save();
}
