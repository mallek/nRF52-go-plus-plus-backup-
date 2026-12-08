#include "pp_gachi_streak.h"

void ppStreakInit(PpStreak& s)
{
  s.count = 0;
  s.lastCatchAt = 0;
}

PpStreakEnd ppStreakOnEvent(PpStreak& s, PpFeedbackEvent event, uint32_t now, uint16_t& ended)
{
  switch (event) {
    case PP_FEEDBACK_CAUGHT: {
      // The quiet time is checked here too, so the rule holds when nothing ticked.
      const bool cooled = s.count > 0 && static_cast<uint32_t>(now - s.lastCatchAt) >= PP_STREAK_COOL_MS;
      if (cooled) {
        ended = s.count;
        s.count = 0;
      }
      if (s.count < 0xFFFFu) {
        ++s.count;
      }
      s.lastCatchAt = now;
      if (cooled) {
        return PP_STREAK_COOLED;
      }
      break;
    }
    case PP_FEEDBACK_FLED: {
      if (s.count > 0) {
        ended = s.count;
        s.count = 0;
        return PP_STREAK_BROKEN;
      }
      break;
    }
    case PP_FEEDBACK_DISCONNECTED: {
      s.count = 0;
      break;
    }
    default: {
      break;
    }
  }
  return PP_STREAK_ON;
}

PpStreakEnd ppStreakTick(PpStreak& s, uint32_t now, uint16_t& ended)
{
  if (s.count > 0 && static_cast<uint32_t>(now - s.lastCatchAt) >= PP_STREAK_COOL_MS) {
    ended = s.count;
    s.count = 0;
    return PP_STREAK_COOLED;
  }
  return PP_STREAK_ON;
}

uint8_t ppStreakLevel(uint16_t count)
{
  if (count == 0) {
    return 0;
  }
  if (count == 1) {
    return 1;
  }
  if (count <= 3) {
    return 2;
  }
  if (count <= 6) {
    return 3;
  }
  return 4;
}

bool ppStreakExtraHop(uint16_t count)
{
  return count >= 12 && (count - 12) % 5 == 0;
}
