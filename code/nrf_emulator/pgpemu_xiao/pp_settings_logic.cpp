#include "pp_settings_logic.h"

namespace {

static constexpr uint8_t kFieldCount = 4;

static constexpr uint32_t kScreenSleepMs[PP_SCREEN_SLEEP_COUNT] = { 10000, 30000, 60000, 120000 };
static constexpr uint8_t kBacklightLevel[PP_BACKLIGHT_COUNT] = { 40, 130, 255 };
static constexpr uint8_t kChecksumXor = 0xA5;

uint8_t checksum(const uint8_t* bytes, size_t n)
{
  uint8_t sum = 0;
  for (size_t i = 0; i < n; ++i) {
    sum = static_cast<uint8_t>(sum + bytes[i]);
  }
  return static_cast<uint8_t>(sum ^ kChecksumXor);
}

bool validIdChar(char c)
{
  return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
}

// Field tables: index = position in the record payload.
uint8_t fieldGet(const PpSettings& s, uint8_t index)
{
  switch (index) {
    case 0: {
      return s.animations ? 1 : 0;
    }
    case 1: {
      return s.pokegachi ? 1 : 0;
    }
    case 2: {
      return s.screenSleep;
    }
    case 3: {
      return s.backlight;
    }
    default: {
      return 0;
    }
  }
}

// Highest value a saved field may hold; anything above keeps the default.
uint8_t fieldMax(uint8_t index)
{
  switch (index) {
    case 2: {
      return PP_SCREEN_SLEEP_COUNT - 1;
    }
    case 3: {
      return PP_BACKLIGHT_COUNT - 1;
    }
    default: {
      return 1;
    }
  }
}

void fieldSet(PpSettings& s, uint8_t index, uint8_t value)
{
  switch (index) {
    case 0: {
      s.animations = (value == 1);
      break;
    }
    case 1: {
      s.pokegachi = (value == 1);
      break;
    }
    case 2: {
      s.screenSleep = value;
      break;
    }
    case 3: {
      s.backlight = value;
      break;
    }
    default: {
      break;
    }
  }
}

}  // namespace

PpSettings ppSettingsDefaults()
{
  PpSettings s;
  s.animations = true;
  s.pokegachi = false;
  s.screenSleep = PP_SCREEN_SLEEP_DEFAULT;
  s.backlight = PP_BACKLIGHT_DEFAULT;
  s.pack[0] = '\0';
  return s;
}

uint32_t ppSettingsScreenSleepMs(const PpSettings& s)
{
  uint8_t index = s.screenSleep < PP_SCREEN_SLEEP_COUNT ? s.screenSleep : PP_SCREEN_SLEEP_DEFAULT;
  return kScreenSleepMs[index];
}

uint8_t ppSettingsBacklightLevel(const PpSettings& s)
{
  uint8_t index = s.backlight < PP_BACKLIGHT_COUNT ? s.backlight : PP_BACKLIGHT_DEFAULT;
  return kBacklightLevel[index];
}

size_t ppSettingsPack(const PpSettings& s, uint8_t* out, size_t cap)
{
  size_t total = static_cast<size_t>(kFieldCount) + PP_SETTINGS_PACK_ID_MAX + 3;
  if (out == nullptr || cap < total) {
    return 0;
  }
  out[0] = PP_SETTINGS_VERSION;
  out[1] = kFieldCount + PP_SETTINGS_PACK_ID_MAX;
  for (uint8_t i = 0; i < kFieldCount; ++i) {
    out[2 + i] = fieldGet(s, i);
  }
  // An id with any bad character is written as all zeros (no pack), never as its valid prefix.
  uint8_t idLen = 0;
  while (idLen < PP_SETTINGS_PACK_ID_MAX && s.pack[idLen] != '\0' && validIdChar(s.pack[idLen])) {
    ++idLen;
  }
  if (idLen < PP_SETTINGS_PACK_ID_MAX && s.pack[idLen] != '\0') {
    idLen = 0;
  }
  for (uint8_t i = 0; i < PP_SETTINGS_PACK_ID_MAX; ++i) {
    out[2 + kFieldCount + i] = i < idLen ? static_cast<uint8_t>(s.pack[i]) : 0;
  }
  out[total - 1] = checksum(out, total - 1);
  return total;
}

bool ppSettingsUnpack(const uint8_t* in, size_t len, PpSettings& out)
{
  out = ppSettingsDefaults();
  if (in == nullptr || len < 3) {
    return false;
  }
  if (in[0] != PP_SETTINGS_VERSION) {
    return false;
  }
  size_t payload = in[1];
  if (payload + 3 > len) {
    return false;
  }
  if (in[2 + payload] != checksum(in, 2 + payload)) {
    return false;
  }
  // The pack id is the last PACK_ID_MAX bytes of the payload, so the field count is N minus 8.
  // A payload shorter than that (the first menu build: two fields, no id) is fields only.
  bool hasPack = payload >= static_cast<size_t>(PP_SETTINGS_PACK_ID_MAX) + 3;
  size_t fields = hasPack ? payload - PP_SETTINGS_PACK_ID_MAX : payload;
  for (uint8_t i = 0; i < kFieldCount && i < fields; ++i) {
    uint8_t raw = in[2 + i];
    if (raw <= fieldMax(i)) {
      fieldSet(out, i, raw);
    }
  }
  if (hasPack) {
    const uint8_t* id = in + 2 + fields;
    uint8_t idn = 0;
    while (idn < PP_SETTINGS_PACK_ID_MAX && id[idn] != 0 && validIdChar(static_cast<char>(id[idn]))) {
      ++idn;
    }
    bool clean = true;
    for (uint8_t i = idn; i < PP_SETTINGS_PACK_ID_MAX; ++i) {
      if (id[i] != 0) {
        clean = false;
      }
    }
    if (clean) {
      for (uint8_t i = 0; i < idn; ++i) {
        out.pack[i] = static_cast<char>(id[i]);
      }
      out.pack[idn] = '\0';
    }
  }
  return true;
}
