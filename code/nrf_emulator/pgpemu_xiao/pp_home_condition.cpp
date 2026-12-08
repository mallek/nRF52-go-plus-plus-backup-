#include "pp_home_condition.h"

#include <stdio.h>
#include <string.h>

void ppHomeConditionsInit(PpHomeConditions& c)
{
  c.boxFull = false;
  c.noBalls = false;
  c.spinDowns = 0;
  c.bagFull = false;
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
    case PP_FEEDBACK_SPIN_FAILED:
    case PP_FEEDBACK_STOP_PASSED: {
      if (c.spinDowns < PP_BAG_FULL_SPIN_DOWNS) {
        ++c.spinDowns;
      }
      if (c.spinDowns >= PP_BAG_FULL_SPIN_DOWNS) {
        c.bagFull = true;
      }
      break;
    }
    case PP_FEEDBACK_POKESTOP_SPUN: {
      c.spinDowns = 0;
      c.bagFull = false;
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
  if (c.bagFull) {
    return PP_COND_BAG_FULL;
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
    case PP_COND_BAG_FULL: {
      return "BAG FULL?";
    }
    default: {
      return "";
    }
  }
}

const char* ppStatusEventText(const char* lastEvent, bool phoneLost)
{
  struct Word {
    const char* from;
    const char* to;
  };
  static const Word kWords[] = {
      {"caught!", "CAUGHT ONE"},
      {"fled", "ONE FLED"},
      {"spun", "SPUN A STOP"},
      {"ready!", "READY"},
      {"spin failed", "NO SPIN"},
      {"stop passed", "NO SPIN"},
      {"POKEMON FULL", "BOX FULL"},
      {"BAG FULL", "BAG FULL?"},
      {"RESET - pair in GO", "PAIR IN GO"},
  };
  if (lastEvent == nullptr || lastEvent[0] == '\0') {
    return phoneLost ? "PHONE LOST" : "";
  }
  for (const Word& w : kWords) {
    if (strcmp(lastEvent, w.from) == 0) {
      return w.to;
    }
  }
  return lastEvent;
}

void ppHomeCountdownText(char* buf, size_t cap, uint32_t secondsLeft)
{
  if (cap == 0) {
    return;
  }
  snprintf(buf, cap, "OFF IN %u:%02u", static_cast<unsigned>(secondsLeft / 60), static_cast<unsigned>(secondsLeft % 60));
}
