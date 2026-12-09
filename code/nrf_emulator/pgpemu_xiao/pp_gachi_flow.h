#pragma once

#include "pp_creature_id.h"
#include <stdint.h>

#include "pp_gachi_battle.h"
#include "pp_gachi_tuning.h"

// PokeGachi screen flow for cards and battles. Pure logic: no Arduino, no
// allocation. The caller feeds this loop's button edges and draws on REDRAW.
// One call returns at most one event, and the call that closes a card or
// ends a battle consumes the press that came with it.

enum PpGachiScreen : uint8_t { PP_GSCREEN_NONE, PP_GSCREEN_CARD, PP_GSCREEN_BATTLE, PP_GSCREEN_CONFIRM };

// How a tall screen (the 1.47) draws a card. PLAIN is the CLUE's card: the sprite and
// line1, line2. STAGE keeps the header and the stage (grey frame, a caption under the
// scene) and puts the card's text below it. FIGHT is the battle's black screen with the
// pet alone in the middle (match won or lost).
enum PpGachiCardLook : uint8_t { PP_CARD_LOOK_PLAIN, PP_CARD_LOOK_STAGE, PP_CARD_LOOK_FIGHT };
enum PpGachiCardTrack : uint8_t { PP_CARD_TRACK_NONE, PP_CARD_TRACK_FOOD, PP_CARD_TRACK_JOY, PP_CARD_TRACK_XP };

// The tall card's text. Strings must outlive the card (static strings or the caller's
// buffers); nullptr leaves a line out.
struct PpGachiTallCard {
  uint8_t look;            // a PpGachiCardLook
  uint8_t stageCard;       // a PpStageCard: what the pet does on the stage meanwhile
  const char* caption;     // under the scene
  const char* headline;
  uint8_t headlineSize;    // 3, or 2 for a long one
  uint16_t headlineColor;
  uint8_t track;           // a PpGachiCardTrack
  uint8_t trackPips;       // filled pips, 0..5
  bool trackNew;           // the last filled pip was earned on this card: drawn orange
  bool trackReady;         // the word READY instead of the pips
  const char* detail1;
  uint16_t detail1Color;
  const char* detail2;
  const char* hint;        // "A:ok", "A:skip"
  PpCreatureId opponentDex;     // FIGHT: the opponent's name at the top
  uint8_t myWins, theirWins;
  uint8_t fightMark;       // FIGHT: 0 none, 1 hearts (won), 2 stars (lost)
};

struct PpGachiCard {
  PpCreatureId dex;     // 0 = no sprite
  bool shiny;
  bool emptyBall;       // with dex 0: draw the empty ball (the no-pet card)
  const char* line1;    // never nullptr once shown
  const char* line2;
  bool isArrival;       // the caller acknowledges the arrival when this card closes
  uint8_t spriteAnim;   // a PpStageAnim value; the card's sprite plays it (Idle when 0)
  bool berry;           // draw a berry beside the sprite (the feed card)
  PpGachiTallCard tall;  // a tall screen's card; look PLAIN (all zero) on the CLUE
};

struct PpGachiFlow {
  PpGachiScreen screen;
  PpGachiCard card;
  uint32_t cardUntil;
  PpGachiBattle battle;
  bool roundShowing;    // a thrown round is on screen
  uint32_t roundUntil;
  bool roundSkips;      // A ends the shown round early (the tall screen); else presses wait it out
  uint8_t confirmCursor;   // CONFIRM: 0 = keep (the safe choice, first), 1 = go ahead
  bool confirmYes;         // CONFIRM_DONE: the player chose to go ahead
};

enum PpGachiFlowEvent : uint8_t {
  PP_GFLOW_NOTHING,
  PP_GFLOW_REDRAW,
  PP_GFLOW_CARD_DONE,     // flow.card still holds the card that closed
  PP_GFLOW_BATTLE_DONE,   // flow.battle.won holds the result
  PP_GFLOW_CONFIRM_DONE   // flow.confirmYes holds the choice
};

void ppGachiFlowReset(PpGachiFlow& flow);
void ppGachiFlowShowCard(PpGachiFlow& flow, const PpGachiCard& card, uint32_t now);
void ppGachiFlowStartBattle(PpGachiFlow& flow, PpCreatureId opponentDex);
// A yes / no question (retire the pet). The cursor starts on the safe choice; B moves
// it, A chooses. It never closes by itself.
void ppGachiFlowShowConfirm(PpGachiFlow& flow);
// nextEdge and selectEdge are this loop's button press edges. theirPick is read only when a throw happens.
PpGachiFlowEvent ppGachiFlowUpdate(PpGachiFlow& flow, bool nextEdge, bool selectEdge, PpGachiPick theirPick, uint32_t now);
void ppGachiFlowAbandon(PpGachiFlow& flow);   // back to NONE with no result
