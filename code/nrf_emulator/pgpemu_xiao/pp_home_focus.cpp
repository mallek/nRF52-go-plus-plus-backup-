#include "pp_home_focus.h"

namespace {

static const PpHomeCtl kOrder[3] = {PP_HOME_STAGE, PP_HOME_FEED, PP_HOME_FIGHT};

int8_t indexOf(PpHomeCtl ctl)
{
  for (int8_t i = 0; i < 3; ++i) {
    if (kOrder[i] == ctl) {
      return i;
    }
  }
  return -1;
}

}  // namespace

PpHomeLive ppHomeLive(bool hasPet, bool ready, uint8_t berries, uint8_t opponents)
{
  PpHomeLive live;
  live.stage = hasPet;
  live.feed = hasPet && !ready && berries > 0;
  live.fight = hasPet && opponents > 0;
  return live;
}

bool ppHomeIsLive(const PpHomeLive& live, PpHomeCtl ctl)
{
  switch (ctl) {
    case PP_HOME_STAGE: {
      return live.stage;
    }
    case PP_HOME_FEED: {
      return live.feed;
    }
    case PP_HOME_FIGHT: {
      return live.fight;
    }
    default: {
      return false;
    }
  }
}

uint8_t ppHomeLiveCount(const PpHomeLive& live)
{
  return static_cast<uint8_t>((live.stage ? 1 : 0) + (live.feed ? 1 : 0) + (live.fight ? 1 : 0));
}

PpHomeCtl ppHomeFocusStart(const PpHomeLive& live)
{
  for (PpHomeCtl ctl : kOrder) {
    if (ppHomeIsLive(live, ctl)) {
      return ctl;
    }
  }
  return PP_HOME_NONE;
}

PpHomeCtl ppHomeFocusNext(PpHomeCtl cur, const PpHomeLive& live)
{
  int8_t at = indexOf(cur);
  if (at < 0 || !ppHomeIsLive(live, cur)) {
    return ppHomeFocusStart(live);
  }
  for (int8_t step = 1; step <= 3; ++step) {
    PpHomeCtl next = kOrder[(at + step) % 3];
    if (ppHomeIsLive(live, next)) {
      return next;
    }
  }
  return cur;
}

PpHomeCtl ppHomeFocusKeep(PpHomeCtl cur, const PpHomeLive& live)
{
  if (ppHomeIsLive(live, cur)) {
    return cur;
  }
  return ppHomeFocusStart(live);
}

const char* ppHomeStageWord(bool ready, bool final)
{
  if (!ready) {
    return "PLAY";
  }
  return final ? "RETIRE" : "EVOLVE";
}

const char* ppHomeActionWord(PpHomeCtl ctl, bool ready, bool final)
{
  switch (ctl) {
    case PP_HOME_STAGE: {
      if (!ready) {
        return "play";
      }
      return final ? "retire" : "evolve";
    }
    case PP_HOME_FEED: {
      return "feed";
    }
    case PP_HOME_FIGHT: {
      return "fight";
    }
    default: {
      return "";
    }
  }
}

void ppHomePressReset(PpHomePress& p)
{
  p.tracking = false;
  p.spoiled = false;
  p.at = 0;
}

bool ppHomePressUpdate(PpHomePress& p, bool startEdge, bool aDown, bool bDown, uint32_t now)
{
  if (startEdge) {
    p.tracking = true;
    p.spoiled = bDown;
    p.at = now;
  }
  if (!p.tracking) {
    return false;
  }
  if (bDown || static_cast<uint32_t>(now - p.at) >= PP_HOME_PRESS_MAX_MS) {
    p.spoiled = true;
  }
  if (aDown) {
    return false;
  }
  p.tracking = false;
  return !p.spoiled;
}
