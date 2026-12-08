#pragma once

#include <stdint.h>

#include "pp_feedback_logic.h"

// Screen + settings menu (CLUE). On boards without a display every call is a no-op
// and ppUiOwnsButtons() is always false.
//
// CLUE controls:
//   hold A 5 s     factory reset (handled by the lifecycle code, not here)
//   hold A+B 1.5 s open the settings menu; B = next, A = select. Back is the
//                  first row of every list. It closes after 20 s without a press.
//   A or B         wake the screen for 30 s (5 s while disconnected)
// A catch, flee or spin does not light a dark screen (battery); it only counts.
// The animations play when the screen is already lit.
//
// PokeGachi (menu: PokeGachi > Enabled, OFF by default). Off, the home screen is
// the text screen above and nothing below applies. On:
//   the home screen is the pet face: identity and link word on top, the pet's
//   sprite (an empty ball before a pet), name, stage and the three tracks, the
//   berries and opponents (the sleep countdown takes that line while it runs),
//   then the last event text or the counters. The reset bar draws over the
//   lines under the sprite.
//   B x5 in 2 s    open the PokeGachi page: Feed, Play, Battle, Evolve (Retire
//                  for a final form), Pokedex, Sanctuary, Enabled, Reset game.
//                  The same page is the PokeGachi row of the settings menu.
//   Feed, Play, Evolve and a battle's end show a result card for about 2 s or
//   until a press, then go back to the page. Play first shows the pet chasing
//   something about 5 s and Evolve a flicker between the two forms; any button skips
//   either one and goes to the card. A pet that arrives is announced
//   by a card on the next lit home screen.
//   battle         B = next pick, A = throw; first to two round wins. The menu
//                  timeout waits; the screen sleep abandons the battle with no
//                  result.
//
// Touch screens (PP_HAS_TOUCH): taps act only on a lit screen whose lit period a
// button press started, and only with both buttons up; a touch never lights the
// screen. A tap keeps the screen lit as a press does. Home (PokeGachi on): Feed,
// Play and Battle run that row of the PokeGachi page and come back home (also
// when FULL; not with no pet); the pet opens the page. Menu: a tap on a row
// selects it. Battle: a tap on a pick throws it. A card, play chase or evolve
// flicker: a tap anywhere closes or skips it, as A does.
void ppDisplayBegin();
void ppDisplayUpdate();
// Test commands typed over serial. True when `cmd` was one of them:
//   pet <id> [s]      the pet becomes creature <id> of the active pack (s: shiny)
//   art <number> [s]  the pet's rich art is read from this number of the pack's art set
//   art off           back to the number the pack names
//   demo | demo off   plays a fixed 75 s script of GO events on the 1.47 stage (rich art
//                     only): for a recording. Nothing in it reaches the game or the save,
//                     and no identity name is shown while it runs.
bool ppDisplayDebugCommand(const char* cmd);
// The scripted demo can play now: the 1.47 home stage, a pet with rich art, Animations on.
// The settings menu shows its Demo row only then.
bool ppDisplayDemoAvailable();
void ppDisplayOnEvent(PpFeedbackEvent event);
void ppDisplayOnFactoryReset();
// The disconnected System OFF timer, so the screen can show a countdown.
void ppDisplaySetSleepDeadline(bool armed, uint32_t atMs);
void ppDisplayShutdown();

// True while the menu, a PokeGachi card, battle, play walk or evolve flicker, or
// a two-button gesture is using the buttons, so the hold-A factory reset must not fire.
bool ppUiOwnsButtons();

// True when the screen is off (or there is none). A menu action's save waits for it, so the
// flash write never stalls an animation or a press.
bool ppDisplayDark();

// The Backlight setting changed: a lit screen takes the new level at once. Does
// nothing on a board that cannot dim.
void ppDisplayApplyBacklight();
