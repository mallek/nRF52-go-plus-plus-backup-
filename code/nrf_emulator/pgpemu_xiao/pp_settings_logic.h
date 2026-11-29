#pragma once

#include <stddef.h>
#include <stdint.h>

// User settings and their saved record. Pure: no Arduino, no hardware. Compiled
// into the sketch and also by the host tests in tests/settings/.
//
// To add a setting: add a one-byte field to PpSettings, give it a default in
// ppSettingsDefaults(), and add one line to each of the two field tables in
// pp_settings_logic.cpp. The 8 pack id bytes follow the one-byte fields in the saved
// record, so a new one-byte field shifts them: it needs a PP_SETTINGS_VERSION bump
// (older records are then ignored and reset to defaults). Never add one without it.
static constexpr uint8_t PP_SETTINGS_PACK_ID_MAX = 8;

struct PpSettings {
  bool animations;  // catch, spin, ready and boot animations
  bool pokegachi;   // the pet game (stored only for now)
  uint8_t screenSleep;  // index into the screen sleep times below
  char pack[PP_SETTINGS_PACK_ID_MAX + 1];  // active pack id (a-z, 0-9); "" = the build's default pack
};

// Screen sleep choices, in menu order: 10 s, 30 s, 1 min, 2 min.
static constexpr uint8_t PP_SCREEN_SLEEP_COUNT = 4;
static constexpr uint8_t PP_SCREEN_SLEEP_DEFAULT = 1;

static constexpr uint8_t PP_SETTINGS_VERSION = 1;
static constexpr size_t PP_SETTINGS_MAX_RECORD = 32;

PpSettings ppSettingsDefaults();

// How long the screen stays lit after a press. A bad index gives the default.
uint32_t ppSettingsScreenSleepMs(const PpSettings& s);

// Record: [0] version, [1] payload length N, [2 .. 2+N) one byte per field in
// struct order (on/off fields 0 or 1, choice fields their index), then the pack id as
// 8 bytes, zero padded, [2+N] checksum. A record without the pack id keeps "". A pack id
// with any byte outside a-z, 0-9 or a trailing zero becomes "". Returns bytes written, 0 if cap is too small.
size_t ppSettingsPack(const PpSettings& s, uint8_t* out, size_t cap);

// Always leaves `out` valid. Returns false (and out = defaults) on a bad record.
// A shorter payload from an older build keeps defaults for the fields it lacks.
bool ppSettingsUnpack(const uint8_t* in, size_t len, PpSettings& out);
