#include "pp_menu_items.h"

#include <stdio.h>

#include "pp_board.h"
#include "pp_display.h"
#include "pp_gachi.h"
#include "pp_gachi_sprites.h"
#include "pp_identity.h"
#include "pp_settings.h"

namespace {

// Provider ids for the rows of the pages.
enum : uint8_t {
  kIdIdentity = 0,
  kIdAnimations,
  kIdPokegachi,
  kIdScreenSleep,
  kIdPokedex,
  kIdSanctuary,
  kIdEnabled,
  kIdReset,
  kIdSpecies,
  kIdGachiSettings,
  kIdPack = 30,  // clear of the ACTION ids (10 and up) that share the value text switch
  kIdBacklight = 31,
  kIdUpdate = 32
};

static constexpr uint8_t kPageIdentity = 1;
static constexpr uint8_t kPagePokegachi = 2;
static constexpr uint8_t kPagePokedex = 3;
static constexpr uint8_t kPageSpecies = 4;
static constexpr uint8_t kPageSanctuary = 5;
static constexpr uint8_t kPageGachiSettings = 6;
static constexpr uint8_t kPageReset = 7;
static constexpr uint8_t kPagePacks = 8;
static constexpr uint8_t kPageUpdate = 9;

// Positions in the item arrays below of the rows that come and go.
static constexpr uint8_t kTopItemGachiOff = 3;   // "PokeGachi OFF": turns the game on
static constexpr uint8_t kTopItemGachiOn = 4;    // "PokeGachi >": opens its page
static constexpr uint8_t kGachiItemAdvance = 0;  // Evolve or Retire, only when the pet is ready
static constexpr uint8_t kSettingsItemPack = 1;  // Pack, only when the build has two or more packs
static constexpr uint8_t kSettingsItemDemo = 2;  // Demo, only where the stage can play it

// A view holds the text pointers of every visible row at once, so each formatted
// text needs its own slot until the next view is built. One view needs at most
// PP_MENU_MAX_VISIBLE slots; the ring is twice that plus slack.
static constexpr uint8_t kTextLen = 24;   // "<name> <raised>/<total>" with a 10 character name and two 5 digit counts
static constexpr uint8_t kRingSize = 2 * (PP_MENU_MAX_VISIBLE + 1);
static char gRing[kRingSize][kTextLen];
static uint8_t gRingNext = 0;

static char* ringSlot()
{
  char* slot = gRing[gRingNext];
  gRingNext = static_cast<uint8_t>((gRingNext + 1) % kRingSize);
  slot[0] = '\0';
  return slot;
}

// One multi-choice setting: its texts in step order, and how to read and write
// the current choice.
struct ChoiceSetting {
  uint8_t id;
  uint8_t count;
  const char* const* texts;
  uint8_t (*get)();
  void (*set)(uint8_t n);
};

static const char* const kOnOff[] = { "ON", "OFF" };
static const char* const kOffOn[] = { "OFF", "ON" };
// Same order as the times in pp_settings_logic.cpp.
static const char* const kScreenSleep[PP_SCREEN_SLEEP_COUNT] = { "10s", "30s", "1m", "2m" };
static const char* const kBacklight[PP_BACKLIGHT_COUNT] = { "LOW", "MID", "HIGH" };

static uint8_t getAnimations()
{
  return ppSettings().animations ? 0 : 1;
}

static void setAnimations(uint8_t n)
{
  ppSettingsSetAnimations(n == 0);
}

static uint8_t getEnabled()
{
  return ppGachiEnabled() ? 1 : 0;
}

static void setEnabled(uint8_t n)
{
  ppGachiSetEnabled(n == 1);
}

static uint8_t getScreenSleep()
{
  return ppSettings().screenSleep;
}

static void setScreenSleep(uint8_t n)
{
  ppSettingsSetScreenSleep(n);
}

static uint8_t getBacklight()
{
  return ppSettings().backlight;
}

static void setBacklight(uint8_t n)
{
  ppSettingsSetBacklight(n);
  // The lit screen shows the new level at once.
  ppDisplayApplyBacklight();
}

static const ChoiceSetting kChoices[] = {
  { kIdAnimations, 2, kOnOff, getAnimations, setAnimations },
  { kIdEnabled, 2, kOffOn, getEnabled, setEnabled },
  { kIdScreenSleep, PP_SCREEN_SLEEP_COUNT, kScreenSleep, getScreenSleep, setScreenSleep },
  { kIdBacklight, PP_BACKLIGHT_COUNT, kBacklight, getBacklight, setBacklight },
};

static const ChoiceSetting* findChoice(uint8_t id)
{
  for (const ChoiceSetting& c : kChoices) {
    if (c.id == id) {
      return &c;
    }
  }
  return nullptr;
}

static uint8_t choiceCount(uint8_t id)
{
  const ChoiceSetting* c = findChoice(id);
  return c != nullptr ? c->count : 0;
}

static uint8_t choiceCurrent(uint8_t id)
{
  const ChoiceSetting* c = findChoice(id);
  return c != nullptr ? c->get() : 0;
}

static const char* choiceText(uint8_t id, uint8_t n)
{
  const ChoiceSetting* c = findChoice(id);
  if (c == nullptr || n >= c->count) {
    return "";
  }
  return c->texts[n];
}

static void choiceSet(uint8_t id, uint8_t n)
{
  const ChoiceSetting* c = findChoice(id);
  if (c != nullptr && n < c->count) {
    c->set(n);
  }
}

// "off" with PokeGachi off, "no pet" with it on and no pet, else nullptr.
static const char* offOrNoPet()
{
  if (!ppGachiEnabled()) {
    return "off";
  }
  if (!ppGachiState().hasPet) {
    return "no pet";
  }
  return nullptr;
}

static const char* countText(uint8_t n, const char* suffix)
{
  char* t = ringSlot();
  snprintf(t, kTextLen, "%u %s", static_cast<unsigned>(n), suffix);
  return t;
}

static const char* valueText(uint8_t id)
{
  const PpGachiState& g = ppGachiState();
  const char* gate;
  switch (id) {
    case kIdIdentity:
      return ppIdentityName(ppIdentityActive());
    case kIdPokegachi:
    case kIdUpdate:
      return ">";
    case PP_MENU_ACTION_GACHI_ENABLE:
      // No pack in the build: nothing to turn on (the display ignores the press).
      return ppGachiAvailable() ? "OFF" : "no pack";
    case kIdPack:
    case PP_MENU_ACTION_GACHI_RESET_YES:
      return ppGachiActivePack().name;
    case PP_MENU_ACTION_GACHI_FEED:
      gate = offOrNoPet();
      return gate != nullptr ? gate : countText(g.berries, "berries");
    case PP_MENU_ACTION_GACHI_PLAY:
      if (!ppGachiEnabled()) {
        return "";
      }
      return g.hasPet ? "" : "no pet";
    case PP_MENU_ACTION_GACHI_BATTLE:
      gate = offOrNoPet();
      return gate != nullptr ? gate : countText(g.opponentCount, "waiting");
    case PP_MENU_ACTION_GACHI_ADVANCE:
      gate = offOrNoPet();
      if (gate != nullptr) {
        return gate;
      }
      return ppGachiReady(g, ppGachiActivePack()) ? "READY" : "not yet";
    case kIdPokedex:
    case kIdSpecies: {
      char* t = ringSlot();
      snprintf(t, kTextLen, "%u/%u", static_cast<unsigned>(ppGachiDexRaisedCount(g, ppGachiActivePack())),
               static_cast<unsigned>(ppGachiActivePack().creatureCount));
      return t;
    }
    case kIdSanctuary: {
      char* t = ringSlot();
      snprintf(t, kTextLen, "%u", static_cast<unsigned>(g.sanctuaryCount));
      return t;
    }
    default:
      return "";
  }
}

// Only the Evolve row changes its label: a final form retires.
static const char* labelText(uint8_t id)
{
  if (id == PP_MENU_ACTION_GACHI_ADVANCE) {
    const PpGachiState& g = ppGachiState();
    if (g.hasPet && ppGachiIsFinalForm(g, ppGachiActivePack())) {
      return "Retire";
    }
  }
  return nullptr;
}

static uint8_t listCount(uint8_t listId)
{
  switch (listId) {
    case PP_MENU_ACTION_IDENTITY:
      return ppIdentityCount();
    case PP_MENU_LIST_POKEDEX: {
      // A menu list holds at most 255 rows. A roster: the count row, then what was raised.
      const PpPack& pack = ppGachiActivePack();
      const uint16_t count = ppPackIsRoster(pack)
                                 ? static_cast<uint16_t>(1 + ppGachiDexRaisedCount(ppGachiState(), pack))
                                 : pack.creatureCount;
      return static_cast<uint8_t>(count < 255 ? count : 255);
    }
    case PP_MENU_LIST_SANCTUARY:
      return ppGachiState().sanctuaryCount;
    case PP_MENU_LIST_PACKS:
      return ppGachiPackCount();
    default:
      return 0;
  }
}

// A pack with pictures lists every creature, "???" until it is raised. A roster is too long
// for that: its first row is "<raised> / <total>" and the rest are the raised creatures.
static const char* pokedexText(uint8_t n)
{
  const PpGachiState& g = ppGachiState();
  const PpPack& pack = ppGachiActivePack();
  PpCreature c;
  if (ppPackIsRoster(pack)) {
    if (n == 0) {
      char* t = ringSlot();
      snprintf(t, kTextLen, "%u / %u", static_cast<unsigned>(ppGachiDexRaisedCount(g, pack)),
               static_cast<unsigned>(pack.creatureCount));
      return t;
    }
    if (!ppGachiDexRaisedAt(g, pack, static_cast<uint16_t>(n - 1), c)) {
      return "";
    }
  } else if (!ppPackCreatureAt(pack, n, c) || !ppGachiDexRaised(g, c.id)) {
    return "???";
  }
  char* t = ringSlot();
  snprintf(t, kTextLen, "%s%s", c.name, ppGachiDexShiny(g, c.id) ? " *" : "");
  return t;
}

static const char* sanctuaryText(uint8_t n)
{
  const PpGachiState& g = ppGachiState();
  if (n >= g.sanctuaryCount) {
    return "";
  }
  const PpGachiRetired& r = g.sanctuary[g.sanctuaryCount - 1 - n];  // newest first
  PpCreature sp;
  bool known = ppGachiCreature(r.dex, sp);
  char* t = ringSlot();
  snprintf(t, kTextLen, "%s %uW%s", known ? sp.name : "?", static_cast<unsigned>(r.battlesWon),
           r.shiny ? " *" : "");
  return t;
}

// "<name> <raised>/<total>", for example "SHAPES 2/6".
static const char* packText(uint8_t n)
{
  uint16_t raised = 0;
  uint16_t total = 0;
  if (!ppGachiPackDex(n, raised, total)) {
    return ppGachiPackAt(n).name;
  }
  char* t = ringSlot();
  snprintf(t, kTextLen, "%s %u/%u", ppGachiPackAt(n).name, static_cast<unsigned>(raised),
           static_cast<unsigned>(total));
  return t;
}

static const char* listText(uint8_t listId, uint8_t n)
{
  switch (listId) {
    case PP_MENU_ACTION_IDENTITY:
      return n < ppIdentityCount() ? ppIdentityName(n) : "";
    case PP_MENU_LIST_POKEDEX:
      return n < listCount(PP_MENU_LIST_POKEDEX) ? pokedexText(n) : "";
    case PP_MENU_LIST_SANCTUARY:
      return sanctuaryText(n);
    case PP_MENU_LIST_PACKS:
      return n < ppGachiPackCount() ? packText(n) : "";
    default:
      return "";
  }
}

static uint8_t listActive(uint8_t listId)
{
  if (listId == PP_MENU_LIST_PACKS) {
    return ppGachiActivePackIndex();
  }
  return listId == PP_MENU_ACTION_IDENTITY ? ppIdentityActive() : PP_MENU_NONE;
}

// Rows that come and go. The settings menu shows one PokeGachi row: a switch
// while the game is off, a way in while it is on. The PokeGachi page shows
// Evolve (or Retire) only when the pet is ready for it.
static bool hiddenAt(uint8_t page, uint8_t item, uint8_t topShift)
{
  if (page == 0) {
    if (item == kTopItemGachiOff + topShift) {
      return ppGachiEnabled();
    }
    if (item == kTopItemGachiOn + topShift) {
      return !ppGachiEnabled();
    }
    return false;
  }
  if (page == kPagePokegachi && item == kGachiItemAdvance) {
    return !(ppGachiEnabled() && ppGachiReady(ppGachiState(), ppGachiActivePack()));
  }
  if (page == kPageGachiSettings && item == kSettingsItemPack) {
    return ppGachiPackCount() < 2;
  }
  if (page == kPageGachiSettings && item == kSettingsItemDemo) {
    return !ppDisplayDemoAvailable();
  }
  return false;
}

// The top page of a board that can dim has one more row (Backlight) before the PokeGachi rows,
// so those two sit one place later and need their own provider.
static bool hidden(uint8_t page, uint8_t item)
{
  return hiddenAt(page, item, 0);
}

static bool hiddenDim(uint8_t page, uint8_t item)
{
  return hiddenAt(page, item, 1);
}

static const PpMenuProvider kProvider = { choiceCount, choiceCurrent, choiceText, choiceSet,
                                          valueText,   listCount,     listText,   listActive,
                                          labelText,   hidden };
static const PpMenuProvider kProviderDim = { choiceCount, choiceCurrent, choiceText, choiceSet,
                                             valueText,   listCount,     listText,   listActive,
                                             labelText,   hiddenDim };

static const PpMenuItem kTopItems[] = {
  { "Identity", PP_MENU_SUBMENU, kIdIdentity, kPageIdentity },
  { "Animations", PP_MENU_CHOICE, kIdAnimations, 0 },
  { "Sleep", PP_MENU_CHOICE, kIdScreenSleep, 0 },
  { "PokeGachi", PP_MENU_ACTION, PP_MENU_ACTION_GACHI_ENABLE, 0 },      // kTopItemGachiOff
  { "PokeGachi", PP_MENU_SUBMENU, kIdPokegachi, kPagePokegachi },       // kTopItemGachiOn
  { "Update", PP_MENU_SUBMENU, kIdUpdate, kPageUpdate },
};

// The same page with a Backlight row after Sleep: boards that can dim their backlight.
static const PpMenuItem kTopItemsDim[] = {
  { "Identity", PP_MENU_SUBMENU, kIdIdentity, kPageIdentity },
  { "Animations", PP_MENU_CHOICE, kIdAnimations, 0 },
  { "Sleep", PP_MENU_CHOICE, kIdScreenSleep, 0 },
  { "Backlight", PP_MENU_CHOICE, kIdBacklight, 0 },
  { "PokeGachi", PP_MENU_ACTION, PP_MENU_ACTION_GACHI_ENABLE, 0 },      // kTopItemGachiOff + 1
  { "PokeGachi", PP_MENU_SUBMENU, kIdPokegachi, kPagePokegachi },       // kTopItemGachiOn + 1
  { "Update", PP_MENU_SUBMENU, kIdUpdate, kPageUpdate },
};

static const PpMenuItem kGachiItems[] = {
  { "Evolve", PP_MENU_ACTION, PP_MENU_ACTION_GACHI_ADVANCE, 0 },        // kGachiItemAdvance
  { "Play", PP_MENU_ACTION, PP_MENU_ACTION_GACHI_PLAY, 0 },
  { "Battle", PP_MENU_ACTION, PP_MENU_ACTION_GACHI_BATTLE, 0 },
  { "Feed", PP_MENU_ACTION, PP_MENU_ACTION_GACHI_FEED, 0 },
  { "Pokedex", PP_MENU_SUBMENU, kIdPokedex, kPagePokedex },
  { "Settings", PP_MENU_SUBMENU, kIdGachiSettings, kPageGachiSettings },
};

// The collection: every species raised, and the pets that have retired.
static const PpMenuItem kPokedexItems[] = {
  { "Species", PP_MENU_SUBMENU, kIdSpecies, kPageSpecies },
  { "Sanctuary", PP_MENU_SUBMENU, kIdSanctuary, kPageSanctuary },
};

// How the game behaves. Turning it off lives here, on purpose a few presses away.
static const PpMenuItem kGachiSettingsItems[] = {
  { "Enabled", PP_MENU_CHOICE, kIdEnabled, 0 },
  { "Pack", PP_MENU_SUBMENU, kIdPack, kPagePacks },                     // kSettingsItemPack
  { "Demo", PP_MENU_ACTION, PP_MENU_ACTION_DEMO, 0 },                   // kSettingsItemDemo
  { "Reset game", PP_MENU_SUBMENU, kIdReset, kPageReset },
};

// The safe choice is first, so the cursor opens on it.
static const PpMenuItem kResetItems[] = {
  { "No, keep it", PP_MENU_ACTION, PP_MENU_ACTION_GACHI_RESET_NO, 0 },
  { "Yes, wipe", PP_MENU_ACTION, PP_MENU_ACTION_GACHI_RESET_YES, 0 },
};

// Reboot into the USB bootloader drive. The safe choice is first.
static const PpMenuItem kUpdateItems[] = {
  { "No, back", PP_MENU_ACTION, PP_MENU_ACTION_UPDATE_NO, 0 },
  { "Yes, USB drive", PP_MENU_ACTION, PP_MENU_ACTION_UPDATE_YES, 0 },
};

static const PpMenuPage kPages[] = {
  { "SETTINGS", kTopItems, sizeof(kTopItems) / sizeof(kTopItems[0]), 0 },
  { "IDENTITY", nullptr, 0, PP_MENU_ACTION_IDENTITY },
  { "POKEGACHI", kGachiItems, sizeof(kGachiItems) / sizeof(kGachiItems[0]), 0 },
  { "POKEDEX", kPokedexItems, sizeof(kPokedexItems) / sizeof(kPokedexItems[0]), 0 },
  { "SPECIES", nullptr, 0, PP_MENU_LIST_POKEDEX },
  { "SANCTUARY", nullptr, 0, PP_MENU_LIST_SANCTUARY },
  { "SETTINGS", kGachiSettingsItems, sizeof(kGachiSettingsItems) / sizeof(kGachiSettingsItems[0]), 0 },
  { "RESET GAME?", kResetItems, sizeof(kResetItems) / sizeof(kResetItems[0]), 0 },
  { "PACK", nullptr, 0, PP_MENU_LIST_PACKS },
  { "USB UPDATE?", kUpdateItems, sizeof(kUpdateItems) / sizeof(kUpdateItems[0]), 0 },
};

// Page 0 differs between the two menus; every other page is shared by index.
static const PpMenuPage kPagesDim[] = {
  { "SETTINGS", kTopItemsDim, sizeof(kTopItemsDim) / sizeof(kTopItemsDim[0]), 0 },
  { "IDENTITY", nullptr, 0, PP_MENU_ACTION_IDENTITY },
  { "POKEGACHI", kGachiItems, sizeof(kGachiItems) / sizeof(kGachiItems[0]), 0 },
  { "POKEDEX", kPokedexItems, sizeof(kPokedexItems) / sizeof(kPokedexItems[0]), 0 },
  { "SPECIES", nullptr, 0, PP_MENU_LIST_POKEDEX },
  { "SANCTUARY", nullptr, 0, PP_MENU_LIST_SANCTUARY },
  { "SETTINGS", kGachiSettingsItems, sizeof(kGachiSettingsItems) / sizeof(kGachiSettingsItems[0]), 0 },
  { "RESET GAME?", kResetItems, sizeof(kResetItems) / sizeof(kResetItems[0]), 0 },
  { "PACK", nullptr, 0, PP_MENU_LIST_PACKS },
  { "USB UPDATE?", kUpdateItems, sizeof(kUpdateItems) / sizeof(kUpdateItems[0]), 0 },
};

static const PpMenu kMenu = { kPages, sizeof(kPages) / sizeof(kPages[0]), &kProvider, "A:ok", "B:next" };
static const PpMenu kMenuDim = { kPagesDim, sizeof(kPagesDim) / sizeof(kPagesDim[0]), &kProviderDim, "A:ok", "B:next" };

}  // namespace

const PpMenu& ppSettingsMenuFor(bool canDim)
{
  return canDim ? kMenuDim : kMenu;
}

const PpMenu& ppSettingsMenu()
{
  return ppSettingsMenuFor(PP_HAS_BACKLIGHT_DIM != 0);
}

uint8_t ppMenuPagePokegachi()
{
  return kPagePokegachi;
}
