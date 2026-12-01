#pragma once

#include "pp_settings_logic.h"

// Saved user settings (InternalFS, /settings.bin). Per device, not per identity:
// an identity switch and a factory reset both keep them.
//
// Call ppSettingsBegin() after ppIdentityBegin(), which mounts InternalFS.
// Before that, ppSettings() returns the defaults.
void ppSettingsBegin();
const PpSettings& ppSettings();

// Each setter saves only when the value changes. Call from loop(), never from a
// BLE callback: a flash write blocks.
void ppSettingsSetAnimations(bool on);
void ppSettingsSetPokegachi(bool on);
// index < PP_SCREEN_SLEEP_COUNT; anything else is ignored.
void ppSettingsSetScreenSleep(uint8_t index);
// index < PP_BACKLIGHT_COUNT; anything else is ignored.
void ppSettingsSetBacklight(uint8_t index);
// The active pack id (a-z, 0-9, up to PP_SETTINGS_PACK_ID_MAX characters). Anything longer or
// not a-z or 0-9 is ignored. Saves only when the value changes.
void ppSettingsSetPack(const char* id);
