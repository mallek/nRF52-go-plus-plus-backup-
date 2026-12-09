// Stand-ins for the flash-backed units, so pp_menu_items.cpp builds on the PC.
// Only the functions the menu items call are defined here.

#include "menu_stubs.h"

#include <stdio.h>

#include "pp_display.h"
#include "pp_gachi.h"
#include "pp_identity.h"
#include "pp_settings.h"

PpGachiState gStubGachi;
bool gStubGachiEnabled = true;

static PpSettings gSettings = {true, false, 1, 1, ""};

uint8_t ppIdentityCount() { return 3; }
uint8_t ppIdentityActive() { return 0; }
const char* ppIdentityName(uint8_t index) {
  static const char* const kNames[] = {"TEST1", "TEST2", "TEST3"};
  return index < 3 ? kNames[index] : "";
}

const PpSettings& ppSettings() { return gSettings; }
void ppSettingsSetAnimations(bool on) { gSettings.animations = on; }
void ppSettingsSetPokegachi(bool on) { gSettings.pokegachi = on; }
void ppSettingsSetScreenSleep(uint8_t index) { gSettings.screenSleep = index; }
void ppSettingsSetBacklight(uint8_t index) { gSettings.backlight = index; }
void ppDisplayApplyBacklight() {}
bool gStubDemoAvailable = false;
bool ppDisplayDemoAvailable() { return gStubDemoAvailable; }

bool ppGachiEnabled() { return gStubGachiEnabled; }
void ppGachiSetEnabled(bool on) { gStubGachiEnabled = on; }
const PpGachiState& ppGachiState() { return gStubGachi; }

bool gStubGachiAvailable = true;
uint8_t gStubPackCount = 1;
uint8_t gStubPackActive = 0;

static PpPack gStubPacks[STUB_MAX_PACKS];
static uint8_t gStubRaised[STUB_MAX_PACKS];
static uint8_t gStubTotal[STUB_MAX_PACKS];

void stubSetPack(uint8_t index, const char* name, uint8_t raised, uint8_t total) {
  if (index >= STUB_MAX_PACKS) {
    return;
  }
  ppPackClear(gStubPacks[index]);
  snprintf(gStubPacks[index].name, sizeof(gStubPacks[index].name), "%s", name);
  gStubRaised[index] = raised;
  gStubTotal[index] = total;
}

bool ppGachiAvailable() { return gStubGachiAvailable; }
uint8_t ppGachiPackCount() { return gStubGachiAvailable ? gStubPackCount : 0; }
const PpPack& ppGachiPackAt(uint8_t index) {
  static PpPack none;
  if (index >= gStubPackCount || index >= STUB_MAX_PACKS) {
    ppPackClear(none);
    return none;
  }
  return gStubPacks[index];
}
uint8_t ppGachiActivePackIndex() { return gStubPackActive; }
bool ppGachiPackDex(uint8_t index, uint16_t& raised, uint16_t& total) {
  if (index >= gStubPackCount || index >= STUB_MAX_PACKS) {
    return false;
  }
  raised = gStubRaised[index];
  total = gStubTotal[index];
  return true;
}
