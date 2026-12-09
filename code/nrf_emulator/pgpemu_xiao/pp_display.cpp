#include <Arduino.h>

#include "pp_board.h"
#include "pp_demo_script.h"
#include "pp_diag.h"
#include "pp_anim.h"
#include "pp_anim_logic.h"
#include "pp_display.h"
#include "pp_feedback_battery.h"
#include "pp_gachi.h"
#include "pp_gachi_director.h"
#include "pp_gachi_flow.h"
#include "pp_gachi_locations.h"
#include "pp_gachi_sprites.h"
#include "pp_gachi_stage.h"
#include "pp_gachi_stage_draw.h"
#include "pp_gachi_text.h"
#include "pp_gachi_tracks.h"
#include "pp_gachi_ui.h"
#include "pp_home_condition.h"
#include "pp_version.h"
#include "pp_home_focus.h"
#include "pp_identity.h"
#include "pp_menu_draw.h"
#include "pp_rich_art.h"
#include "pp_menu_items.h"
#include "pp_menu_logic.h"
#include "pp_screen.h"
#include "pp_settings.h"
#include "pp_status_draw.h"
#include "pp_touch_logic.h"

#if PP_HAS_DISPLAY

#include <Adafruit_GFX.h>

#include "pp_gfx_offset.h"

// Battery: the screen stays dark on catch and spin and the panel controller
// sleeps while the backlight is off. Both ideas are from Jack's Plus+ emulator,
// https://github.com/Jackv-makes/nRF52-PoGoPP-Emu (AGPL, same kiyoukan fork).

namespace {

// How long the screen stays lit after a press: the Screen sleep setting.
static uint32_t screenSleepMs()
{
  return ppSettingsScreenSleepMs(ppSettings());
}

// While a PokeGachi card or battle is on screen the player is reading or
// thinking, so the screen stays lit at least this long whatever the Screen
// sleep setting says. A short setting is for glances at the home screen.
static constexpr uint32_t kPlayMinSleepMs = 30000;

static uint32_t playSleepMs()
{
  uint32_t setting = screenSleepMs();
  return setting > kPlayMinSleepMs ? setting : kPlayMinSleepMs;
}

static constexpr uint32_t kComboHoldMs = 1500;
// After an animation the status screen stays lit this long.
static constexpr uint32_t kAfterAnimHoldMs = 5000;
static constexpr uint32_t kAnimFrameMs = 50;
static constexpr uint32_t kDebounceMs = 30;
// After a disconnect the screen shows the state this long, then goes dark; a
// button tap while disconnected shows it again for the same time.
static constexpr uint32_t kDisconnectedShowMs = 5000;
// Keeps the screen lit while a button is held (reset hold, A+B combo).
static constexpr uint32_t kHeldKeepMs = 2000;
// A warning (box full, no balls) on a dark screen lights it this long.
static constexpr uint32_t kWarningShowMs = 8000;
// Must match PHYSICAL_RESET_BUTTON_HOLD_MS in the sketch; only drives the bar.
static constexpr uint32_t kResetHoldMs = 5000;
static constexpr uint32_t kResetHoldShowAfterMs = 700;
static constexpr uint32_t kResetHoldDrawMs = 100;

static constexpr uint16_t kBg = PpColor::Black;
static constexpr uint16_t kFg = PpColor::White;
static constexpr uint16_t kDim = 0x7BEF;     // grey
static constexpr uint16_t kAccent = 0xFD20;  // orange
static constexpr uint16_t kGood = PpColor::Green;
static constexpr uint16_t kBad = PpColor::Red;
// The menu title, scroll marks and button hints. Lighter than kDim: the hints
// are in the small font on the 1.47 and mid grey was hard to read there.
static constexpr uint16_t kMenuDim = 0xBDF7;  // light grey
static const PpMenuColors kColors = { kBg, kFg, kMenuDim, kAccent };

struct Button {
  uint8_t pin;
  bool down;
  bool rawLast;
  uint32_t changedAt;
  bool pressedEdge;
};

static Button buttonA = { PP_RESET_BUTTON_ARDUINO_PIN, false, false, 0, false };
static Button buttonB = { PP_SECOND_BUTTON_ARDUINO_PIN, false, false, 0, false };

// MODE_GACHI: a PokeGachi result card or battle owns the screen and the buttons.
// MODE_MOMENT: the play walk or the evolve flicker on the home layout, before
// its result card; it owns the buttons too, and any press skips it.
enum Mode : uint8_t { MODE_STATUS, MODE_MENU, MODE_GACHI, MODE_MOMENT };

static bool started = false;
static Mode mode = MODE_STATUS;
static bool comboArmed = false;
static uint32_t comboStartedAt = 0;
static bool waitForRelease = false;
static PpMenuState menuState = {};
static bool backlightOn = true;
static uint32_t backlightUntil = 0;
#if PP_HAS_TOUCH
// True while a button press started or extended this lit period: only then do
// taps act. The firmware also lights the screen by itself (a disconnect, READY,
// a warning), most likely in a pocket, and taps are ignored then.
static bool litByButton = false;
static PpTouchState touchState = {};
#endif
#if PP_HAS_BATTERY_GAUGE
// The battery icon: what the home screen should show (after the first sample,
// the percent held by ppBatteryStablePercent) and what its last full draw showed.
static PpBatteryView battery = { false, 0, false };
static PpBatteryView batteryDrawn = { false, 0, false };
#endif

static bool connected = false;
// False until the first connect after boot or factory reset: WAITING vs DISCONNECTED.
static bool everConnected = false;
static bool sleepArmed = false;
static uint32_t sleepAt = 0;
static uint32_t countdownShown = 0xffffffff;

static bool holdActive = false;
static bool holdShown = false;
static bool holdFired = false;
static uint32_t holdStartedAt = 0;
static uint32_t holdDrawAt = 0;
static uint16_t caught = 0;
static uint16_t fled = 0;
static uint16_t spun = 0;
static const char* lastEvent = "";
// The tall status frame's link word as drawn (its header row holds it).
static const char* statusFrameLink = nullptr;
// The tall screen's boot screen (version) at power-up.
static constexpr uint32_t kBootScreenMs = 1500;
static bool bootShowing = false;
static uint32_t bootShownAt = 0;
static uint16_t lastEventColor = kDim;
// lastEvent is a warning worth reading (POKEMON FULL, BAG FULL, NO BALLS, the
// reset text). Only those take the counters' place on the pet face.
static bool lastEventWarns = false;
static bool statusDirty = true;

static PpAnimState anim = { PP_ANIM_NONE, 0 };
static uint32_t animFrameAt = 0;
// Five quick B taps on the home screen open the PokeGachi page.
static PpTapCounter quickTaps = { 0, 0 };
// The tall home screen's focus (a PpHomeCtl) and the A press that acts on it.
// NONE means "start over": the next draw puts it on the stage (or the first live
// control). Every wake starts over.
static uint8_t homeFocus = PP_HOME_NONE;
static PpHomePress homePress = { false, false, 0 };
// The lasting conditions of the tall home screen (pp_home_condition.h).
static PpHomeConditions homeConditions = { false, false, 0, false };
// A control pressed while the pet slept: it acts once the wake hop is over.
static uint8_t pendingHome = PP_HOME_NONE;
static uint32_t pendingHomeAt = 0;
// The tall screen's reaction cooldown (pp_stage_marks.h): full-body reactions stay rare.
static PpReactGate reactGate = { false, 0, false, 0, 0, 0 };
// A spin that did not fit inverts the FEED full line for a moment.
static constexpr uint32_t kFeedFlashMs = 160;
// With rich art the pet follows the catch streak (pp_gachi_director.h): the director
// takes the place of the reaction gate above.
static PpDirector director = {};
static const PpTrack* track = nullptr;       // the pet's own, or nullptr: the default
static bool berryPending = false;            // a spin's berry leaves the disk a moment later
static bool berryHollow = false;
static uint32_t berryAt = 0;
static constexpr uint32_t kBerryAfterDiskMs = 480;
// The scripted demo (serial `demo`): its events drive the stage in place of GO's.
static bool demoOn = false;
static bool demoReady = true;                // the demo's own "GO is ready"
static uint32_t demoStartAt = 0;
static uint16_t demoNext = 0;
static uint8_t demoWant = 0;                 // asked over serial: 1 start, 2 stop
static bool feedFlashOn = false;
static uint32_t feedFlashUntil = 0;
static bool tallScreen();
static void runHome(PpHomeCtl ctl, uint32_t now);

// The card or battle shown in MODE_GACHI, and the mode it returns to.
static PpGachiFlow flow = {};
static Mode flowReturn = MODE_STATUS;
// A card keeps its line pointers until it closes, so a composed line (the
// shiny arrival) lives here, not on the stack.
static char cardLine[32];
// The card's sprite animation (Animations on): when the card showed, the frame
// on screen and when the frame was last checked.
static uint32_t cardShownAt = 0;
static uint8_t cardFrameShown = 0;
static uint32_t cardPosedAt = 0;
// The result card a play or evolve moment shows when it ends. The game result
// it reports was applied and saved before the moment began.
static PpGachiCard momentCard = {};
// The mode that card returns to: the menu page the action came from, or the
// home screen for a tap on its buttons.
static Mode momentReturn = MODE_MENU;
// Tall screen: the card drawn under the stage while a moment plays (the play's "OFF TO
// THE BEACH", the evolve's "EVOLVING"), whether the play caption has moved on to the
// chase, and the text the tall cards are built from. Card strings point in here.
static PpGachiCard momentDuring = {};
static bool momentCaptionSwitched = false;
static char tcCaption[48];
static char tcHeadline[24];
static char tcDetail1[48];
static char tcDetail2[48];
// The retire confirm answered yes: the next Retire runs without asking again.
static bool retireConfirmed = false;
// The card that closed was a play card: the name pill shows on the home screen.
static bool pillAfterCard = false;

static void readButton(Button& b, uint32_t now)
{
  bool raw = digitalRead(b.pin) == LOW;
  b.pressedEdge = false;
  if (raw != b.rawLast) {
    b.rawLast = raw;
    b.changedAt = now;
  }
  if (raw != b.down && (now - b.changedAt) >= kDebounceMs) {
    b.down = raw;
    b.pressedEdge = raw;
  }
}

// True when gfx() is an off-screen buffer. A board whose screen never is
// (PP_HAS_SCREEN_BUFFER 0) drops the buffered paths and every present() at
// compile time.
static bool screenBuffered()
{
  return PP_HAS_SCREEN_BUFFER && ppScreen().buffered();
}

// Shows a rectangle of gfx(). Nothing to do when gfx() is the panel.
static void presentRect(int16_t x, int16_t y, int16_t w, int16_t h)
{
  if (screenBuffered()) {
    ppScreen().present(x, y, w, h);
  }
}

// Shows the whole of gfx().
static void presentAll()
{
  if (screenBuffered()) {
    PpScreen& s = ppScreen();
    s.present(0, 0, s.width(), s.height());
  }
}

// Shows the band of gfx() the home lines live in: the text screen's lines
// band, or (gachi) the pet face's band from its lines to the bottom edge.
static void presentLines(bool gachi)
{
  if (screenBuffered()) {
    PpScreen& s = ppScreen();
    int16_t h = s.height();
    int16_t top = gachi ? ppGachiHomeLinesTop(s.width(), h) : ppStatusLinesTop(s.width(), h);
    int16_t bandH = gachi ? static_cast<int16_t>(h - top) : ppStatusLinesHeight(s.width(), h);
    s.present(0, top, s.width(), bandH);
  }
}

// The shared off-screen canvas, where the board has the device animations.
static GFXcanvas16* sharedCanvas()
{
#if PP_HAS_DEVICE_ANIMS
  return ppAnimCanvas();
#else
  return nullptr;
#endif
}

// True when the stage and a card's sprite can move: a buffered screen draws
// them in place, an unbuffered one needs the shared canvas.
static bool stageCanMove()
{
  return screenBuffered() || sharedCanvas() != nullptr;
}

static void redrawAfterWake();

// The level a lit screen shows: the Backlight setting on a board that can dim,
// else full.
static uint8_t backlightLevel()
{
#if PP_HAS_BACKLIGHT_DIM
  return ppSettingsBacklightLevel(ppSettings());
#else
  return 255;
#endif
}

// Dark means backlight off AND the panel controller asleep. Nothing is drawn
// while dark; waking repaints the screen before the light comes on. Every
// redraw on wake presents the whole screen, so a buffered screen whose panel
// lost its memory is complete before the light comes on.
static void setBacklight(bool on)
{
  if (on == backlightOn) {
    return;
  }
  backlightOn = on;
#if PP_HAS_TOUCH
  // Dark, or lit just now: a button press sets it again after this returns,
  // so a screen an event lit stays out of reach of taps.
  litByButton = false;
#endif
  PpScreen& s = ppScreen();
  if (on) {
    homeFocus = PP_HOME_NONE;
    s.wakePanel();
    redrawAfterWake();
    s.backlight(backlightLevel());
  } else {
    s.backlight(0);
    s.sleepPanel();
  }
}

static void touchBacklight(uint32_t now, uint32_t forMs = screenSleepMs())
{
  uint32_t until = now + forMs;
  if (!backlightOn || static_cast<int32_t>(until - backlightUntil) > 0) {
    backlightUntil = until;
  }
  setBacklight(true);
}

// How long a press keeps the screen lit: briefly on the home screen while
// disconnected, at least the play time on a card, battle or moment, else the
// Screen sleep time. A tap counts the same.
static uint32_t pressLitMs()
{
  bool brief = mode == MODE_STATUS && !connected && everConnected;
  uint32_t lit = (mode == MODE_GACHI || mode == MODE_MOMENT) ? playSleepMs() : screenSleepMs();
  return brief ? kDisconnectedShowMs : lit;
}

static bool countdownVisible()
{
  return !connected && sleepArmed;
}

static uint32_t sleepSecondsLeft(uint32_t now)
{
  int32_t leftMs = static_cast<int32_t>(sleepAt - now);
  return leftMs > 0 ? static_cast<uint32_t>(leftMs + 999) / 1000 : 0;
}

// The pet face's link word and its color: the same rules as the text screen.
// One place returns each text, so the pointer tells which word is meant.
static const char* gachiLinkWord(uint16_t& color)
{
  if (demoOn) {
    color = demoReady ? kGood : kBad;
    return demoReady ? "CONNECTED" : "NO PHONE";
  }
  if (connected) {
    color = kGood;
    return "CONNECTED";
  }
  if (everConnected) {
    color = kBad;
    // The tall header has room for a short word only.
    return tallScreen() ? "NO PHONE" : "DISCONNECTED";
  }
  color = kFg;
  return "WAITING";
}

// ---- The pet stage (PokeGachi on) -----------------------------------------
//
// The upper part of the pet face: a base state decided by the catcher, with at
// most one reaction on top. Posed only while the home screen is lit and
// Animations is on; with Animations off it is drawn once per home screen draw.

static PpStage stage;
static bool stageInited = false;
// The current sprite's frame timings, and whose they are.
static PpStageTimings stageTimings = {};
static char timingsPackId[PP_PACK_ID_MAX + 1] = "";
static bool timingsLoaded = false;
static bool timingsHasPet = false;
static PpCreatureId timingsDex = 0;
static bool timingsShiny = false;
// GO finished its handshake (READY) since the last disconnect: the pet is awake.
// The raw connect does not wake it.
static bool goReady = false;
// When the stage was last posed. The tick asks at most every kStageFrameMs, so
// the stage is redrawn at most about ten times a second.
static uint32_t stagePosedAt = 0;
static constexpr uint32_t kStageFrameMs = 100;
// The form the pet is leaving, drawn during the evolve flicker; 0 otherwise.
static PpCreatureId stageOldDex = 0;

// True on a screen with the tall home layout (the 1.47); the CLUE is false.
static bool tallScreen()
{
  PpScreen& s = ppScreen();
  PpGachiTallLayout tall;
  return ppGachiTallHome(s.width(), s.height(), tall);
}

// The signpost a lasting condition puts up on the tall home screen; none on the CLUE.
static PpStageSign stageSignWanted()
{
  if (!tallScreen() || demoOn) {
    // A demo shows the pet, not what the bag is doing right now.
    return PP_SIGN_NONE;
  }
  switch (ppHomeConditionShown(homeConditions)) {
    case PP_COND_BOX_FULL: {
      return PP_SIGN_BOX_FULL;
    }
    case PP_COND_NO_BALLS: {
      return PP_SIGN_NO_BALLS;
    }
    case PP_COND_BAG_FULL: {
      return PP_SIGN_BAG_FULL;
    }
    default: {
      return PP_SIGN_NONE;
    }
  }
}

static PpStageBase stageBaseWanted()
{
  return ppStageBaseFor(ppGachiState().hasPet, demoOn ? demoReady : goReady, stageSignWanted() != PP_SIGN_NONE);
}

// Points the rich art at the pet: the art set and number its pack names for it, and how
// wide an animation may be at the pack's scale on the tall scene.
static bool debugArtOn = false;      // a serial test command picked the art (ppDisplayDebugCommand)
static uint16_t debugArtNumber = 0;
static bool debugArtShiny = false;

static void wantRichArt(const PpGachiState& st)
{
  const PpPack& pack = ppGachiActivePack();
  uint16_t number = 0;
  bool shiny = st.petShiny;
  bool named = st.hasPet && ppPackRichArt(pack, st.petDex, number);
  if (st.hasPet && debugArtOn && pack.richSet[0] != 0) {
    number = debugArtNumber;
    shiny = debugArtShiny;
    named = true;
  }
  // Another pet or other art: its own track, no streak carried over, and no beat or berry
  // left waiting from the old one.
  ppDirectorReset(director);
  ppStageDropPlay(stage);
  berryPending = false;
  track = named ? ppTrackFor(pack.richSet, number) : nullptr;
  if (!named) {
    ppRichArtWant(0, nullptr, 0, false, 0);
    return;
  }
  uint8_t scale = ppGachiTallScale(ppGachiSpriteFor(PP_ART_PET, st.petDex, st.petShiny));
  if (scale == 0) {
    scale = 1;
  }
  // The form it evolves into, so that its art is on the chip before the evolve. Not while a
  // debug command names the art.
  uint16_t nextNumber = 0;
  if (debugArtOn || st.petNext == 0 || !ppPackRichArt(pack, st.petNext, nextNumber)) {
    nextNumber = 0;
  }
  ppRichArtWant(st.petDex, pack.richSet, number, shiny, static_cast<uint8_t>(PP_LOC_W / (2 * scale)), nextNumber,
                st.petShiny);
}

bool debugCommand(const char* cmd)
{
  if (strcmp(cmd, "demo") == 0 || strcmp(cmd, "demo off") == 0) {
    // Acted on in the next update, on the display's own clock.
    demoWant = cmd[4] == 0 ? 1 : 2;
    return true;
  }
  const bool pet = strncmp(cmd, "pet ", 4) == 0;
  if (!pet && strncmp(cmd, "art ", 4) != 0) {
    return false;
  }
  const char* arg = cmd + 4;
  if (!pet && strcmp(arg, "off") == 0) {
    debugArtOn = false;
    timingsLoaded = false;
    ppLog().println("Debug: art as the pack names it");
    return true;
  }
  char* end = nullptr;
  const unsigned long n = strtoul(arg, &end, 10);
  const bool shiny = end != nullptr && strchr(end, 's') != nullptr;
  if (end == arg || n == 0 || n > 0xFFFFul) {
    ppLog().println("Debug: pet <id> [s] | art <number> [s] | art off");
    return true;
  }
  if (pet) {
    if (n > PP_CREATURE_ID_MAX || !ppGachiDebugSetPet(static_cast<PpCreatureId>(n), shiny)) {
      ppLog().println("Debug: no pet, or the pack has no such creature");
      return true;
    }
    debugArtOn = false;
    ppLog().print("Debug: pet is creature ");
  } else {
    debugArtOn = true;
    debugArtNumber = static_cast<uint16_t>(n);
    debugArtShiny = shiny;
    ppLog().print("Debug: art number ");
  }
  ppLog().print(n);
  ppLog().println(shiny ? " shiny" : "");
  timingsLoaded = false;
  return true;
}

// After every pose: a role that stopped showing gets another of its animations for next
// time, and the stage's timings follow.
static void notePose(const PpStagePose& pose)
{
  bool quiet = stage.reaction == PP_REACT_NONE && stage.moment == PP_MOMENT_NONE && stage.playRole == PP_ROLE_NONE &&
               stage.pendRole == PP_ROLE_NONE;
  if (ppRichArtPosed(pose.role, quiet)) {
    ppRichArtTimings(stageTimings);
  }
}

// Brings the stage in line with the pet, the Animations setting and the
// catcher. Cheap: on every event, every home screen draw and every tick,
// whether or not the stage is on screen.
static void syncStage(uint32_t now)
{
  if (!stageInited) {
    ppStageInit(stage, now);
    stageInited = true;
  }
  const PpGachiState& st = ppGachiState();
  // The frame-time pointers point into the pack's bytes, so a different active pack reloads them too.
  bool packChanged = strcmp(timingsPackId, ppGachiActivePack().id) != 0;
  bool petChanged = st.hasPet != timingsHasPet || (st.hasPet && (st.petDex != timingsDex || st.petShiny != timingsShiny));
  if (!timingsLoaded || petChanged || packChanged) {
    ppGachiSpriteTimings(st.hasPet ? ppGachiSpriteFor(PP_ART_PET, st.petDex, st.petShiny) : nullptr, stageTimings);
    strncpy(timingsPackId, ppGachiActivePack().id, sizeof(timingsPackId) - 1);
    timingsPackId[sizeof(timingsPackId) - 1] = '\0';
    timingsLoaded = true;
    timingsHasPet = st.hasPet;
    timingsDex = st.petDex;
    timingsShiny = st.petShiny;
    wantRichArt(st);
    ppRichArtTimings(stageTimings);
  }
  bool animations = ppSettings().animations;
  if (stage.animationsOn != animations) {
    ppStageSetAnimations(stage, animations);
  }
  ppStageSetSign(stage, stageSignWanted());
  ppStageSetBase(stage, stageBaseWanted(), now);
  if (tallScreen()) {
    ppStageSetHomeLocation(stage, st.location < PP_LOC_COUNT ? st.location : 0);
  }
}

// True while the stage is what the screen shows: the lit home screen with the
// pet face and no old-style animation over it.
static bool stageOnScreen()
{
  return started && mode == MODE_STATUS && backlightOn && anim.kind == PP_ANIM_NONE && ppGachiEnabled();
}

// The tall screen's event marks show: the lit home stage, with the pet on it.
static bool marksVisible()
{
  const PpGachiState& st = ppGachiState();
  return tallScreen() && stageOnScreen() && st.hasPet && !st.arrivalPending;
}

// A full-body reaction may start now: marks show, animations are on and nothing else plays.
static bool reactionCanPlay(uint32_t now)
{
  return marksVisible() && ppSettings().animations && stage.moment == PP_MOMENT_NONE && !ppStageBusy(stage, now);
}

// Draws the stage at `pose` in the stage rectangle: on a buffered screen
// straight into gfx() at the stage's own origin, else into the shared canvas
// and pushed. Without either: the still pet (or the empty ball) on a plain
// background, and false.
static bool drawStage(const PpStagePose& pose)
{
  PpScreen& s = ppScreen();
  int16_t x = 0;
  int16_t y = 0;
  int16_t sw = 0;
  int16_t sh = 0;
  ppGachiStageRect(s.width(), s.height(), x, y, sw, sh);
  if (sw <= 0 || sh <= 0) {
    return false;
  }
  const PpGachiState& st = ppGachiState();
  if (screenBuffered()) {
    PpOffsetGfx stageGfx(s.gfx(), x, y, sw, sh);
    ppGachiStageDraw(stageGfx, sw, sh, pose, st.petDex, st.petShiny, stageOldDex, kColors);
    s.present(x, y, sw, sh);
    return true;
  }
  GFXcanvas16* canvas = sharedCanvas();
  if (canvas != nullptr) {
    ppGachiStageDraw(*canvas, sw, sh, pose, st.petDex, st.petShiny, stageOldDex, kColors);
    if (ppGachiStagePush(s, *canvas, x, y, sw, sh)) {
      return true;
    }
  }
  Adafruit_GFX& g = s.gfx();
  g.fillRect(x, y, sw, sh, kBg);
  if (st.hasPet) {
    ppGachiDrawSprite(g, x, y, sw, sh, PP_ART_PET, st.petDex, st.petShiny, kColors);
  } else {
    int16_t r = static_cast<int16_t>((sw < sh ? sw : sh) * 28 / 100);
    ppGachiDrawEmptyBall(g, static_cast<int16_t>(x + sw / 2), static_cast<int16_t>(y + sh - sh * 18 / 100), r);
  }
  presentRect(x, y, sw, sh);
  return false;
}

// One stage step from ppDisplayUpdate, while the stage is on screen and
// Animations is on: redraws only when the pose changed.
static void tickStage(uint32_t now)
{
  // The tall screen's marks step every 80 ms; the tick keeps up with them there.
  uint32_t frameMs = tallScreen() ? PP_MARK_FRAME_MS : kStageFrameMs;
  if (static_cast<uint32_t>(now - stagePosedAt) < frameMs) {
    return;
  }
  if (!stageCanMove()) {
    // No canvas: the still drawn with the home screen stays.
    return;
  }
  stagePosedAt = now;
  syncStage(now);
  if (stage.reaction != PP_REACT_NONE && !ppStageBusy(stage, now)) {
    // The reaction is over: forget it, so a millis() wrap can never bring it back.
    ppStageCancel(stage);
  }
  PpStagePose pose;
  bool changed = ppStagePose(stage, stageTimings, now, pose);
  notePose(pose);
  if (changed) {
    drawStage(pose);
  }
}

// What the last full pet face drew above the lines band: the link word on the
// top line, the pet (or the empty ball) and the stage's base state.
static const char* frameLink = nullptr;
static bool frameHasPet = false;
static PpCreatureId frameDex = 0;
static bool frameShiny = false;
static PpStageBase frameBase = PP_STAGE_EMPTY;
static uint8_t frameSign = PP_SIGN_NONE;
static bool frameDemo = false;

// True when the top line or the stage on screen no longer matches the state,
// so a lines-only redraw would leave them stale.
static bool gachiFrameStale()
{
  uint16_t color = 0;
  const PpGachiState& st = ppGachiState();
  if (demoOn != frameDemo || gachiLinkWord(color) != frameLink || st.hasPet != frameHasPet || stageBaseWanted() != frameBase ||
      stageSignWanted() != frameSign) {
    return true;
  }
  return st.hasPet && (st.petDex != frameDex || st.petShiny != frameShiny);
}

// What can act on the tall home screen now (pp_home_focus.h).
static PpHomeLive homeLive()
{
  const PpGachiState& st = ppGachiState();
  bool ready = st.hasPet && ppGachiReady(st, ppGachiActivePack());
  return ppHomeLive(st.hasPet, ready, st.berries, st.opponentCount);
}

// True when the home screen is the tall pet face, so B moves its focus and A acts.
static bool tallHomeShowing()
{
  PpScreen& s = ppScreen();
  PpGachiTallLayout tall;
  return mode == MODE_STATUS && ppGachiEnabled() && ppGachiTallHome(s.width(), s.height(), tall);
}

// The pet face's text lines, built from the same state the text screen shows.
// The buffers are static so the pointers outlive this call; the draw that
// uses them follows at once. Records the countdown second it shows.
static PpGachiHomeLines gachiHomeLines(uint32_t now)
{
  static char top[24];
  static char countdown[20];
  static char counts[40];
  PpGachiHomeLines lines;
  // A demo is for a recording: no name on it, and nothing of the real link's troubles.
  const bool demo = demoOn;
  if (demo) {
    snprintf(top, sizeof(top), "DEMO");
  } else {
    snprintf(top, sizeof(top), "%s %u/%u", ppIdentityName(ppIdentityActive()),
             static_cast<unsigned>(ppIdentityActive() + 1),
             static_cast<unsigned>(ppIdentityCount()));
  }
  lines.topLeft = top;
  lines.topRight = gachiLinkWord(lines.topRightColor);
  lines.pantryOverride = nullptr;
#if PP_HAS_BATTERY_GAUGE
  lines.battery = battery;
#endif
  bool tall = tallScreen();
  PpHomeCondition condition = demo ? PP_COND_NONE : ppHomeConditionShown(homeConditions);
  const bool counting = !demo && countdownVisible();
  if (counting) {
    uint32_t secs = sleepSecondsLeft(now);
    if (tall) {
      ppHomeCountdownText(countdown, sizeof(countdown), secs);
    } else {
      snprintf(countdown, sizeof(countdown), "sleep in %02u:%02u",
               static_cast<unsigned>(secs / 60), static_cast<unsigned>(secs % 60));
      lines.pantryOverride = countdown;
    }
    countdownShown = secs;
  }
  homeFocus = ppHomeFocusKeep(static_cast<PpHomeCtl>(homeFocus), homeLive());
  lines.focus = homeFocus;
  lines.feedFlash = tall && feedFlashOn;
  if (tall && counting) {
    // Disconnected: the power-off countdown is the red row until the phone is back.
    lines.bottom = countdown;
    lines.bottomColor = kBad;
    lines.bottomIsCondition = true;
  } else if (tall && condition != PP_COND_NONE) {
    lines.bottom = ppHomeConditionText(condition);
    lines.bottomColor = kBad;
    lines.bottomIsCondition = true;
  } else if (!demo && lastEventWarns && lastEvent[0] != '\0') {
    lines.bottom = lastEvent;
    lines.bottomColor = lastEventColor;
    lines.bottomIsCondition = true;
  } else {
    PpScreen& s = ppScreen();
    PpGachiTallLayout tall;
    if (ppGachiTallHome(s.width(), s.height(), tall)) {
      // The tall counter row is narrower: the counters shorten to fit it.
      ppGachiCountersText(counts, sizeof(counts), caught, fled, spun,
                          static_cast<int16_t>(tall.counterRow.w / ppGachiCharW(PP_GACHI_TALL_COUNTER_SIZE)));
    } else {
      snprintf(counts, sizeof(counts), "caught %u  fled %u  spun %u", caught, fled, spun);
    }
    lines.bottom = counts;
    lines.bottomColor = kFg;
  }
  return lines;
}

// With PokeGachi on the home screen is the pet face, which draws its text lines
// too; otherwise the text screen frame, and the lines follow on statusDirty.
static void drawStatusFrame()
{
  if (ppGachiEnabled()) {
    uint32_t now = millis();
    PpGachiHomeLines lines = gachiHomeLines(now);
    const PpGachiState& st = ppGachiState();
    PpScreen& s = ppScreen();
    ppGachiDrawHome(s.gfx(), s.width(), s.height(), st, lines, kColors);
    // The stage at its pose now. With Animations off this is the only time it
    // is drawn; with them on the tick takes over from this pose.
    syncStage(now);
    PpStagePose pose;
    ppStagePose(stage, stageTimings, now, pose);
    notePose(pose);
    drawStage(pose);
    presentAll();
    stagePosedAt = now;
    frameLink = lines.topRight;
    frameDemo = demoOn;
    frameHasPet = st.hasPet;
    frameDex = st.petDex;
    frameShiny = st.petShiny;
    frameBase = stage.base;
    frameSign = stage.sign;
#if PP_HAS_BATTERY_GAUGE
    batteryDrawn = lines.battery;
#endif
    statusDirty = false;
    return;
  }
  if (tallScreen()) {
    // State 18: the home screen's header row, with the link word in it.
    char identity[24];
    snprintf(identity, sizeof(identity), "%s %u/%u", ppIdentityName(ppIdentityActive()),
             static_cast<unsigned>(ppIdentityActive() + 1), static_cast<unsigned>(ppIdentityCount()));
    uint16_t linkColor = kFg;
    const char* linkWord = gachiLinkWord(linkColor);
    PpScreen& ts = ppScreen();
#if PP_HAS_BATTERY_GAUGE
    ppStatusDrawTallFrame(ts.gfx(), ts.width(), ts.height(), identity, linkWord, linkColor, &battery, kColors);
    batteryDrawn = battery;
#else
    ppStatusDrawTallFrame(ts.gfx(), ts.width(), ts.height(), identity, linkWord, linkColor, nullptr, kColors);
#endif
    statusFrameLink = linkWord;
    presentAll();
    statusDirty = true;
    return;
  }
  char header[24];
  snprintf(header, sizeof(header), "PGP+ CLONE  %u/%u",
           static_cast<unsigned>(ppIdentityActive() + 1),
           static_cast<unsigned>(ppIdentityCount()));
  PpScreen& s = ppScreen();
#if PP_HAS_BATTERY_GAUGE
  ppStatusDrawFrame(s.gfx(), s.width(), s.height(), header, ppIdentityName(ppIdentityActive()), kColors, &battery);
  batteryDrawn = battery;
#else
  ppStatusDrawFrame(s.gfx(), s.width(), s.height(), header, ppIdentityName(ppIdentityActive()), kColors);
#endif
  presentAll();
  statusDirty = true;
}

// "sleep in MM:SS" under the state word. Fixed width, so it overwrites itself.
static void drawCountdown(uint32_t now)
{
  uint32_t secs = sleepSecondsLeft(now);
  PpScreen& s = ppScreen();
  ppStatusDrawCountdown(s.gfx(), s.width(), s.height(), secs, kColors);
  presentLines(false);
  countdownShown = secs;
}

static void drawStatusLines()
{
  PpScreen& s = ppScreen();
  if (ppGachiEnabled()) {
    if (gachiFrameStale()) {
      // A connect, a disconnect or a new pet changed what sits above the band.
      drawStatusFrame();
      return;
    }
    PpGachiHomeLines lines = gachiHomeLines(millis());
    ppGachiDrawHomeLines(s.gfx(), s.width(), s.height(), ppGachiState(), lines, kColors);
    presentLines(true);
    statusDirty = false;
    return;
  }
  if (tallScreen()) {
    uint16_t linkColor = kFg;
    if (gachiLinkWord(linkColor) != statusFrameLink) {
      // The link word sits in the header row: a link change redraws the frame.
      drawStatusFrame();
    }
  }
  bool countdown = countdownVisible();
  int link = connected ? PP_STATUS_CONNECTED : (everConnected ? PP_STATUS_DISCONNECTED : PP_STATUS_WAITING);
  uint32_t secs = countdown ? sleepSecondsLeft(millis()) : 0;
  ppStatusDrawLines(s.gfx(), s.width(), s.height(), link, countdown, secs, caught, fled, spun, lastEvent,
                    lastEventColor, kColors, ppHomeConditionText(ppHomeConditionShown(homeConditions)));
  presentLines(false);
  if (countdown) {
    countdownShown = secs;
  }
  statusDirty = false;
}

// The whole home screen. The pet face's frame already drew its lines.
static void drawHomeScreen()
{
  drawStatusFrame();
  if (statusDirty) {
    drawStatusLines();
  }
}

// Bar that fills while A is held toward the factory reset. It covers the status
// lines, which on the pet face is the band under the sprite.
static void drawResetHold(uint32_t heldMs, bool first)
{
  PpScreen& s = ppScreen();
  // The text screen's lines band.
  int16_t top = ppStatusLinesTop(s.width(), s.height());
  int16_t bandH = ppStatusLinesHeight(s.width(), s.height());
  if (ppGachiEnabled()) {
    top = ppGachiHomeLinesTop(s.width(), s.height());
    bandH = static_cast<int16_t>(s.height() - top);
  }
  ppStatusDrawResetHold(s.gfx(), s.width(), s.height(), top, bandH, heldMs, kResetHoldMs, first, kColors);
  presentRect(0, top, s.width(), bandH);
}

static void drawMenu()
{
  PpScreen& s = ppScreen();
  PpMenuView view;
  ppMenuBuildView(menuState, ppSettingsMenu(), ppMenuRowsThatFit(s.height()), view);
  ppMenuDraw(s.gfx(), s.width(), s.height(), view, kColors);
  presentAll();
}

// The tall screen's stage inside a card's frame, at its pose now.
static void drawFlowStage(uint32_t now)
{
  syncStage(now);
  PpStagePose pose;
  ppStagePose(stage, stageTimings, now, pose);
  notePose(pose);
  drawStage(pose);
  stagePosedAt = now;
}

// The confirm's texts: retiring the pet.
static void drawConfirm(uint32_t now)
{
  PpScreen& s = ppScreen();
  char name[16];
  ppGachiUpperName(ppGachiState().petDex, name, sizeof(name));
  snprintf(tcCaption, sizeof(tcCaption), "%s IS READY", name);
  ppGachiDrawTallConfirm(s.gfx(), s.width(), s.height(), tcCaption, "RETIRE?", "RETIRE",
                         "OFF TO THE SANCTUARY", flow.confirmCursor, gachiHomeLines(now), kColors);
  drawFlowStage(now);
  presentAll();
}

static void drawFlow()
{
  PpScreen& s = ppScreen();
  if (tallScreen()) {
    uint32_t now = millis();
    if (flow.screen == PP_GSCREEN_CARD && flow.card.tall.look != PP_CARD_LOOK_PLAIN) {
      ppGachiDrawTallCard(s.gfx(), s.width(), s.height(), flow.card, gachiHomeLines(now), kColors);
      if (flow.card.tall.look == PP_CARD_LOOK_STAGE) {
        drawFlowStage(now);
      }
      presentAll();
      return;
    }
    if (flow.screen == PP_GSCREEN_BATTLE) {
      const PpGachiState& st = ppGachiState();
      ppGachiDrawTallBattle(s.gfx(), s.width(), s.height(), flow.battle, flow.roundShowing, st.petDex, st.petShiny,
                            gachiHomeLines(now), kColors);
      presentAll();
      return;
    }
    if (flow.screen == PP_GSCREEN_CONFIRM) {
      drawConfirm(now);
      return;
    }
  }
  if (flow.screen == PP_GSCREEN_CARD) {
    // The whole card, with frame 0 of its sprite's animation.
    ppGachiDrawCard(s.gfx(), s.width(), s.height(), flow.card, kColors);
    cardFrameShown = 0;
    presentAll();
  } else if (flow.screen == PP_GSCREEN_BATTLE) {
    const PpGachiState& st = ppGachiState();
    ppGachiDrawBattle(s.gfx(), s.width(), s.height(), flow.battle, flow.roundShowing, st.petDex, st.petShiny,
                      kColors);
    presentAll();
  }
}

// One step of a card's sprite animation, while a card shows on a lit screen
// with Animations on: redraws only the sprite area, only when the frame
// changed, at most every kStageFrameMs. The battle screen never moves.
static void tickCard(uint32_t now)
{
  if (tallScreen()) {
    // The stage under a card or the confirm keeps moving; the other tall screens are still.
    bool stageShown = (flow.screen == PP_GSCREEN_CARD && flow.card.tall.look == PP_CARD_LOOK_STAGE) ||
                      flow.screen == PP_GSCREEN_CONFIRM;
    if (stageShown && backlightOn && (ppSettings().animations || stage.moment == PP_MOMENT_CARD)) {
      tickStage(now);
    }
    return;
  }
  if (flow.screen != PP_GSCREEN_CARD || flow.card.dex == 0 || !backlightOn || !ppSettings().animations) {
    return;
  }
  if (static_cast<uint32_t>(now - cardPosedAt) < kStageFrameMs) {
    return;
  }
  if (!stageCanMove()) {
    // No canvas: the card keeps the frame it was drawn with.
    return;
  }
  cardPosedAt = now;
  PpStageAnim want = flow.card.spriteAnim < PP_SANIM_COUNT ? static_cast<PpStageAnim>(flow.card.spriteAnim) : PP_SANIM_IDLE;
  const PpGachiAnim* a = ppGachiSpriteAnim(ppGachiSpriteFor(PP_ART_PET, flow.card.dex, flow.card.shiny), want);
  if (a == nullptr) {
    // The placeholder: nothing moves.
    return;
  }
  // A card shown later in this loop than `now` was read counts from 0.
  uint32_t elapsed = static_cast<int32_t>(now - cardShownAt) > 0 ? now - cardShownAt : 0;
  PpAnimTiming timing = { a->frames, a->ms };
  uint8_t frame = ppStageLoopFrame(timing, elapsed);
  if (frame == cardFrameShown) {
    return;
  }
  cardFrameShown = frame;
  // The card's sprite area lies in the upper band the stage also uses, and the
  // card is plain background there apart from it; its text starts below the
  // band. So the band is drawn whole (in place on a buffered screen, else in
  // the canvas) and shown in one go.
  PpScreen& s = ppScreen();
  int16_t w = s.width();
  int16_t h = s.height();
  int16_t band = ppGachiCardBandBottom(w, h);
  if (screenBuffered()) {
    PpOffsetGfx bandGfx(s.gfx(), 0, 0, w, band);
    bandGfx.fillRect(0, 0, w, band, kBg);
    ppGachiDrawCardSprite(bandGfx, w, h, flow.card, frame, kColors);
    s.present(0, 0, w, band);
    return;
  }
  GFXcanvas16* canvas = sharedCanvas();
  canvas->fillRect(0, 0, w, band, kBg);
  ppGachiDrawCardSprite(*canvas, w, h, flow.card, frame, kColors);
  ppGachiStagePush(s, *canvas, 0, 0, w, band);
}

static void redrawAfterWake()
{
  if (mode == MODE_MENU) {
    drawMenu();
    return;
  }
  if (mode == MODE_GACHI) {
    drawFlow();
    return;
  }
  if (mode == MODE_MOMENT) {
    // Not reached in practice (sleeping ends a moment), but never a blank screen.
    drawStatusFrame();
    return;
  }
  if (anim.kind != PP_ANIM_NONE && !screenBuffered()) {
    // The animation draws its own frames and the status screen follows it. A
    // buffered screen is drawn whole all the same: its panel may have lost
    // what it showed. This is for a future buffered board with device
    // animations; no board has both today.
    return;
  }
  // The screen has just been lit: an idle pet sets off on a walk, and the tall screen
  // names the place for a moment.
  ppStageNudge(stage, millis());
  if (tallScreen()) {
    ppStageShowPill(stage, millis());
  }
  drawHomeScreen();
}

static void startAnim(PpAnimKind kind, uint32_t now)
{
#if PP_HAS_DEVICE_ANIMS
  if (ppGachiEnabled()) {
    // The device animations fill the screen from kAnimY down. Clear the band
    // above them, or a strip of the pet's stage shows over the animation.
    PpScreen& s = ppScreen();
    int16_t w = s.width();
    s.gfx().fillRect(0, 0, w, kAnimY, kBg);
    presentRect(0, 0, w, kAnimY);
  }
  ppAnimStart(anim, kind, now);
  animFrameAt = now - kAnimFrameMs;
  touchBacklight(now, ppAnimDurationMs(kind) + kAfterAnimHoldMs);
#else
  // No device animations: the screen lights and the home screen shows the event.
  (void)kind;
  touchBacklight(now, screenSleepMs());
  statusDirty = true;
#endif
}

// One frame of the playing device animation. False when it cannot be drawn.
static bool drawAnimFrame(uint32_t now)
{
#if PP_HAS_DEVICE_ANIMS
  return ppAnimDrawFrame(ppScreen(), anim.kind, ppAnimProgress(anim, now));
#else
  (void)now;
  return false;
#endif
}

// A pet reaction from a catcher event. It plays only on the home screen; with
// an old-style animation playing it is dropped, never kept for later. A dark
// screen is lit first only when the event may light it (READY); the lit time
// then covers the reaction plus the same hold as the old animations.
static void playReaction(PpPetReaction reaction, bool lightScreen, uint32_t now)
{
  if (mode != MODE_STATUS || anim.kind != PP_ANIM_NONE) {
    return;
  }
  if (!backlightOn && !lightScreen) {
    return;
  }
  // React first, so the first lit frame already shows the reaction's pose.
  ppStageReact(stage, reaction, now);
  touchBacklight(now, ppStageReactionMs(reaction) + kAfterAnimHoldMs);
}

// page 0 opens on the top page; another page opens on top of it, so Back
// returns to the top page.
static void openMenu(uint32_t now, uint8_t page = 0)
{
  anim.kind = PP_ANIM_NONE;
  if (page == 0) {
    ppMenuOpen(menuState, ppSettingsMenu(), now);
  } else {
    ppMenuOpenAt(menuState, ppSettingsMenu(), page, now);
  }
  mode = MODE_MENU;
  waitForRelease = true;
  touchBacklight(now);
  ppLog().println("Display: settings menu open");
  drawMenu();
}

static void closeMenu()
{
  mode = MODE_STATUS;
  waitForRelease = true;
  // Start the lit time over from the current Screen sleep value. The timer only
  // ever extends, so without this a longer value passed through on the way to
  // a shorter one (2m, then 10s) would keep the screen lit for the long time.
  backlightUntil = millis() + screenSleepMs();
  drawStatusFrame();
}

static void switchIdentity(uint8_t index)
{
  if (index >= ppIdentityCount()) {
    return;
  }
  PpScreen& s = ppScreen();
  ppStatusDrawSwitching(s.gfx(), s.width(), s.height(), ppIdentityName(index), kColors);
  presentAll();
  delay(800);
  // The switch reboots; unsaved PokeGachi grants are written first.
  ppGachiFlush();
  ppIdentitySwitchTo(index);
}

// ---- PokeGachi cards and battle (MODE_GACHI) ------------------------------

// Enters MODE_GACHI with the flow already set up. `from` is the mode the flow
// returns to. The press that led here (a menu select) does nothing in the flow.
static void enterFlow(Mode from)
{
  anim.kind = PP_ANIM_NONE;
  flowReturn = from;
  mode = MODE_GACHI;
  waitForRelease = true;
  touchBacklight(millis(), playSleepMs());
  drawFlow();
}

// The card's two seconds start when it is shown, not when the action began:
// a save to flash (an arrival, a pack switch) can take over a second, and a
// card timed from before the save would flash by unread.
static void showCard(const PpGachiCard& card, Mode from, uint32_t now)
{
  (void)now;
  uint32_t shownAt = millis();
  ppGachiFlowShowCard(flow, card, shownAt);
  // The sprite's animation counts from the same moment.
  cardShownAt = shownAt;
  cardPosedAt = shownAt;
  if (tallScreen() && card.tall.look == PP_CARD_LOOK_STAGE) {
    syncStage(shownAt);
    ppStageShowCard(stage, static_cast<PpStageCard>(card.tall.stageCard), shownAt);
  }
  enterFlow(from);
}

// A card with the pet's sprite, or the empty ball when there is no pet. The
// lines must outlive the card: static strings or cardLine.
static PpGachiCard petCard(const char* line1, const char* line2)
{
  const PpGachiState& st = ppGachiState();
  PpGachiCard card = {};
  if (st.hasPet) {
    card.dex = st.petDex;
    card.shiny = st.petShiny;
  } else {
    card.emptyBall = true;
  }
  card.line1 = line1;
  card.line2 = line2;
  card.isArrival = false;
  return card;
}

// The new pet card. Shown only on the lit home screen; acknowledged when it closes.
static void showArrivalCard(uint32_t now)
{
  const PpGachiState& st = ppGachiState();
  if (!st.hasPet) {
    // Nothing to announce any more.
    ppGachiAckArrival();
    return;
  }
  PpCreature sp;
  const char* name = ppGachiCreature(st.petDex, sp) ? sp.name : "?";
  // The name lives in the local record, so the card gets a copy in cardLine.
  if (st.petShiny) {
    snprintf(cardLine, sizeof(cardLine), "A shiny %s", name);
  } else {
    snprintf(cardLine, sizeof(cardLine), "%s", name);
  }
  PpGachiCard card = petCard(cardLine, "is your new pet!");
  card.isArrival = true;
  if (tallScreen()) {
    PpCreature c;
    bool known = ppGachiCreature(st.petDex, c);
    ppGachiUpperName(st.petDex, tcHeadline, sizeof(tcHeadline));
    snprintf(tcDetail2, sizeof(tcDetail2), "STAGE %u OF %u", static_cast<unsigned>(known ? c.stage : 1),
             static_cast<unsigned>(known ? c.stages : 1));
    PpGachiTallCard& t = card.tall;
    t.look = PP_CARD_LOOK_STAGE;
    t.stageCard = PP_SCARD_ARRIVE;
    t.caption = "A NEW PET ARRIVES";
    t.headline = tcHeadline;
    t.headlineSize = strlen(tcHeadline) <= 8 ? 3 : 2;
    if (st.petShiny) {
      t.detail1 = "SHINY";
      t.detail1Color = 0xFD20;   // orange
      t.detail2 = tcDetail2;
    } else {
      t.detail1 = tcDetail2;
      t.detail2 = "YOUR NEW PET";
    }
    t.hint = "A:ok";
  }
  ppLog().println("Display: new pet card");
  showCard(card, MODE_STATUS, now);
}

// ---- Play and evolve moments (MODE_MOMENT) ----------------------------------
//
// A short full-stage scene on the home layout between a menu action and its
// result card: the walk for Play, the flicker for an evolve. The game result
// is applied before one starts, so ending it early (a press, or the screen
// sleeping) can neither lose it nor apply it twice. Its save waits for the
// screen going dark, so the flash write never stalls the scene. Only with
// Animations on, a pet and the shared canvas; otherwise the card shows alone.

// Starts a moment that shows `card` when it ends, then returns to `from`. False,
// with nothing changed, when it cannot run; the caller then shows the card at
// once, as in step 1.
static bool startMoment(bool evolve, PpCreatureId oldDex, const PpGachiCard& card, Mode from)
{
  if (!ppSettings().animations || !ppGachiState().hasPet || !stageCanMove()) {
    return false;
  }
  uint32_t now = millis();
  // The stage's pet (an evolve just changed it), base and Animations setting.
  syncStage(now);
  if (evolve) {
    ppStageStartEvolve(stage, now);
  } else if (tallScreen()) {
    // The game already moved the pet (ppGachiSetLocation); the chase happens there.
    ppStageStartPlayAt(stage, ppGachiState().location, now);
  } else {
    // A display pick from the clock, not a game roll: the game's random state is untouched.
    PpStageScene playScene = ppStagePlayScene(micros());
    ppStageStartPlay(stage, playScene, now);
    // The pet stays where it played: this scene is its home until the next play.
    ppStageSetHomeScene(stage, playScene);
  }
  if (stage.moment == PP_MOMENT_NONE) {
    // The stage turned it down (Animations off, or no pet on it): never wait on it.
    return false;
  }
  stageOldDex = evolve ? oldDex : 0;
  momentCard = card;
  momentReturn = from;
  anim.kind = PP_ANIM_NONE;
  mode = MODE_MOMENT;
  // The menu press that chose the action does nothing in the moment.
  waitForRelease = true;
  touchBacklight(now, playSleepMs());
  ppLog().println(evolve ? "Display: evolve moment" : "Display: play moment");
  if (tallScreen() && momentDuring.tall.look == PP_CARD_LOOK_STAGE) {
    // The card frame under the stage, the stage already in the moment's first pose.
    momentCaptionSwitched = false;
    PpScreen& s = ppScreen();
    ppGachiDrawTallCard(s.gfx(), s.width(), s.height(), momentDuring, gachiHomeLines(now), kColors);
    drawFlowStage(now);
    presentAll();
    return true;
  }
  // The home layout, its stage already in the moment's first pose.
  drawStatusFrame();
  return true;
}

// Ends the moment and forgets it, so the stage reacts again afterwards.
static void endMoment()
{
  ppStageCancel(stage);
  stageOldDex = 0;
}

// ---- The tall screen's result cards ----------------------------------------
//
// The 1.47 shows each result as a card under the stage (pp_gachi_flow.h,
// PpGachiTallCard): the pet stays where it is and does the card's pose, and only
// the area below the stage changes. Text lives in the tc* buffers.

static constexpr uint16_t kTallOrange = 0xFD20;   // rgb(255, 165, 0)
static constexpr uint16_t kTallGreen = 0x07E0;
static constexpr uint16_t kTallRed = 0xF986;      // rgb(255, 48, 48)

static void berriesLeft(char* out, size_t cap, uint8_t n)
{
  if (n == 0) {
    snprintf(out, cap, "NO BERRIES LEFT");
  } else if (n == 1) {
    snprintf(out, cap, "1 BERRY LEFT");
  } else {
    snprintf(out, cap, "%u BERRIES LEFT", static_cast<unsigned>(n));
  }
}

static PpGachiCard tallStageCard(PpStageCard pose)
{
  PpGachiCard card = petCard("", "");
  card.tall.look = PP_CARD_LOOK_STAGE;
  card.tall.stageCard = pose;
  card.tall.hint = "A:ok";
  return card;
}

// A result with no card of its own: its two lines under the stage.
static void tallGenericCard(PpGachiCard& card, PpGachiAction action, PpGachiResult result)
{
  const char* line1 = "";
  const char* line2 = "";
  ppGachiResultText(action, result, line1, line2);
  card.tall.headline = line1;
  card.tall.headlineSize = 2;
  card.tall.detail1 = line2;
}

// The tall card for a feed, play or advance result, with its play or evolve moment.
// `before` is the game as it was before the action.
static void runTallResult(PpGachiAction action, PpGachiResult result, const PpGachiState& before, Mode from,
                          uint32_t now)
{
  const PpGachiState& st = ppGachiState();
  const PpPack& pack = ppGachiActivePack();
  uint8_t need = ppGachiNeed(st, pack);
  char name[16];
  ppGachiUpperName(before.petDex, name, sizeof(name));
  PpGachiCard card = tallStageCard(PP_SCARD_STILL);
  PpGachiTallCard& t = card.tall;
  if (action == PP_GACHI_ACT_FEED) {
    t.track = PP_CARD_TRACK_FOOD;
    t.trackPips = ppGachiTrackPips(st.nutrition, need);
    if (result == PP_GACHI_OK) {
      t.stageCard = PP_SCARD_EAT;
      t.caption = "EATING";
      t.headline = "YUM!";
      t.trackNew = t.trackPips > ppGachiTrackPips(before.nutrition, need);
      berriesLeft(tcDetail1, sizeof(tcDetail1), st.berries);
      t.detail1 = tcDetail1;
    } else if (result == PP_GACHI_NUTRITION_FULL) {
      t.stageCard = PP_SCARD_REFUSE;
      t.caption = "NOT HUNGRY";
      t.headline = "FULL";
      t.detail1 = "NO BERRY USED";
      berriesLeft(tcDetail2, sizeof(tcDetail2), st.berries);
      t.detail2 = tcDetail2;
    } else if (result == PP_GACHI_NO_BERRIES) {
      t.stageCard = PP_SCARD_REFUSE;
      t.caption = "NOTHING TO EAT";
      t.headline = "NO BERRY";
      t.detail1 = "SPIN A STOP";
      t.detail2 = "TO FIND BERRIES";
    } else {
      t.track = PP_CARD_TRACK_NONE;
      tallGenericCard(card, action, result);
    }
    showCard(card, from, now);
    return;
  }
  if (action == PP_GACHI_ACT_PLAY) {
    t.track = PP_CARD_TRACK_JOY;
    t.trackPips = ppGachiTrackPips(st.happiness, need);
    if (result == PP_GACHI_OK || result == PP_GACHI_PLAY_FULL) {
      // The pet has moved (the caller saved the new place): the chase happens there and
      // the card names it. During the chase the new pip is not lit yet; with JOY already
      // full there is no new pip, only the trip.
      const char* place = ppLocationName(st.location);
      snprintf(tcCaption, sizeof(tcCaption), "OFF TO THE %s", place);
      snprintf(tcDetail1, sizeof(tcDetail1), "%s LIVES HERE NOW", name);
      t.caption = ppLocationChaseText(st.location);
      t.headline = place;
      t.trackNew = t.trackPips > ppGachiTrackPips(before.happiness, need);
      t.detail1 = tcDetail1;
      if (result == PP_GACHI_PLAY_FULL) {
        t.detail2 = "JOY IS ALREADY FULL";
      }
      momentDuring = card;
      momentDuring.tall.caption = tcCaption;
      momentDuring.tall.trackPips = ppGachiTrackPips(before.happiness, need);
      momentDuring.tall.trackNew = false;
      momentDuring.tall.hint = "A:skip";
      pillAfterCard = true;
      if (startMoment(false, 0, card, from)) {
        return;
      }
    } else {
      t.track = PP_CARD_TRACK_NONE;
      tallGenericCard(card, action, result);
    }
    showCard(card, from, now);
    return;
  }
  if (result == PP_GACHI_EVOLVED) {
    PpCreature c;
    bool known = ppGachiCreature(st.petDex, c);
    ppGachiUpperName(st.petDex, tcHeadline, sizeof(tcHeadline));
    snprintf(tcDetail1, sizeof(tcDetail1), "%s EVOLVED", name);
    snprintf(tcDetail2, sizeof(tcDetail2), "STAGE %u OF %u", static_cast<unsigned>(known ? c.stage : 1),
             static_cast<unsigned>(known ? c.stages : 1));
    t.stageCard = PP_SCARD_EVOLVED;
    t.caption = "IT EVOLVED";
    t.headline = tcHeadline;
    t.headlineSize = strlen(tcHeadline) <= 8 ? 3 : 2;
    t.detail1 = tcDetail1;
    t.detail2 = tcDetail2;
    momentDuring = tallStageCard(PP_SCARD_STILL);
    momentDuring.tall.caption = "SOMETHING IS HAPPENING";
    momentDuring.tall.headline = "EVOLVING";
    momentDuring.tall.headlineColor = kTallOrange;
    momentDuring.tall.hint = nullptr;
    if (startMoment(true, before.petDex, card, from)) {
      return;
    }
    showCard(card, from, now);
    return;
  }
  if (result == PP_GACHI_RETIRED) {
    // The pet that left walks off; the stage draws it as the old form.
    snprintf(tcDetail1, sizeof(tcDetail1), "%s - %u WIN%s", name, static_cast<unsigned>(before.petBattlesWon),
             before.petBattlesWon == 1 ? "" : "S");
    t.stageCard = PP_SCARD_RETIRE;
    t.caption = "OFF TO THE SANCTUARY";
    t.headline = "GOODBYE";
    t.detail1 = tcDetail1;
    t.detail2 = "NOW IN THE SANCTUARY";
    card.dex = before.petDex;
    card.shiny = before.petShiny;
    card.emptyBall = false;
    stageOldDex = before.petDex;
    showCard(card, from, now);
    return;
  }
  tallGenericCard(card, action, result);
  showCard(card, from, now);
}

// Feed, Play, Battle and Evolve rows of the PokeGachi page, and the home
// screen's buttons on a touch screen. `from` is where the result card returns:
// the page (MODE_MENU) or the home screen (MODE_STATUS).
static void runGachiAction(uint8_t id, uint32_t now, Mode from)
{
  if (!ppGachiEnabled()) {
    // The action rows do nothing while PokeGachi is off.
    return;
  }
  const PpGachiState& st = ppGachiState();
  const char* line1 = "";
  const char* line2 = "";
  if (id == PP_MENU_ACTION_GACHI_BATTLE) {
    PpCreatureId opponent = 0;
    if (ppGachiBattleOpponent(opponent)) {
      ppGachiFlowStartBattle(flow, opponent);
      // The tall screen lets A (or a tap) move on from a shown round.
      flow.roundSkips = tallScreen();
      ppLog().println("Display: battle");
      enterFlow(from);
      return;
    }
    ppGachiResultText(PP_GACHI_ACT_BATTLE, st.hasPet ? PP_GACHI_NO_OPPONENT : PP_GACHI_NO_PET, line1, line2);
    PpGachiCard card = petCard(line1, line2);
    if (tallScreen()) {
      card = tallStageCard(PP_SCARD_STILL);
      if (st.hasPet) {
        card.tall.caption = "NOBODY TO FIGHT";
        card.tall.headline = "NO OPPONENT";
        card.tall.headlineSize = 2;
        card.tall.detail1 = "CATCH A POKEMON";
        card.tall.detail2 = "TO FIND ONE";
      } else {
        tallGenericCard(card, PP_GACHI_ACT_BATTLE, PP_GACHI_NO_PET);
      }
    }
    showCard(card, from, now);
    return;
  }
  if (id == PP_MENU_ACTION_GACHI_ADVANCE && tallScreen() && !retireConfirmed && st.hasPet &&
      ppGachiReady(st, ppGachiActivePack()) && ppGachiIsFinalForm(st, ppGachiActivePack())) {
    // Retiring cannot be undone: ask first, the safe choice under the cursor.
    ppGachiFlowShowConfirm(flow);
    syncStage(now);
    ppStageShowCard(stage, PP_SCARD_STILL, now);
    ppLog().println("Display: retire confirm");
    enterFlow(from);
    return;
  }
  retireConfirmed = false;
  const PpGachiState before = st;
  bool hadPet = st.hasPet;
  PpCreatureId dexBefore = st.petDex;
  bool shinyBefore = st.petShiny;
  PpGachiAction action;
  PpGachiResult result;
  switch (id) {
    case PP_MENU_ACTION_GACHI_FEED: {
      action = PP_GACHI_ACT_FEED;
      result = ppGachiDoFeed();
      break;
    }
    case PP_MENU_ACTION_GACHI_PLAY: {
      action = PP_GACHI_ACT_PLAY;
      result = ppGachiDoPlay();
      if ((result == PP_GACHI_OK || result == PP_GACHI_PLAY_FULL) && tallScreen()) {
        // Play always takes the pet somewhere new, full JOY or not: a display pick from
        // the clock, not a game roll, so the game's random state is untouched.
        ppGachiSetLocation(ppStageNextLocation(st.location, PP_LOC_COUNT, micros()));
      }
      break;
    }
    case PP_MENU_ACTION_GACHI_ADVANCE: {
      action = PP_GACHI_ACT_ADVANCE;
      result = ppGachiDoAdvance();
      break;
    }
    default: {
      return;
    }
  }
  // The result is applied; its save waits for the screen to go dark
  // (ppDisplayDark). Everything below only shows it.
  if (tallScreen()) {
    runTallResult(action, result, before, from, now);
    return;
  }
  ppGachiResultText(action, result, line1, line2);
  PpGachiCard card = petCard(line1, line2);
  if (hadPet && !st.hasPet) {
    // Retired: the card shows the pet that left, not the empty ball.
    card.dex = dexBefore;
    card.shiny = shinyBefore;
    card.emptyBall = false;
  }
  bool animations = ppSettings().animations;
  if (action == PP_GACHI_ACT_FEED && result == PP_GACHI_OK && animations) {
    // The pet eats, a berry beside it. Refusals idle; Animations off is step 1's still.
    card.spriteAnim = PP_SANIM_EAT;
    card.berry = true;
  }
  // Play with a pet shows the walk whether or not it counted; only an evolve
  // shows the flicker. Each falls back to the card alone when it cannot run.
  if (hadPet && action == PP_GACHI_ACT_PLAY && startMoment(false, 0, card, from)) {
    return;
  }
  if (hadPet && action == PP_GACHI_ACT_ADVANCE && result == PP_GACHI_EVOLVED &&
      startMoment(true, dexBefore, card, from)) {
    return;
  }
  showCard(card, from, now);
}

// Leaves the flow for the screen it came from. waitForRelease makes the press
// that closed the card do nothing else there.
static void returnFromFlow(uint32_t now)
{
  if (stage.moment == PP_MOMENT_CARD) {
    ppStageCancel(stage);
  }
  stageOldDex = 0;
  if (pillAfterCard) {
    pillAfterCard = false;
    ppStageShowPill(stage, now);
  }
  mode = flowReturn;
  waitForRelease = true;
  if (mode == MODE_MENU) {
    ppMenuKeepAlive(menuState, now);
    drawMenu();
  } else {
    // Back on the home screen: the normal Screen sleep time applies again.
    backlightUntil = millis() + screenSleepMs();
    drawHomeScreen();
  }
}

static void finishBattle(uint32_t now)
{
  bool won = flow.battle.won;
  uint8_t experienceBefore = ppGachiState().experience;
  ppGachiBattleFinish(won);
  if (tallScreen()) {
    // The battle's black screen, the pet alone: hearts and the XP pip for a win, the
    // FAINT stars for a loss (nothing is lost and the opponent still waits).
    const PpGachiState& st = ppGachiState();
    const PpPack& pack = ppGachiActivePack();
    PpGachiCard card = petCard("", "");
    PpGachiTallCard& t = card.tall;
    t.look = PP_CARD_LOOK_FIGHT;
    t.opponentDex = flow.battle.opponentDex;
    t.myWins = flow.battle.myWins;
    t.theirWins = flow.battle.theirWins;
    t.hint = "A:ok";
    if (won) {
      uint8_t need = ppGachiNeed(st, pack);
      t.fightMark = 1;
      t.headline = "YOU WIN";
      t.headlineColor = kTallGreen;
      t.track = PP_CARD_TRACK_XP;
      t.trackPips = ppGachiTrackPips(st.experience, need);
      t.trackNew = t.trackPips > ppGachiTrackPips(experienceBefore, need);
      t.trackReady = ppGachiReady(st, pack);
      snprintf(tcDetail1, sizeof(tcDetail1), "%u WIN%s SO FAR", static_cast<unsigned>(st.petBattlesWon),
               st.petBattlesWon == 1 ? "" : "S");
      t.detail1 = tcDetail1;
    } else {
      char opp[16];
      ppGachiUpperName(flow.battle.opponentDex, opp, sizeof(opp));
      t.fightMark = 2;
      t.headline = "YOU LOSE";
      t.headlineColor = kTallRed;
      if (strlen(opp) <= 8) {
        snprintf(tcDetail1, sizeof(tcDetail1), "%s IS STILL WAITING", opp);
        snprintf(tcDetail2, sizeof(tcDetail2), "NOTHING LOST");
      } else {
        snprintf(tcDetail1, sizeof(tcDetail1), "%s IS STILL", opp);
        snprintf(tcDetail2, sizeof(tcDetail2), "WAITING. NOTHING LOST");
      }
      t.detail1 = tcDetail1;
      t.detail2 = tcDetail2;
    }
    showCard(card, flowReturn, now);
    return;
  }
  const char* line1 = "You lost";
  const char* line2 = "Try again";
  if (won) {
    line1 = "You won!";
    // Empty when the track was already full: the win counts, the point does not.
    line2 = ppGachiState().experience > experienceBefore ? "Experience up" : "";
  }
  showCard(petCard(line1, line2), flowReturn, now);
}

// B = next, A = select, read through the flow each loop; both down does nothing.
static void updateFlow(uint32_t now)
{
  bool nextEdge = buttonB.pressedEdge;
  bool selectEdge = buttonA.pressedEdge;
  if (buttonA.down && buttonB.down) {
    nextEdge = false;
    selectEdge = false;
  }
  // The opponent's pick is drawn only on the loop where this A press throws.
  PpGachiPick theirPick = PP_PICK_FIRE;
  if (flow.screen == PP_GSCREEN_BATTLE && !flow.roundShowing && selectEdge && !nextEdge) {
    theirPick = ppGachiOpponentPick();
  }
  switch (ppGachiFlowUpdate(flow, nextEdge, selectEdge, theirPick, now)) {
    case PP_GFLOW_REDRAW: {
      drawFlow();
      break;
    }
    case PP_GFLOW_CARD_DONE: {
      if (flow.card.isArrival) {
        ppGachiAckArrival();
      }
      returnFromFlow(now);
      break;
    }
    case PP_GFLOW_BATTLE_DONE: {
      finishBattle(now);
      break;
    }
    case PP_GFLOW_CONFIRM_DONE: {
      ppStageCancel(stage);
      if (flow.confirmYes) {
        retireConfirmed = true;
        runGachiAction(PP_MENU_ACTION_GACHI_ADVANCE, now, flowReturn);
      } else {
        returnFromFlow(now);
      }
      break;
    }
    default: {
      break;
    }
  }
}

// One loop of a moment. It ends when its time is up or on any press, then its
// result card shows and returns to where the action came from (the menu page,
// as in step 1). The press that skips is consumed: the card's waitForRelease
// keeps it from closing the card.
static void updateMoment(uint32_t now)
{
  if (buttonA.pressedEdge || buttonB.pressedEdge || ppStageMomentDone(stage, now)) {
    endMoment();
    ppLog().println("Display: moment over");
    showCard(momentCard, momentReturn, now);
    return;
  }
  if (tallScreen() && momentDuring.tall.look == PP_CARD_LOOK_STAGE) {
    // The card under the stage stays; after a second the play names the chase.
    if (stage.moment == PP_MOMENT_PLAY && !momentCaptionSwitched &&
        static_cast<uint32_t>(now - stage.momentAt) >= PP_STAGE_PLAY_INTRO_MS) {
      momentCaptionSwitched = true;
      PpScreen& s = ppScreen();
      ppGachiDrawTallCaption(s.gfx(), s.width(), s.height(), momentCard.tall.caption, kColors);
      presentAll();
    }
    tickStage(now);
    return;
  }
  // Catcher events during the moment changed the counters or the link word:
  // the home lines under the stage follow, as on the home screen.
  if (statusDirty || (countdownVisible() && sleepSecondsLeft(now) != countdownShown)) {
    drawStatusLines();
  }
  tickStage(now);
}

// Screen sleep during a moment: the moment is dropped and no card shows, as a
// card is dropped today; the result was applied before the moment began. The
// menu under it closes, so the screen wakes on the home screen.
static void leaveMomentForSleep()
{
  ppLog().println("Display: moment dropped for sleep");
  endMoment();
  menuState.open = false;
  mode = MODE_STATUS;
  statusDirty = true;
}

// Screen sleep while a card or battle shows. A battle is abandoned with no
// result; a card just closes, and an arrival card stays pending so it shows
// again on the next lit home screen. A menu under it closes too, so the screen
// wakes on the home screen as after a menu timeout. Nothing is drawn.
static void leaveFlowForSleep()
{
  stageOldDex = 0;
  retireConfirmed = false;
  pillAfterCard = false;
  if (flow.screen == PP_GSCREEN_BATTLE) {
    ppLog().println("Display: battle abandoned");
  }
  ppGachiFlowAbandon(flow);
  menuState.open = false;
  mode = MODE_STATUS;
  statusDirty = true;
}

// The screen sleep timer, unchanged by PokeGachi: presses extend it as always.
static void sleepIfDue(uint32_t now)
{
  if (!backlightOn || static_cast<int32_t>(now - backlightUntil) < 0) {
    return;
  }
  if (mode == MODE_GACHI) {
    leaveFlowForSleep();
  } else if (mode == MODE_MOMENT) {
    leaveMomentForSleep();
  } else if (mode == MODE_MENU) {
    // A card closed back to the menu on the loop the timer ran out: the menu
    // never stays open under a dark screen.
    menuState.open = false;
    mode = MODE_STATUS;
    statusDirty = true;
  }
  setBacklight(false);
}

// The new pet card waits for the lit home screen with no animation playing
// (checked by the caller) and no button in use.
static bool arrivalCardDue()
{
  return ppGachiEnabled() && ppGachiState().arrivalPending && !buttonA.down && !buttonB.down && !comboArmed &&
         !waitForRelease;
}

static void applyMenuResult(PpMenuResult result, uint32_t now);

// A pack row of the PACK list. The active pack is the same as Back. Otherwise the
// game being left is saved first (inside ppGachiSwitchPack); when that fails the
// switch does not happen and the list stays up.
static void choosePack(uint8_t index, uint32_t now)
{
  if (index == ppGachiActivePackIndex()) {
    applyMenuResult(ppMenuInput(menuState, ppSettingsMenu(), PP_MENU_IN_BACK, now), now);
    return;
  }
  if (!ppGachiSwitchPack(index)) {
    ppLog().println("Display: pack switch failed");
    return;
  }
  // The new game is on. Drop whatever belonged to the old one: the stage's
  // reaction and moment, its frame times, and the old evolve picture.
  ppStageCancel(stage);
  endMoment();
  timingsLoaded = false;
  timingsPackId[0] = '\0';
  ppLog().println("Display: pack switched");
  snprintf(cardLine, sizeof(cardLine), "%s", ppGachiActivePack().name);
  PpGachiCard card = petCard("Now playing", cardLine);
  closeMenu();
  showCard(card, MODE_STATUS, now);
}

static void applyMenuResult(PpMenuResult result, uint32_t now)
{
  switch (result.outcome) {
    case PP_MENU_OUT_REDRAW: {
      drawMenu();
      break;
    }
    case PP_MENU_OUT_CLOSED: {
      closeMenu();
      break;
    }
    case PP_MENU_OUT_ACTION: {
      switch (result.id) {
        case PP_MENU_ACTION_IDENTITY: {
          switchIdentity(result.arg);
          break;
        }
        case PP_MENU_ACTION_GACHI_FEED:
        case PP_MENU_ACTION_GACHI_PLAY:
        case PP_MENU_ACTION_GACHI_BATTLE:
        case PP_MENU_ACTION_GACHI_ADVANCE: {
          runGachiAction(result.id, now, MODE_MENU);
          break;
        }
        case PP_MENU_LIST_PACKS: {
          choosePack(result.arg, now);
          break;
        }
        case PP_MENU_ACTION_GACHI_ENABLE: {
          if (!ppGachiAvailable()) {
            // No pack in this build: nothing to turn on, and the setting stays as it is.
            break;
          }
          // The PokeGachi row while the game is off: turn it on and go straight
          // in. With the game on, the same row is the way into its page.
          ppGachiSetEnabled(true);
          ppLog().println("Display: PokeGachi on");
          applyMenuResult(ppMenuInput(menuState, ppSettingsMenu(), PP_MENU_IN_SELECT, now), now);
          break;
        }
        case PP_MENU_ACTION_GACHI_RESET_NO: {
          applyMenuResult(ppMenuInput(menuState, ppSettingsMenu(), PP_MENU_IN_BACK, now), now);
          break;
        }
        case PP_MENU_ACTION_GACHI_RESET_YES: {
          ppGachiResetGame();
          ppLog().println("Display: PokeGachi reset");
          applyMenuResult(ppMenuInput(menuState, ppSettingsMenu(), PP_MENU_IN_BACK, now), now);
          break;
        }
        case PP_MENU_ACTION_DEMO: {
          // Out of the menu to the home screen; the demo starts on the next update.
          ppLog().println("Display: demo from the menu");
          closeMenu();
          demoWant = 1;
          break;
        }
        case PP_MENU_ACTION_UPDATE_NO: {
          applyMenuResult(ppMenuInput(menuState, ppSettingsMenu(), PP_MENU_IN_BACK, now), now);
          break;
        }
        case PP_MENU_ACTION_UPDATE_YES: {
          // Unsaved game progress goes to flash first: the bootloader keeps the
          // files, but nothing in RAM survives the reboot.
          ppGachiFlush();
          ppLog().println("Display: reboot to USB bootloader");
          Serial.flush();
          delay(100);
          enterUf2Dfu();  // does not return
          break;
        }
        default: {
          // Pokedex and Sanctuary rows: nothing to do.
          break;
        }
      }
      break;
    }
    default: {
      break;
    }
  }
}

static void updateMenu(uint32_t now)
{
  if (ppMenuTick(menuState, now).outcome == PP_MENU_OUT_CLOSED) {
    ppLog().println("Display: menu timeout");
    closeMenu();
    return;
  }
  // B = next, A = ok; both down does nothing. Taps do nothing here.
  PpMenuInput input;
  if (ppMenuTwoButtonInput(buttonB.pressedEdge, buttonA.pressedEdge, buttonB.down, buttonA.down, input)) {
    applyMenuResult(ppMenuInput(menuState, ppSettingsMenu(), input, now), now);
  }
}

// Shows the fill bar while A alone is held. The reset itself is done by the
// lifecycle code, which then calls ppDisplayOnFactoryReset().
static void updateResetHold(uint32_t now)
{
  if (!buttonA.down) {
    holdFired = false;
  }
  bool holding = mode == MODE_STATUS && buttonA.down && !buttonB.down && !waitForRelease && !comboArmed;
  if (!holding || holdFired) {
    if (holdShown) {
      holdShown = false;
      statusDirty = true;
    }
    holdActive = false;
    return;
  }
  if (!holdActive) {
    holdActive = true;
    holdStartedAt = now;
    return;
  }
  uint32_t held = now - holdStartedAt;
  if (anim.kind != PP_ANIM_NONE) {
    // An animation owns the screen; the bar is redrawn in full after it.
    holdShown = false;
    return;
  }
  if (held < kResetHoldShowAfterMs) {
    return;
  }
  if (!holdShown) {
    drawResetHold(held, true);
    holdShown = true;
    holdDrawAt = now;
  } else if (now - holdDrawAt >= kResetHoldDrawMs) {
    drawResetHold(held, false);
    holdDrawAt = now;
  }
}

static void updateCombo(uint32_t now)
{
  bool both = buttonA.down && buttonB.down;
  if (!both) {
    comboArmed = false;
    return;
  }
  if (!comboArmed) {
    comboArmed = true;
    comboStartedAt = now;
    return;
  }
  if (now - comboStartedAt >= kComboHoldMs) {
    comboArmed = false;
    openMenu(now);
  }
}

// The home screen's controls (PokeGachi on, the tall layout): the stage is PLAY, or
// EVOLVE / RETIRE when the pet is ready; FEED and FIGHT work as their rows on the
// PokeGachi page, and their cards come back here. A control that cannot act does nothing.
// RETIRE opens the PokeGachi page with its Retire row, so a stray press never retires
// the pet: the confirm card comes with the card screens.
static void actHome(PpHomeCtl ctl, uint32_t now)
{
  if (!ppHomeIsLive(homeLive(), ctl)) {
    return;
  }
  if (pendingHome != PP_HOME_NONE) {
    // Already waking for a press: that one acts when the hop ends.
    return;
  }
  if (stage.base == PP_STAGE_ASLEEP && stageOnScreen() && ppSettings().animations) {
    // A sleeping pet wakes first (the WAKE hop), then the control acts, and the pet
    // dozes off again on its own: the game works without the phone.
    ppStageWakeBrief(stage, now);
    pendingHome = ctl;
    pendingHomeAt = now + ppStageReactionMs(PP_REACT_WAKE);
    touchBacklight(now, ppStageReactionMs(PP_REACT_WAKE) + pressLitMs());
    return;
  }
  runHome(ctl, now);
}

// The control's action itself (actHome decides when).
static void runHome(PpHomeCtl ctl, uint32_t now)
{
  if (!ppHomeIsLive(homeLive(), ctl)) {
    return;
  }
  const PpGachiState& st = ppGachiState();
  bool ready = ppGachiReady(st, ppGachiActivePack());
  switch (ctl) {
    case PP_HOME_STAGE: {
      if (!ready) {
        runGachiAction(PP_MENU_ACTION_GACHI_PLAY, now, MODE_STATUS);
        break;
      }
      PpCreature c;
      bool final = ppGachiCreature(st.petDex, c) && c.evolvesTo == 0;
      if (final && !tallScreen()) {
        openMenu(now, ppMenuPagePokegachi());
      } else {
        runGachiAction(PP_MENU_ACTION_GACHI_ADVANCE, now, MODE_STATUS);
      }
      break;
    }
    case PP_HOME_FEED: {
      runGachiAction(PP_MENU_ACTION_GACHI_FEED, now, MODE_STATUS);
      break;
    }
    case PP_HOME_FIGHT: {
      runGachiAction(PP_MENU_ACTION_GACHI_BATTLE, now, MODE_STATUS);
      break;
    }
    default: {
      break;
    }
  }
}

// The press that waited for the wake hop acts now, if the home screen is still up.
static void updatePendingHome(uint32_t now)
{
  if (pendingHome == PP_HOME_NONE) {
    return;
  }
  if (!tallHomeShowing() || !backlightOn || anim.kind != PP_ANIM_NONE) {
    pendingHome = PP_HOME_NONE;
    return;
  }
  if (static_cast<int32_t>(now - pendingHomeAt) < 0) {
    return;
  }
  PpHomeCtl ctl = static_cast<PpHomeCtl>(pendingHome);
  pendingHome = PP_HOME_NONE;
  runHome(ctl, now);
}

// B on the tall home screen: the focus moves to the next live control.
static void moveHomeFocus()
{
  PpHomeCtl next = ppHomeFocusNext(static_cast<PpHomeCtl>(homeFocus), homeLive());
  if (next != homeFocus) {
    homeFocus = next;
    statusDirty = true;
  }
}

#if PP_HAS_TOUCH

// ---- Touch: taps only, on a screen a button lit ---------------------------

// This loop's tap, when one may act: reported on release, with the screen lit,
// its lit period started by a button, and both buttons up (a button in use owns
// the screen). Only such a tap keeps the screen lit as a press does; a finger
// held down does not. The touch chip is not read while the screen is dark, so
// a touch can never light it.
static bool pollTap(uint32_t now, PpTouchTap& tap)
{
  if (!backlightOn) {
    ppTouchReset(touchState);
    return false;
  }
  PpTouchSample sample = { false, 0, 0 };
  sample.down = ppScreen().readTouch(sample.x, sample.y);
  if (!ppTouchUpdate(touchState, sample, now, tap)) {
    return false;
  }
  bool mayAct = ppTouchMayAct(backlightOn, litByButton) && !buttonA.down && !buttonB.down;
  // For bring-up: the point printed should be where the finger was.
  Serial.print("Display: tap ");
  Serial.print(tap.x);
  Serial.print(",");
  Serial.print(tap.y);
  Serial.println(mayAct ? "" : " ignored");
  if (!mayAct) {
    return false;
  }
  touchBacklight(now, pressLitMs());
  return true;
}

// A tap on the tall home screen: the control under it takes the focus and acts.
static void tapHome(const PpTouchTap& tap, uint32_t now)
{
  if (!ppGachiEnabled() || anim.kind != PP_ANIM_NONE || holdShown) {
    return;
  }
  PpScreen& s = ppScreen();
  PpGachiTallLayout layout;
  if (!ppGachiTallHome(s.width(), s.height(), layout)) {
    return;
  }
  PpTouchZone zones[3];
  uint8_t n = ppGachiTallZones(layout, zones);
  if (!ppTouchSameZone(zones, n, tap.x, tap.y, touchState.x1, touchState.y1)) {
    return;
  }
  PpHomeCtl ctl = static_cast<PpHomeCtl>(ppTouchZoneAt(zones, n, tap.x, tap.y));
  if (!ppHomeIsLive(homeLive(), ctl)) {
    return;
  }
  homeFocus = ctl;
  actHome(ctl, now);
}

// The settings menu does not take taps (Travis, 12-07 on the real board): a
// stray finger there could pick Update, Reset game or another identity. The
// menu is buttons only, B next and A ok. A tap still keeps the screen lit.

// A tap on a card, a play chase or an evolve flicker is this loop's A press:
// it closes or skips it as the button does. On a battle only a tap on a pick
// counts: the cursor moves there and the pick is thrown, as B then A would;
// while a round shows the flow ignores it, as it does the buttons.
static void tapFlow(const PpTouchTap& tap)
{
  if (mode == MODE_GACHI && flow.screen == PP_GSCREEN_CONFIRM) {
    PpScreen& s = ppScreen();
    PpGachiTallLayout L;
    if (!ppGachiTallHome(s.width(), s.height(), L)) {
      return;
    }
    PpTouchZone zones[3];
    uint8_t n = ppGachiTallZones(L, zones);
    if (!ppTouchSameZone(zones, n, tap.x, tap.y, touchState.x1, touchState.y1)) {
      return;
    }
    uint8_t id = ppTouchZoneAt(zones, n, tap.x, tap.y);
    if (id == PP_HOME_FEED) {
      flow.confirmCursor = 0;
    } else if (id == PP_HOME_FIGHT) {
      flow.confirmCursor = 1;
    } else {
      return;
    }
  }
  if (mode == MODE_GACHI && flow.screen == PP_GSCREEN_BATTLE) {
    if (flow.roundShowing) {
      if (flow.roundSkips) {
        buttonA.pressedEdge = true;
      }
      return;
    }
    PpScreen& s = ppScreen();
    PpGachiBattleLayout layout;
    ppGachiBattleLayout(s.width(), s.height(), layout);
    PpTouchZone zones[PP_GACHI_BATTLE_PICKS];
    uint8_t n = ppGachiBattleZones(layout, zones);
    if (!ppTouchSameZone(zones, n, tap.x, tap.y, touchState.x1, touchState.y1)) {
      return;
    }
    flow.battle.cursor = static_cast<uint8_t>(ppTouchZoneAt(zones, n, tap.x, tap.y) - 1);
  }
  buttonA.pressedEdge = true;
}

#endif  // PP_HAS_TOUCH

#if PP_HAS_BATTERY_GAUGE

// The icon from the latest battery sample: none before the first one, the
// percent held against flicker, and the charging mark while on USB.
static void updateBattery()
{
  const PpBatteryState& b = ppFeedbackBatteryState();
  if (b.millivolts == 0) {
    return;
  }
  battery.percent = ppBatteryStablePercent(battery.percent, b.percent, !battery.present);
  battery.present = true;
  battery.charging = b.charging || b.usbPresent;
}

// True when the icon on screen is not the one the state wants.
static bool batteryChanged()
{
  return battery.present != batteryDrawn.present || battery.percent != batteryDrawn.percent ||
         battery.charging != batteryDrawn.charging;
}

#endif  // PP_HAS_BATTERY_GAUGE

}  // namespace

static void directorTick(uint32_t now);
static void demoTick(uint32_t now);
static uint8_t applyStance(uint32_t now);

void ppDisplayBegin()
{
  pinMode(buttonA.pin, INPUT_PULLUP);
  pinMode(buttonB.pin, INPUT_PULLUP);
  if (!ppScreen().begin()) {
    ppLog().println("Display: no panel");
    return;
  }
  started = true;
  ppGachiFlowReset(flow);
#if PP_HAS_TOUCH
  ppTouchReset(touchState);
#endif
  backlightUntil = millis() + screenSleepMs();
  if (tallScreen()) {
    // The boot screen with the version; ppDisplayUpdate swaps in the home screen.
    PpScreen& s = ppScreen();
    ppStatusDrawBoot(s.gfx(), s.width(), s.height(), PP_FIRMWARE_VERSION, kColors);
    presentAll();
    bootShownAt = millis();
    bootShowing = true;
  } else {
    drawHomeScreen();
  }
#if PP_HAS_BACKLIGHT_DIM
  // A board that dims lights at its level, and its begin() may leave the light
  // off (see PpScreen::begin). The first screen is drawn and shown: light it now.
  ppScreen().backlight(backlightLevel());
#endif
#if PP_HAS_DEVICE_ANIMS
  if (ppSettings().animations) {
    startAnim(PP_ANIM_BOOT, millis());
  }
#endif
  ppLog().println("Display: up (" PP_BOARD_NAME ")");
  static const PpStageRichArt kRichArt = {ppRichArtAnim, ppRichArtSprite, ppRichArtLift};
  ppGachiStageSetRichArt(&kRichArt);
  ppRichArtBegin();
}

bool ppDisplayDebugCommand(const char* cmd)
{
  return debugCommand(cmd);
}

bool ppDisplayDemoAvailable()
{
  const PpGachiState& st = ppGachiState();
  return started && tallScreen() && ppGachiEnabled() && st.hasPet && !st.arrivalPending && ppRichArtOn() &&
         ppSettings().animations;
}

void ppDisplayUpdate()
{
  if (!started) {
    return;
  }
  if (ppRichArtUpdate()) {
    ppRichArtTimings(stageTimings);
  }
  uint32_t now = millis();
  if (bootShowing) {
    // The boot screen stays its time, or until a button is pressed.
    bool pressed = digitalRead(buttonA.pin) == LOW || digitalRead(buttonB.pin) == LOW;
    if (now - bootShownAt < kBootScreenMs && !pressed) {
      return;
    }
    bootShowing = false;
    waitForRelease = pressed;   // the press that ended it does nothing else
    drawHomeScreen();
  }
#if PP_HAS_BATTERY_GAUGE
  updateBattery();
#endif
  // A reaction belongs to the screen it began on. Once the stage is not
  // showing (menu, card, battle, dark screen, an old animation) it is dropped,
  // before a button press can wake the home screen and show the rest of it.
  if (stage.reaction != PP_REACT_NONE && !stageOnScreen()) {
    ppStageCancel(stage);
  }
  // A play or evolve moment lives only in MODE_MOMENT. Every way out ends it;
  // this is the backstop, since a moment left set would block every reaction.
  if (stage.moment != PP_MOMENT_NONE && mode != MODE_MOMENT &&
      !(mode == MODE_GACHI && stage.moment == PP_MOMENT_CARD)) {
    endMoment();
  }
  readButton(buttonA, now);
  readButton(buttonB, now);
#if PP_HAS_TOUCH
  // PP_HAS_TOUCH stands in for "bring-up board": only the touch board logs its button presses.
  if (buttonA.pressedEdge) {
    ppLog().println("Display: button A");
  }
  if (buttonB.pressedEdge) {
    ppLog().println("Display: button B");
  }
#endif

  if (buttonA.pressedEdge || buttonB.pressedEdge) {
    bool wasDark = !backlightOn;
    touchBacklight(now, pressLitMs());
#if PP_HAS_TOUCH
    litByButton = true;
#endif
    if (wasDark) {
      // First press only wakes the screen.
      buttonA.pressedEdge = false;
      buttonB.pressedEdge = false;
    }
  }

  if (buttonA.down || buttonB.down) {
    touchBacklight(now, kHeldKeepMs);
  }

  if (waitForRelease) {
    if (!buttonA.down && !buttonB.down) {
      waitForRelease = false;
    }
    buttonA.pressedEdge = false;
    buttonB.pressedEdge = false;
  }

#if PP_HAS_TOUCH
  PpTouchTap tap = { 0, 0 };
  bool tapped = pollTap(now, tap);
  if (tapped && (mode == MODE_GACHI || mode == MODE_MOMENT)) {
    // Read below as this loop's A press.
    tapFlow(tap);
    tapped = false;
  }
#endif

  // On every screen, so a streak cools off behind a menu and a demo ends when the home
  // screen is left. Off the home screen nothing is visible, so nothing plays.
  demoTick(now);
  if (tallScreen() && started && ppGachiEnabled()) {
    if (ppRichArtOn()) {
      directorTick(now);
    } else {
      // No rich art (any more): the plain stroll, and no berry owed.
      berryPending = false;
      applyStance(now);
    }
  }

  if (mode == MODE_MENU) {
    updateMenu(now);
    return;
  }

  if (mode == MODE_MOMENT) {
    // The moment alone reads the buttons; a press ends it and nothing else.
    updateMoment(now);
    sleepIfDue(now);
    return;
  }

  if (mode == MODE_GACHI) {
    // The flow alone reads the buttons; a press that closes a card or ends
    // a battle is consumed there and the loop ends here.
    updateFlow(now);
    if (mode == MODE_GACHI) {
      tickCard(now);
    }
    sleepIfDue(now);
    return;
  }

  if (!waitForRelease) {
    updateCombo(now);
  }
  updateResetHold(now);
  // Five quick B taps on the home screen open the PokeGachi page, only while
  // PokeGachi is on. The fifth press waits for release inside the menu.
  // On the tall pet face each of those presses also moves the focus.
  bool tallHome = tallHomeShowing() && anim.kind == PP_ANIM_NONE;
  if (tallHome && buttonB.pressedEdge && !buttonA.down && !holdShown) {
    moveHomeFocus();
  }
  if (mode == MODE_STATUS && buttonB.pressedEdge && !buttonA.down && ppGachiEnabled() &&
      ppTapCounterTap(quickTaps, now)) {
    openMenu(now, ppMenuPagePokegachi());
  }
  // A short press of A alone acts on the focus (pp_home_focus.h); a hold, a chord or
  // the press that woke the screen never does.
  if (!tallHome || mode != MODE_STATUS) {
    ppHomePressReset(homePress);
  } else if (ppHomePressUpdate(homePress, buttonA.pressedEdge, buttonA.down, buttonB.down, now)) {
    actHome(static_cast<PpHomeCtl>(homeFocus), now);
  }
  updatePendingHome(now);
  if (feedFlashOn && static_cast<int32_t>(now - feedFlashUntil) >= 0) {
    feedFlashOn = false;
    statusDirty = true;
  }
  // A burst that has gone quiet gets one reaction to how it went (tall screen, no rich art).
  if (tallScreen() && started && ppGachiEnabled() && mode == MODE_STATUS && !ppRichArtOn()) {
    PpPetReaction summary = ppReactGateTick(reactGate, reactionCanPlay(now), now);
    if (summary != PP_REACT_NONE) {
      playReaction(summary, false, now);
    }
  }
#if PP_HAS_TOUCH
  if (tapped && mode == MODE_STATUS) {
    tapHome(tap, now);
  }
#endif
#if PP_HAS_BATTERY_GAUGE
  // The icon sits in the top bar, which a lines-only redraw leaves alone: a new
  // level or charging mark redraws the lit home screen.
  if (mode == MODE_STATUS && backlightOn && anim.kind == PP_ANIM_NONE && !holdShown && batteryChanged()) {
    drawHomeScreen();
  }
#endif
  if (anim.kind != PP_ANIM_NONE && mode == MODE_STATUS) {
    if (ppAnimDone(anim, now)) {
      anim.kind = PP_ANIM_NONE;
      // A pet that just arrived is announced straight away, without one
      // loop of the pet face showing it first.
      if (backlightOn && !holdShown && arrivalCardDue()) {
        showArrivalCard(now);
      }
      if (mode == MODE_STATUS) {
        drawHomeScreen();
      }
    } else if (now - animFrameAt >= kAnimFrameMs) {
      animFrameAt = now;
      if (!drawAnimFrame(now)) {
        anim.kind = PP_ANIM_NONE;
        drawStatusFrame();
      }
    }
  } else if (mode == MODE_STATUS && !holdShown && backlightOn) {
    if (arrivalCardDue()) {
      showArrivalCard(now);
    } else if (statusDirty) {
      drawStatusLines();
    } else if (countdownVisible() && sleepSecondsLeft(now) != countdownShown) {
      if (ppGachiEnabled()) {
        // The pet face prints its lines without a background: redraw the band.
        drawStatusLines();
      } else {
        drawCountdown(now);
      }
    }
  }
  // The stage sits above the lines band, clear of the reset bar, so it keeps
  // moving while A is held. Nothing ticks on a dark screen or with Animations off,
  // except on the tall screen, where the marks still come and go as still pictures.
  if (stageOnScreen() && (ppSettings().animations || tallScreen())) {
    tickStage(now);
  }
  sleepIfDue(now);
}

// The events the tall screen answers with a small mark and the reaction cooldown.
static bool tallMarkEvent(PpFeedbackEvent event)
{
  switch (event) {
    case PP_FEEDBACK_CAUGHT:
    case PP_FEEDBACK_FLED:
    case PP_FEEDBACK_POKESTOP_SPUN:
    case PP_FEEDBACK_SPIN_FAILED:
    case PP_FEEDBACK_STOP_PASSED:
    case PP_FEEDBACK_POKEMON_NEARBY: {
      return true;
    }
    default: {
      return false;
    }
  }
}

// ---- the 1.47 stage with rich art: the pet follows the catch streak ----

// The pet can show a beat of its own: the lit home stage, animations on, no play or
// evolve scene up. A beat that arrives while another plays waits its turn on the stage.
static bool directorVisible()
{
  // By a sign the pet waits: a step-up is kept for when the sign is gone.
  return marksVisible() && ppSettings().animations && stage.moment == PP_MOMENT_NONE && stage.base == PP_STAGE_IDLE;
}

// The stance for the level the pet last showed. Without rich art: the plain stroll.
static uint8_t applyStance(uint32_t now)
{
  if (!ppRichArtOn()) {
    ppStageSetStance(stage, PP_ROLE_IDLE, true, now);
    return 0;
  }
  PpTrackPlay p = ppTrackResolve(track, ppDirectorStance(director), ppRichArtRolesHad());
  PpAnimRole role = p.role < PP_ROLE_COUNT ? static_cast<PpAnimRole>(p.role) : PP_ROLE_IDLE;
  ppStageSetStance(stage, role, (p.flags & PP_TF_STAND) == 0, now);
  return p.flags;
}

static void playBeat(uint8_t state, uint32_t now)
{
  if (state >= PP_TS_COUNT) {
    return;
  }
  PpTrackPlay p = ppTrackResolve(track, static_cast<PpTrackState>(state), ppRichArtRolesHad());
  if (p.role >= PP_ROLE_COUNT) {
    if ((p.flags & PP_TF_FLOP) != 0 && !ppStageBusy(stage, now)) {
      // Nothing sad among its animations: the plain flop.
      playReaction(PP_REACT_FLOP, false, now);
    }
    return;
  }
  if (p.anim != nullptr) {
    if (ppRichArtPrefer(p.role, p.anim)) {
      ppRichArtTimings(stageTimings);
    } else if (state == PP_TS_SPIN_LOOK) {
      // Nothing that looks up: the pet skips the look.
      return;
    }
  }
  ppStagePlayRole(stage, static_cast<PpAnimRole>(p.role), p.times, now);
}

// A beat lights nothing: a dark screen stays dark.
static void applyCue(const PpCue& cue, uint32_t now)
{
  if (marksVisible()) {
    if (cue.catchMark) {
      ppStageMarkCount(stage, PP_MARK_CATCH, cue.catchCount, now);
    }
    if (cue.fleeMark) {
      ppStageMark(stage, PP_MARK_FLEE, now);
    }
    if (cue.disk) {
      ppStageMark(stage, PP_MARK_DISK, now);
      berryPending = true;
      berryHollow = !cue.berry;
      berryAt = now + kBerryAfterDiskMs;
    }
  }
  if (cue.bubble && !ppStageBusy(stage, now)) {
    playReaction(PP_REACT_BUBBLE, false, now);
  }
  playBeat(cue.beat, now);
  playBeat(cue.beat2, now);
  applyStance(now);
}

static void directorEvent(PpFeedbackEvent event, bool berry, uint32_t now)
{
  if (marksVisible() && (event == PP_FEEDBACK_SPIN_FAILED || event == PP_FEEDBACK_STOP_PASSED)) {
    // The stop gave nothing: turned down, or the bag is full.
    ppStageMark(stage, PP_MARK_SPIN_DOWN, now);
  }
  const uint8_t flags = applyStance(now);
  applyCue(ppDirectorOnEvent(director, event, berry, directorVisible(), flags, now), now);
}

static void directorTick(uint32_t now)
{
  applyCue(ppDirectorTick(director, directorVisible(), now), now);
  if (berryPending && static_cast<int32_t>(now - berryAt) >= 0) {
    berryPending = false;
    if (marksVisible()) {
      ppStageMark(stage, berryHollow ? PP_MARK_SPIN_HOLLOW : PP_MARK_SPIN, now);
      if (berryHollow) {
        feedFlashOn = true;
        feedFlashUntil = now + kFeedFlashMs;
        statusDirty = true;
      }
    }
  }
}

// ---- the scripted demo ----

static void demoStop(uint32_t now, const char* why)
{
  demoOn = false;
  berryPending = false;
  ppMarksInit(stage.marks);   // the script's ball and berry go with it
  ppDirectorReset(director);
  syncStage(now);          // back to what GO says
  applyStance(now);
  statusDirty = true;
  ppLog().print("Demo: ");
  ppLog().println(why);
}

static void demoStart(uint32_t now)
{
  const PpGachiState& st = ppGachiState();
  if (!started || !tallScreen() || !ppGachiEnabled() || mode != MODE_STATUS || anim.kind != PP_ANIM_NONE ||
      !st.hasPet || st.arrivalPending || !ppRichArtOn() || !ppSettings().animations ||
      stage.moment != PP_MOMENT_NONE) {
    ppLog().println("Demo: needs the home screen, Animations on and a pet with rich art");
    return;
  }
  // The same start every run: a fresh stage and the same dice for it and for the art.
  ppStageInit(stage, now);
  stage.rng = PP_DEMO_SEED;
  ppRichArtReseed(PP_DEMO_SEED);
  ppRichArtTimings(stageTimings);
  ppDirectorReset(director);
  berryPending = false;
  demoOn = true;
  demoReady = true;
  demoStartAt = now;
  demoNext = 0;
  syncStage(now);
  applyStance(now);
  statusDirty = true;
  ppLog().println("Demo: started");
}

// Every update: starts or stops the demo as asked, keeps the screen lit and plays the
// script's events that are due. They go to the stage only, never to the game.
static void demoTick(uint32_t now)
{
  const uint8_t want = demoWant;
  demoWant = 0;
  if (want == 1) {
    demoStart(now);
  } else if (want == 2) {
    if (demoOn) {
      demoStop(now, "stopped");
    } else {
      ppLog().println("Demo: not running");
    }
  }
  if (!demoOn) {
    return;
  }
  if (mode != MODE_STATUS || !ppRichArtOn()) {
    demoStop(now, "stopped (left the home screen)");
    return;
  }
  touchBacklight(now, 3000);
  while (demoOn && static_cast<uint32_t>(now - demoStartAt) >= ppDemoStepAt(demoNext).atMs) {
    const PpDemoStep& step = ppDemoStepAt(demoNext);
    ++demoNext;
    switch (step.event) {
      case PP_FEEDBACK_NONE: {
        demoStop(now, "done");
        break;
      }
      case PP_FEEDBACK_DISCONNECTED: {
        demoReady = false;
        directorEvent(step.event, false, now);
        syncStage(now);
        statusDirty = true;
        break;
      }
      case PP_FEEDBACK_READY: {
        demoReady = true;
        syncStage(now);
        statusDirty = true;
        break;
      }
      default: {
        directorEvent(step.event, step.berry, now);
        break;
      }
    }
  }
}

// Tall screen: every catch, flee and spin gets a small mark while the pet keeps walking.
// A full-body reaction (hearts, the "!" bubble) plays at most once per cooldown. A dark
// screen stays dark; the catches still count toward the reaction when it is next lit.
static void tallEvent(PpFeedbackEvent event, uint32_t now)
{
  if (ppRichArtOn()) {
    directorEvent(event, ppGachiLastGrant() == PP_GACHI_GRANT_BERRY, now);
    return;
  }
  if (marksVisible()) {
    switch (event) {
      case PP_FEEDBACK_CAUGHT: {
        ppStageMark(stage, PP_MARK_CATCH, now);
        break;
      }
      case PP_FEEDBACK_FLED: {
        ppStageMark(stage, PP_MARK_FLEE, now);
        break;
      }
      case PP_FEEDBACK_POKESTOP_SPUN: {
        if (ppGachiLastGrant() == PP_GACHI_GRANT_BERRY) {
          ppStageMark(stage, PP_MARK_SPIN, now);
        } else {
          // The pantry was full: nothing gained.
          ppStageMark(stage, PP_MARK_SPIN_HOLLOW, now);
          feedFlashOn = true;
          feedFlashUntil = now + kFeedFlashMs;
          statusDirty = true;
        }
        break;
      }
      case PP_FEEDBACK_SPIN_FAILED:
      case PP_FEEDBACK_STOP_PASSED: {
        // The stop gave nothing: turned down, or the bag is full.
        ppStageMark(stage, PP_MARK_SPIN_DOWN, now);
        break;
      }
      default: {
        break;
      }
    }
  }
  PpPetReaction reaction = ppReactGateOnEvent(reactGate, event, reactionCanPlay(now), now);
  if (reaction != PP_REACT_NONE) {
    playReaction(reaction, false, now);
  }
}

void ppDisplayOnEvent(PpFeedbackEvent event)
{
  // First, so a screen lit by the disconnect below already shows the pet asleep.
  goReady = ppStageGoReadyAfter(goReady, event);
  ppHomeConditionsOnEvent(homeConditions, event);
  bool linesChanged = true;
  switch (event) {
    case PP_FEEDBACK_CONNECTED: {
      connected = true;
      everConnected = true;
      lastEvent = "";
      lastEventWarns = false;
      break;
    }
    case PP_FEEDBACK_DISCONNECTED: {
      connected = false;
      if (everConnected) {
        // The state word says it; show the screen briefly, then go dark.
        lastEvent = "";
        lastEventWarns = false;
        if (started && mode == MODE_STATUS) {
          touchBacklight(millis(), kDisconnectedShowMs);
        }
      }
      break;
    }
    case PP_FEEDBACK_CAUGHT: {
      ++caught;
      lastEvent = "caught!";
      lastEventWarns = false;
      lastEventColor = kGood;
      break;
    }
    case PP_FEEDBACK_FLED: {
      ++fled;
      lastEvent = "fled";
      lastEventWarns = false;
      lastEventColor = kBad;
      break;
    }
    case PP_FEEDBACK_POKESTOP_SPUN: {
      ++spun;
      lastEvent = "spun";
      lastEventWarns = false;
      lastEventColor = PpColor::Cyan;
      break;
    }
    case PP_FEEDBACK_POKEMON_FULL: {
      lastEvent = "POKEMON FULL";
      // On the tall screen storage full and no balls are lasting conditions; a bag
      // full is only a guess there, so it is no warning.
      lastEventWarns = !tallScreen();
      lastEventColor = kAccent;
      break;
    }
    case PP_FEEDBACK_READY: {
      connected = true;
      everConnected = true;
      lastEvent = "ready!";
      lastEventWarns = false;
      lastEventColor = PpColor::Yellow;
      break;
    }
    case PP_FEEDBACK_BAG_FULL: {
      lastEvent = "BAG FULL";
      // On the tall screen storage full and no balls are lasting conditions; a bag
      // full is only a guess there, so it is no warning.
      lastEventWarns = !tallScreen();
      lastEventColor = PpColor::Cyan;
      break;
    }
    // The next two never light a dark screen; the text is there to check the
    // decode against the game when the screen is already lit.
    case PP_FEEDBACK_SPIN_FAILED: {
      lastEvent = "spin failed";
      lastEventWarns = false;
      lastEventColor = kDim;
      break;
    }
    case PP_FEEDBACK_STOP_PASSED: {
      lastEvent = "stop passed";
      lastEventWarns = false;
      lastEventColor = kDim;
      break;
    }
    case PP_FEEDBACK_BALLS_EMPTY: {
      lastEvent = "NO BALLS";
      // On the tall screen storage full and no balls are lasting conditions; a bag
      // full is only a guess there, so it is no warning.
      lastEventWarns = !tallScreen();
      lastEventColor = kBad;
      break;
    }
    case PP_FEEDBACK_POKEMON_NEARBY: {
      // No text and no count: only the pet notices it. With PokeGachi off it
      // does nothing, as before.
      if (!ppGachiEnabled()) {
        return;
      }
      linesChanged = false;
      break;
    }
    default: {
      return;
    }
  }
  if (linesChanged) {
    statusDirty = true;
  }
  // The pet's base state follows every event, on screen or not.
  syncStage(millis());
  if (demoOn) {
    // The demo owns the stage: what GO does meanwhile is counted above and not shown.
    return;
  }
  if (started && tallScreen() && ppGachiEnabled() && tallMarkEvent(event)) {
    tallEvent(event, millis());
    return;
  }
  if (started && tallScreen() && ppGachiEnabled() && ppRichArtOn() && event == PP_FEEDBACK_DISCONNECTED) {
    // The streak ends with the link, quietly.
    directorEvent(event, false, millis());
  }
  // The menu, a PokeGachi card or a battle is never drawn over: the counts
  // above are kept and the home screen shows them when it comes back. A pet
  // reaction for such a moment is dropped, never played later.
  if (!started || mode != MODE_STATUS) {
    return;
  }
  // Dark screen: catches, flees and spins only count. Tap a button to look.
  // With the Animations setting off nothing plays and only warnings light the
  // screen. With PokeGachi on the pet reacts instead of the old animations.
  const PpGachiState& st = ppGachiState();
  PpScreenContext ctx = {};
  ctx.backlightOn = backlightOn;
  ctx.animationsOn = ppSettings().animations;
  ctx.gachiOn = ppGachiEnabled();
  ctx.noDeviceAnims = PP_HAS_DEVICE_ANIMS == 0;
  // A pet whose arrival card is still to come is not on the stage yet: the
  // card is that catch's reaction.
  ctx.petOnStage = st.hasPet && !st.arrivalPending;
  ctx.berryRefused = event == PP_FEEDBACK_POKESTOP_SPUN && ppGachiLastGrant() != PP_GACHI_GRANT_BERRY;
  PpScreenAction action = ppEventScreenActionFor(event, ctx);
  uint32_t now = millis();
  switch (action.kind) {
    case PP_SCREEN_ANIM: {
      startAnim(action.anim, now);
      break;
    }
    case PP_SCREEN_PET_REACTION: {
      playReaction(action.reaction, action.lightScreen, now);
      break;
    }
    case PP_SCREEN_LIGHT_HOME: {
      if (!backlightOn) {
        touchBacklight(now);
      }
      break;
    }
    case PP_SCREEN_LIGHT_WARNING: {
      touchBacklight(now, kWarningShowMs);
      break;
    }
    default: {
      break;
    }
  }
}

void ppDisplayOnFactoryReset()
{
  if (!started) {
    return;
  }
  connected = false;
  everConnected = false;
  goReady = false;
  caught = 0;
  fled = 0;
  spun = 0;
  lastEvent = "RESET - pair in GO";
  lastEventWarns = true;
  lastEventColor = kAccent;
  statusDirty = true;
  holdFired = true;
  holdShown = false;
  holdActive = false;
  uint32_t now = millis();
  touchBacklight(now);
#if PP_HAS_DEVICE_ANIMS
  if (mode == MODE_STATUS) {
    startAnim(PP_ANIM_RESET, now);
  }
#endif
}

void ppDisplaySetSleepDeadline(bool armed, uint32_t atMs)
{
  if (armed != sleepArmed) {
    statusDirty = true;
  }
  sleepArmed = armed;
  sleepAt = atMs;
}

void ppDisplayShutdown()
{
  if (!started) {
    return;
  }
  PpScreen& s = ppScreen();
  s.fillScreenBlack();
  s.backlight(0);
  s.sleepPanel();
}

bool ppUiOwnsButtons()
{
  if (!started) {
    return false;
  }
  return mode == MODE_MENU || mode == MODE_GACHI || mode == MODE_MOMENT || buttonB.down || comboArmed ||
         waitForRelease;
}

bool ppDisplayDark()
{
  return !started || !backlightOn;
}

void ppDisplayApplyBacklight()
{
#if PP_HAS_BACKLIGHT_DIM
  // A dark screen takes the new level when it is next lit.
  if (started && backlightOn) {
    ppScreen().backlight(backlightLevel());
  }
#endif
}

#else

void ppDisplayBegin() {}
void ppDisplayUpdate() {}
bool ppDisplayDebugCommand(const char*)
{
  return false;
}
bool ppDisplayDemoAvailable()
{
  return false;
}
void ppDisplayOnEvent(PpFeedbackEvent) {}
void ppDisplayOnFactoryReset() {}
void ppDisplaySetSleepDeadline(bool, uint32_t) {}
void ppDisplayShutdown() {}
bool ppUiOwnsButtons()
{
  return false;
}
bool ppDisplayDark()
{
  return true;
}
void ppDisplayApplyBacklight() {}

#endif
