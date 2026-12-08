#include "pp_home_condition.h"

#include <stdio.h>

void ppHomeConditionsInit(PpHomeConditions& c)
{
  c.boxFull = false;
  c.noBalls = false;
}

bool ppHomeConditionsOnEvent(PpHomeConditions& c, PpFeedbackEvent event)
{
  PpHomeCondition before = ppHomeConditionShown(c);
  switch (event) {
    case PP_FEEDBACK_POKEMON_FULL: {
      c.boxFull = true;
      break;
    }
    case PP_FEEDBACK_BALLS_EMPTY: {
      c.noBalls = true;
      break;
    }
    case PP_FEEDBACK_CAUGHT: {
      c.boxFull = false;
      c.noBalls = false;
      break;
    }
    case PP_FEEDBACK_FLED: {
      c.boxFull = false;
      break;
    }
    default: {
      break;
    }
  }
  return ppHomeConditionShown(c) != before;
}

PpHomeCondition ppHomeConditionShown(const PpHomeConditions& c)
{
  if (c.boxFull) {
    return PP_COND_BOX_FULL;
  }
  if (c.noBalls) {
    return PP_COND_NO_BALLS;
  }
  return PP_COND_NONE;
}

const char* ppHomeConditionText(PpHomeCondition cond)
{
  switch (cond) {
    case PP_COND_BOX_FULL: {
      return "BOX FULL";
    }
    case PP_COND_NO_BALLS: {
      return "NO BALLS";
    }
    default: {
      return "";
    }
  }
}

void ppHomeCountdownText(char* buf, size_t cap, uint32_t secondsLeft)
{
  if (cap == 0) {
    return;
  }
  snprintf(buf, cap, "OFF IN %u:%02u", static_cast<unsigned>(secondsLeft / 60), static_cast<unsigned>(secondsLeft % 60));
}
