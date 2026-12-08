#pragma once
// Pure logic: the lasting conditions the tall home screen shows (Pokemon storage full,
// no balls) and the power-off countdown text. A condition is a state, not a message:
// it stays through every sleep and wake of the screen until the event that clears it.
// Kept in RAM only, so a reboot clears them.

#include <stddef.h>
#include <stdint.h>

#include "pp_feedback_logic.h"

enum PpHomeCondition : uint8_t { PP_COND_NONE, PP_COND_BOX_FULL, PP_COND_NO_BALLS };

struct PpHomeConditions {
  bool boxFull;    // set by the storage-full signal; cleared by the next catch or flee
  bool noBalls;    // set by the out-of-balls signal; cleared by the next catch
};

void ppHomeConditionsInit(PpHomeConditions& c);
// Applies a catcher event. True when what is shown changed.
bool ppHomeConditionsOnEvent(PpHomeConditions& c, PpFeedbackEvent event);
// The one to show: storage full before no balls (it is the certain signal).
PpHomeCondition ppHomeConditionShown(const PpHomeConditions& c);
// The red line for a condition: "BOX FULL", "NO BALLS", or "" for none.
const char* ppHomeConditionText(PpHomeCondition cond);
// "OFF IN 4:59": minutes, then seconds with two digits.
void ppHomeCountdownText(char* buf, size_t cap, uint32_t secondsLeft);
