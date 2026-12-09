// Host test for pp_menu_items: the settings menu rows, with and without a Backlight row.
// Built by tests/run.sh (menuitems) with the preview stubs for the flash-backed units.

#include <cstdio>
#include <cstring>

#include "menu_stubs.h"
#include "pack_file.h"
#include "pp_gachi_sprites.h"
#include "pp_board.h"
#include "pp_menu_items.h"
#include "pp_settings.h"

static int failures = 0;

#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) {                                                     \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);      \
      ++failures;                                                      \
    }                                                                  \
  } while (0)

// Labels of the rows the user sees on the top page (hidden rows left out).
static int topLabels(const PpMenu& m, const char* out[8])
{
  int n = 0;
  const PpMenuPage& p = m.pages[0];
  for (uint8_t i = 0; i < p.itemCount; ++i) {
    if (m.provider->hidden != nullptr && m.provider->hidden(0, i)) {
      continue;
    }
    out[n++] = p.items[i].label;
  }
  return n;
}

static void testTodaysMenuWithoutDimming()
{
  gStubGachiEnabled = false;
  const char* l[8];
  int n = topLabels(ppSettingsMenuFor(false), l);
  CHECK(n == 5);
  CHECK(std::strcmp(l[4], "Update") == 0);
  CHECK(std::strcmp(l[0], "Identity") == 0);
  CHECK(std::strcmp(l[1], "Animations") == 0);
  CHECK(std::strcmp(l[2], "Sleep") == 0);
  CHECK(std::strcmp(l[3], "PokeGachi") == 0);
  CHECK(&ppSettingsMenuFor(PP_HAS_BACKLIGHT_DIM != 0) == &ppSettingsMenu());
  CHECK(&ppSettingsMenu() == &ppSettingsMenuFor(false));  // the CLUE cannot dim
  gStubGachiEnabled = true;
  n = topLabels(ppSettingsMenuFor(false), l);
  CHECK(n == 5);
  CHECK(std::strcmp(l[3], "PokeGachi") == 0);
}

static void testBacklightRow()
{
  const PpMenu& m = ppSettingsMenuFor(true);
  for (int g = 0; g < 2; ++g) {
    gStubGachiEnabled = (g == 1);
    const char* l[8];
    int n = topLabels(m, l);
    CHECK(n == 6);
    CHECK(std::strcmp(l[5], "Update") == 0);
    CHECK(std::strcmp(l[2], "Sleep") == 0);
    CHECK(std::strcmp(l[3], "Backlight") == 0);
    CHECK(std::strcmp(l[4], "PokeGachi") == 0);
  }
  const PpMenuItem& row = m.pages[0].items[3];
  CHECK(row.kind == PP_MENU_CHOICE);
  CHECK(m.provider->choiceCount(row.id) == 3);
  CHECK(std::strcmp(m.provider->choiceText(row.id, 0), "LOW") == 0);
  CHECK(std::strcmp(m.provider->choiceText(row.id, 1), "MID") == 0);
  CHECK(std::strcmp(m.provider->choiceText(row.id, 2), "HIGH") == 0);
  CHECK(m.provider->choiceCurrent(row.id) == 1);
  m.provider->choiceSet(row.id, 2);
  CHECK(ppSettings().backlight == 2);
}

static void testPokegachiRowStillWorksOnBothMenus()
{
  for (int dim = 0; dim < 2; ++dim) {
    const PpMenu& m = ppSettingsMenuFor(dim != 0);
    uint8_t row = dim != 0 ? 5 : 4;  // Back, Identity, Animations, Sleep, [Backlight], PokeGachi
    gStubGachiEnabled = false;
    PpMenuState st = {};
    ppMenuOpen(st, m, 1000);
    CHECK(ppMenuRowCount(st, m) == row + 2);  // Update is the last row
    PpMenuResult r = ppMenuSelectRow(st, m, row, 1000);
    CHECK(r.outcome == PP_MENU_OUT_ACTION);
    CHECK(r.id == PP_MENU_ACTION_GACHI_ENABLE);
    gStubGachiEnabled = true;
    ppMenuOpen(st, m, 1000);
    CHECK(ppMenuRowCount(st, m) == row + 2);  // Update is the last row
    r = ppMenuSelectRow(st, m, row, 1000);
    CHECK(r.outcome == PP_MENU_OUT_REDRAW);
    CHECK(st.depth == 1);
    CHECK(st.page[1] == ppMenuPagePokegachi());
  }
}

// Update is the last row of both menus. It opens a confirm page whose first real
// row is the safe one; only the second asks for the bootloader.
static void testUpdateRowAsksFirst()
{
  for (int dim = 0; dim < 2; ++dim) {
    const PpMenu& m = ppSettingsMenuFor(dim != 0);
    gStubGachiEnabled = false;
    PpMenuState st = {};
    ppMenuOpen(st, m, 1000);
    uint8_t last = static_cast<uint8_t>(ppMenuRowCount(st, m) - 1);
    PpMenuResult r = ppMenuSelectRow(st, m, last, 1000);
    CHECK(r.outcome == PP_MENU_OUT_REDRAW);
    CHECK(st.depth == 1);
    CHECK(ppMenuRowCount(st, m) == 3);  // Back, No, Yes
    r = ppMenuSelectRow(st, m, 1, 1000);
    CHECK(r.outcome == PP_MENU_OUT_ACTION);
    CHECK(r.id == PP_MENU_ACTION_UPDATE_NO);
    r = ppMenuSelectRow(st, m, 2, 1000);
    CHECK(r.outcome == PP_MENU_OUT_ACTION);
    CHECK(r.id == PP_MENU_ACTION_UPDATE_YES);
  }
}

// The demo is started from PokeGachi > Settings, on a board and pet that can play it. The
// row is not there otherwise, so the other boards' menu is as it was.
static void testDemoRow()
{
  for (int dim = 0; dim < 2; ++dim) {
    const PpMenu& m = ppSettingsMenuFor(dim != 0);
    gStubGachiEnabled = true;
    const uint8_t gachiRow = dim != 0 ? 5 : 4;
    for (int can = 0; can < 2; ++can) {
      gStubDemoAvailable = can != 0;
      PpMenuState st = {};
      ppMenuOpen(st, m, 1000);
      ppMenuSelectRow(st, m, gachiRow, 1000);                       // PokeGachi
      const uint8_t settings = static_cast<uint8_t>(ppMenuRowCount(st, m) - 1);
      ppMenuSelectRow(st, m, settings, 1000);                       // Settings, its last row
      CHECK(st.depth == 2);
      // Back, Enabled, [Demo], Reset game (one pack: no Pack row).
      CHECK(ppMenuRowCount(st, m) == (can ? 4 : 3));
      if (can) {
        PpMenuResult r = ppMenuSelectRow(st, m, 2, 1000);
        CHECK(r.outcome == PP_MENU_OUT_ACTION);
        CHECK(r.id == PP_MENU_ACTION_DEMO);
      }
      PpMenuResult last = ppMenuSelectRow(st, m, static_cast<uint8_t>(ppMenuRowCount(st, m) - 1), 1000);
      CHECK(last.outcome == PP_MENU_OUT_REDRAW && st.depth == 3);   // Reset game still opens its page
    }
  }
  gStubDemoAvailable = false;
}

// The Species page. A roster pack lists only what was raised, under a row with the count;
// a pack with pictures lists every creature, unknown ones as "???", as before.
static void testSpeciesPageOfARoster()
{
  static PpPack roster;
  static PpPack trio;
  CHECK(ppPackOpen(testPackSource(0, "../packs/roster.pgpk"), roster) == PP_PACK_OK);
  CHECK(ppPackOpen(testPackSource(1, "../packs/trio.pgpk"), trio) == PP_PACK_OK);
  const PpMenuProvider& p = *ppSettingsMenuFor(false).provider;
  ppGachiInit(gStubGachi, 1);

  ppGachiSetActivePack(&roster);
  CHECK(p.listCount(PP_MENU_LIST_POKEDEX) == 1);
  CHECK(std::strcmp(p.listText(PP_MENU_LIST_POKEDEX, 0), "0 / 7") == 0);
  CHECK(std::strcmp(p.listText(PP_MENU_LIST_POKEDEX, 1), "") == 0);

  ppGachiDexMark(gStubGachi, 320, true);
  ppGachiDexMark(gStubGachi, 300, false);
  CHECK(p.listCount(PP_MENU_LIST_POKEDEX) == 3);
  CHECK(std::strcmp(p.listText(PP_MENU_LIST_POKEDEX, 0), "2 / 7") == 0);
  CHECK(std::strcmp(p.listText(PP_MENU_LIST_POKEDEX, 1), "ALPHA") == 0);    // in the pack's order
  CHECK(std::strcmp(p.listText(PP_MENU_LIST_POKEDEX, 2), "SOLO *") == 0);
  CHECK(std::strcmp(p.listText(PP_MENU_LIST_POKEDEX, 3), "") == 0);

  // Another pack is chosen, and back: the page follows.
  ppGachiSetActivePack(&trio);
  PpCreature first;
  CHECK(ppPackCreatureAt(trio, 0, first));
  CHECK(p.listCount(PP_MENU_LIST_POKEDEX) == trio.creatureCount);
  CHECK(std::strcmp(p.listText(PP_MENU_LIST_POKEDEX, 0), "???") == 0);
  ppGachiDexMark(gStubGachi, first.id, false);
  CHECK(std::strcmp(p.listText(PP_MENU_LIST_POKEDEX, 0), first.name) == 0);
  CHECK(std::strcmp(p.listText(PP_MENU_LIST_POKEDEX, 1), "???") == 0);
  ppGachiSetActivePack(&roster);
  CHECK(p.listCount(PP_MENU_LIST_POKEDEX) == 3);
  CHECK(std::strcmp(p.listText(PP_MENU_LIST_POKEDEX, 0), "2 / 7") == 0);

  ppGachiSetActivePack(nullptr);
  ppGachiInit(gStubGachi, 1);
}

int main()
{
  testSpeciesPageOfARoster();
  testDemoRow();
  testTodaysMenuWithoutDimming();
  testBacklightRow();
  testPokegachiRowStillWorksOnBothMenus();
  testUpdateRowAsksFirst();
  if (failures == 0) {
    std::printf("menu_items: all passed\n");
    return 0;
  }
  std::printf("menu_items: %d failure(s)\n", failures);
  return 1;
}
