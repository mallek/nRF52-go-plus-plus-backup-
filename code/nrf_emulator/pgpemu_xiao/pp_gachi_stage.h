#pragma once
// Pure state machine for the pet stage on the CLUE: what the pet is doing at a given time.
// No drawing, no clock, no allocation. The caller passes `now` in milliseconds.

#include <stdint.h>

#include "pp_anim_logic.h"
#include "pp_stage_marks.h"

// SIGN: the pet waits by a signpost that says what GO needs (storage full, no balls).
enum PpStageBase : uint8_t { PP_STAGE_EMPTY, PP_STAGE_IDLE, PP_STAGE_ASLEEP, PP_STAGE_SIGN };
enum PpStageSign : uint8_t { PP_SIGN_NONE, PP_SIGN_BOX_FULL, PP_SIGN_NO_BALLS, PP_SIGN_BAG_FULL };
enum PpStageAnim : uint8_t { PP_SANIM_IDLE, PP_SANIM_HOP, PP_SANIM_SLEEP, PP_SANIM_EAT, PP_SANIM_WALK, PP_SANIM_COUNT };
// What an animation means. Rich art (the tall screen, read from the art store) holds a
// pool of animations for each role and the stage asks for a role, not a name. A pet
// without rich art has no role timings: the five PpStageAnim slots are used, as before.
enum PpAnimRole : uint8_t {
  PP_ROLE_IDLE,     // standing; all eight facings
  PP_ROLE_WALK,     // moving to a new spot; all eight facings
  PP_ROLE_JUMP,     // a hop on its own
  PP_ROLE_FIDGET,   // between idles, for life
  PP_ROLE_PLAY,     // the play chase, once the toy is caught
  PP_ROLE_HAPPY,    // a win, fed, the catcher is ready
  PP_ROLE_ALERT,    // a Pokemon is nearby
  PP_ROLE_SAD,      // kept in the art; nothing asks for it yet
  PP_ROLE_FAINT,    // a lost match
  PP_ROLE_EAT,
  PP_ROLE_REFUSE,   // fed or played with while full
  PP_ROLE_SLEEP,
  PP_ROLE_WAKE,
  PP_ROLE_WAIT,     // stopped by a sign
  PP_ROLE_EVOLVE,   // kept in the art; nothing asks for it yet
  // The catch streak's ladder. Exact lists: nothing drawn from behind.
  PP_ROLE_CHEER,    // a small yes
  PP_ROLE_SHOWOFF,  // showing off
  PP_ROLE_BIG,      // the big one
  PP_ROLE_SAD_BIG,  // a long sad, for a long streak lost
  PP_ROLE_COUNT,
  PP_ROLE_NONE = 0xFF
};
// Facings of rich art, in the art's own order: 0 toward the viewer, then turning to the
// pet's left (the viewer's right): 2 faces right, 4 faces away, 6 faces left.
static constexpr uint8_t PP_FACING_FRONT = 0;
static constexpr uint8_t PP_FACING_RIGHT = 2;
static constexpr uint8_t PP_FACING_LEFT = 6;
static constexpr uint8_t PP_FACING_COUNT = 8;

enum PpStageScene : uint8_t {
  PP_SCENE_MEADOW, PP_SCENE_BEACH, PP_SCENE_FOREST, PP_SCENE_CAMP_NIGHT,   // the four play scenes
  PP_SCENE_MEADOW_NIGHT,                                                  // home while not connected
  PP_SCENE_COUNT
};
static constexpr uint8_t PP_SCENE_PLAY_COUNT = 4;
enum PpStageSymbol : uint8_t {
  PP_SYM_NONE, PP_SYM_HEARTS, PP_SYM_STARS, PP_SYM_BERRY, PP_SYM_BERRY_BOUNCE, PP_SYM_ALERT, PP_SYM_ZZZ, PP_SYM_BUBBLE,
  PP_SYM_BERRY_HELD,   // tall feed card: a berry at the pet's mouth
  PP_SYM_SPARKLES      // tall evolved card: three still sparkles
};
// CARD: the pet's pose while a result card shows under the stage (tall screen). It
// lasts until the card closes (ppStageCancel); it is never "done" by itself.
enum PpStageMoment : uint8_t { PP_MOMENT_NONE, PP_MOMENT_PLAY, PP_MOMENT_EVOLVE, PP_MOMENT_CARD };
// What the pet does on the stage while a card shows.
enum PpStageCard : uint8_t {
  PP_SCARD_NONE,     // no stage card
  PP_SCARD_STILL,    // centred, idle
  PP_SCARD_EAT,      // centred, eating, a berry held at its mouth
  PP_SCARD_REFUSE,   // centred, a side wiggle, then idle
  PP_SCARD_ARRIVE,   // walks in from the left edge to the centre
  PP_SCARD_RETIRE,   // walks off to the right and stops at the edge
  PP_SCARD_EVOLVED   // centred, idle, with sparkles
};
// The tall screen's places (pp_gachi_locations.h). NONE: the CLUE's scenes are drawn.
static constexpr uint8_t PP_STAGE_NO_LOCATION = 0xFF;
// What the pet chases during play. One per play scene for now; more can be added and cycled.
enum PpStageProp : uint8_t { PP_PROP_BUTTERFLY, PP_PROP_BALL, PP_PROP_LEAF, PP_PROP_FIREFLY, PP_PROP_COUNT };

static constexpr uint32_t PP_STAGE_PLAY_MS = 5000;
static constexpr uint32_t PP_STAGE_EVOLVE_MS = 2500;
// The tall evolve: a charge with rising dots, then the silhouette swapping between the
// old and new form, faster each time, ending on the new one, then a short hold.
static constexpr uint32_t PP_STAGE_EVOLVE_CHARGE_MS = 2000;
static constexpr uint32_t PP_STAGE_TALL_EVOLVE_MS = 3600;
static constexpr uint8_t PP_STAGE_NO_DOTS = 0xFF;
// The tall play card names the new place this long before it names the chase.
static constexpr uint32_t PP_STAGE_PLAY_INTRO_MS = 1000;
// The location name pill shows this long after a wake or a play.
static constexpr uint32_t PP_STAGE_PILL_MS = 2000;
// A card's walk (arrive, retire) takes this long.
static constexpr uint32_t PP_STAGE_CARD_WALK_MS = 1200;
static constexpr int16_t PP_STAGE_WALK_SPAN = 60;   // how far left and right of centre the walk goes, on a 240 wide stage

struct PpAnimTiming { uint8_t frames; const uint16_t* ms; };   // frames == 0: this pet has no such animation
// role: the animation now chosen for each role of a pet with rich art (frames 0: none,
// use the slot). The caller may change a role's entry only while the last pose did not
// show that role.
struct PpStageTimings { PpAnimTiming anim[PP_SANIM_COUNT]; PpAnimTiming role[PP_ROLE_COUNT]; };

struct PpStagePose {
  PpStageScene scene;
  bool emptyBall;       // draw the empty ball, no pet
  bool oldForm;         // evolve flicker: draw the form the pet is leaving
  PpStageAnim anim;     // already resolved: never an animation with 0 frames unless Idle itself has none
  uint8_t frame;
  // Rich art: when role is not PP_ROLE_NONE, `frame` counts in that role's animation and
  // `anim` is what to draw if the rich animation cannot be had (its frame taken modulo).
  uint8_t role;         // a PpAnimRole
  uint8_t facing;       // a PP_FACING_ value; mirror turns right into left
  int16_t dx, dy;       // offset from the centre of the ground line, 240-wide units; dy negative is up
  bool mirror;          // drawn facing the other way
  bool tipped;          // lying on its side (Flop)
  PpStageSymbol symbol;
  uint16_t symbolProgress;   // 0..1000 through the symbol's own animation
  bool prop;            // play: something to chase is on the stage
  uint8_t propKind;     // a PpStageProp
  int16_t propX, propY; // where it is, same units and origin as dx, dy
  uint8_t sign;          // a PpStageSign: the signpost the pet stands by
  PpMarkView marks[PP_MARK_KINDS];   // the small event marks; each is anchored where it spawned
  // Tall screen only; the CLUE leaves location at PP_STAGE_NO_LOCATION and draws `scene`.
  uint8_t location;     // the place drawn instead of `scene`
  bool night;           // the place's night palette (asleep: GO not ready)
  bool pill;            // the place's name pill is up
  bool silhouette;      // evolve: the pet drawn in one colour (oldForm picks the form)
  uint8_t dots;         // evolve charge: the rising dots' step, PP_STAGE_NO_DOTS when none
};

struct PpStage {
  PpStageBase base;
  uint32_t baseAt;
  bool animationsOn;
  PpPetReaction reaction;
  uint32_t reactionAt;
  PpStageMoment moment;
  uint32_t momentAt;
  PpStageScene momentScene;
  PpStageScene homeScene;   // where the pet lives when idle; one of the four play scenes
  uint8_t sign;             // a PpStageSign: what the SIGN base's signpost shows
  PpMarks marks;            // small event marks (the tall screen adds them)
  uint8_t homeLocation;     // tall: where the pet lives; PP_STAGE_NO_LOCATION on the CLUE
  uint8_t momentLocation;   // tall: where the play moment happens
  uint8_t card;             // a PpStageCard, while moment is CARD
  bool longEvolve;          // the evolve moment is the tall one
  bool pillOn;
  uint32_t pillAt;
  bool hasLast;
  PpStagePose last;
  // Idle wander: the pet stands, bobs and walks to new spots. One segment at a time.
  uint32_t rng;          // never 0
  uint8_t wanderKind;
  uint32_t wanderAt;
  uint32_t wanderDur;
  int16_t wanderFromX, wanderToX;
  uint8_t wanderFacing;  // rich art: where the pet looks while it stands
  uint8_t wanderLast;    // rich art: the beat before this one
  // Rich art: the stance between events, and a role played once on top of it.
  uint8_t stanceRole;    // a PpAnimRole
  bool stanceStroll;
  uint8_t playRole;      // PP_ROLE_NONE: nothing playing
  uint8_t playTimes;
  bool playStarted;      // the first pose after the call starts it (it needs the timings)
  uint32_t playAt;
  uint32_t playDur;
  uint8_t pendRole;      // waiting for the one playing; PP_ROLE_NONE: none
  uint8_t pendTimes;
};

void ppStageInit(PpStage& st, uint32_t now);                    // EMPTY, animations on, nothing playing
void ppStageSetBase(PpStage& st, PpStageBase base, uint32_t now);   // no-op when unchanged; a change drops any reaction
void ppStageSetAnimations(PpStage& st, bool on);                // turning off drops any reaction and moment
void ppStageReact(PpStage& st, PpPetReaction reaction, uint32_t now);
// A sleeping pet wakes for a moment (the WAKE hop) and the base stays ASLEEP, so it dozes
// off again when the hop ends. Does nothing unless the pet is asleep.
void ppStageWakeBrief(PpStage& st, uint32_t now);
// What the SIGN base's signpost shows. Kept while the base changes.
void ppStageSetSign(PpStage& st, PpStageSign sign);
// A small event mark beside the pet, which keeps doing what it was doing. Anchored where
// the pet stands now. Ignored with no pet. Shown only at home: not asleep, not in a moment.
void ppStageMark(PpStage& st, PpMarkKind kind, uint32_t now);
// The same, with the pill's count given (the catch streak).
void ppStageMarkCount(PpStage& st, PpMarkKind kind, uint8_t count, uint32_t now);
void ppStageStartPlay(PpStage& st, PpStageScene scene, uint32_t now);
void ppStageStartEvolve(PpStage& st, uint32_t now);
// Rich art only. What the pet does between events: it loops `role` (the plain stand when
// it has no such animation), and strolls or stays where it is. After Init: PP_ROLE_IDLE,
// strolling. A change starts the idle beat again from a short stand; the same stance
// again changes nothing.
void ppStageSetStance(PpStage& st, PpAnimRole role, bool stroll, uint32_t now);
// Rich art only. Plays `role`'s animation `times` times where the pet stands (0 counts as
// once), then goes back to the stance. If one is already playing this one waits for it,
// and only the newest waiting one is kept. Ignored unless the base is IDLE with
// animations on and no moment; dropped when the pet has no animation for the role.
void ppStagePlayRole(PpStage& st, PpAnimRole role, uint8_t times, uint32_t now);
// The screen has just been lit: an idle pet sets off on a walk, so a short glance sees it move.
void ppStageNudge(PpStage& st, uint32_t now);
PpStageProp ppStagePropFor(PpStageScene scene);
// Sets where the pet lives when idle. Only the four play scenes are accepted.
void ppStageSetHomeScene(PpStage& st, PpStageScene scene);
// Tall screen: the place the pet lives in (a PpLocation). Once set, the pose carries a
// location (and night while asleep) and the evolve is the tall one.
void ppStageSetHomeLocation(PpStage& st, uint8_t location);
// Tall screen: play in `location` (the pet's new home; the caller sets it too).
void ppStageStartPlayAt(PpStage& st, uint8_t location, uint32_t now);
// Tall screen: the pet's pose under a result card, until ppStageCancel. Shown with
// Animations off too, as a still. PP_SCARD_NONE cancels.
void ppStageShowCard(PpStage& st, PpStageCard card, uint32_t now);
// Tall screen: the location's name pill for PP_STAGE_PILL_MS from now (home only).
void ppStageShowPill(PpStage& st, uint32_t now);
// Another place than `current`, picked from `count` by a mixed seed (the display passes
// micros()). A pure function. `current` out of range: any of the `count`.
uint8_t ppStageNextLocation(uint8_t current, uint8_t count, uint32_t seed);
void ppStageCancel(PpStage& st);                                // drops the reaction and the moment
// Drops a role being played once and one waiting (ppStagePlayRole), nothing else.
void ppStageDropPlay(PpStage& st);
uint32_t ppStageReactionMs(PpPetReaction reaction);             // lengths from Global Constraints; NONE is 0
bool ppStageBusy(const PpStage& st, uint32_t now);              // a reaction or moment is still playing
bool ppStageMomentDone(const PpStage& st, uint32_t now);        // a moment was started and its time has passed
// The pose at `now`. Returns true when it differs from the pose returned by the previous call
// (always true on the first call after Init, SetBase, SetAnimations, React, Start or Cancel).
bool ppStagePose(PpStage& st, const PpStageTimings& timings, uint32_t now, PpStagePose& out);

// The frame of a looping animation `elapsed` ms after it began (a card's sprite uses it).
// 0 when the animation has no frames or no usable times.
uint8_t ppStageLoopFrame(const PpAnimTiming& t, uint32_t elapsed);
// One of the four play scenes for a seed (the display passes micros()). The seed is mixed,
// so nearby seeds spread over all four. A pure function: never the game's random state.
PpStageScene ppStagePlayScene(uint32_t seed);

// The base state the catcher calls for: EMPTY with no pet, ASLEEP while GO is not ready,
// SIGN while a condition waits on the player (atSign), else IDLE.
PpStageBase ppStageBaseFor(bool hasPet, bool goReady, bool atSign = false);
// Whether GO is ready after an event: READY sets it, DISCONNECTED clears it, anything else
// (the raw CONNECTED too) leaves it as it was.
bool ppStageGoReadyAfter(bool goReady, PpFeedbackEvent event);
