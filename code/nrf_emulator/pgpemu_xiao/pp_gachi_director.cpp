#include "pp_gachi_director.h"

namespace {

PpCue noCue()
{
  PpCue c;
  c.beat = PP_TS_COUNT;
  c.beat2 = PP_TS_COUNT;
  c.bubble = false;
  c.catchMark = false;
  c.catchCount = 0;
  c.fleeMark = false;
  c.disk = false;
  c.berry = false;
  return c;
}

uint8_t stepFor(uint8_t level)
{
  return static_cast<uint8_t>(PP_TS_STEP1 + (level - 1));
}

bool gapOver(bool happened, uint32_t at, uint32_t now, uint32_t gap)
{
  return !happened || static_cast<uint32_t>(now - at) >= gap;
}

}  // namespace

void ppDirectorInit(PpDirector& d)
{
  ppStreakInit(d.streak);
  d.shownLevel = 0;
  d.alerted = false;
  d.alertAt = 0;
  d.spinReacted = false;
  d.spinAt = 0;
}

void ppDirectorReset(PpDirector& d)
{
  ppDirectorInit(d);
}

PpCue ppDirectorOnEvent(PpDirector& d, PpFeedbackEvent event, bool berryGranted, bool visible, uint8_t stanceFlags,
                        uint32_t now)
{
  PpCue cue = noCue();
  const bool calm = d.streak.count == 0;
  uint16_t ended = 0;
  const PpStreakEnd end = ppStreakOnEvent(d.streak, event, now, ended);
  switch (event) {
    case PP_FEEDBACK_CAUGHT: {
      cue.catchMark = true;
      cue.catchCount = d.streak.count > PP_DIRECTOR_COUNT_MAX ? PP_DIRECTOR_COUNT_MAX
                                                              : static_cast<uint8_t>(d.streak.count);
      if (end == PP_STREAK_COOLED) {
        // The old streak went quiet unseen: this is the first of a new one.
        d.shownLevel = 0;
      }
      const uint8_t level = ppStreakLevel(d.streak.count);
      if (visible) {
        if (level > d.shownLevel) {
          cue.beat = stepFor(level);
          d.shownLevel = level;
        } else if (ppStreakExtraHop(d.streak.count)) {
          cue.beat = PP_TS_EXTRA;
        }
      }
      break;
    }
    case PP_FEEDBACK_FLED: {
      cue.fleeMark = true;
      if (end == PP_STREAK_BROKEN) {
        if (visible) {
          if (ended >= 7) {
            cue.beat = PP_TS_BROKEN_FAINT;
          } else if (ppStreakLevel(ended) >= 3) {
            cue.beat = PP_TS_BROKEN_BIG;
          } else {
            cue.beat = PP_TS_BROKEN_SMALL;
          }
        }
        d.shownLevel = 0;
      }
      break;
    }
    case PP_FEEDBACK_POKEMON_NEARBY: {
      if (calm && visible && (stanceFlags & PP_TF_NO_ALERT) == 0 &&
          gapOver(d.alerted, d.alertAt, now, PP_DIRECTOR_ALERT_GAP_MS)) {
        cue.bubble = true;
        d.alerted = true;
        d.alertAt = now;
      }
      break;
    }
    case PP_FEEDBACK_POKESTOP_SPUN: {
      cue.disk = true;
      cue.berry = berryGranted;
      if (calm && visible && (stanceFlags & PP_TF_NO_SPIN) == 0 &&
          gapOver(d.spinReacted, d.spinAt, now, PP_DIRECTOR_SPIN_GAP_MS)) {
        cue.beat = PP_TS_SPIN_LOOK;
        cue.beat2 = berryGranted ? PP_TS_SPIN_GOT : PP_TS_SPIN_FULL;
        d.spinReacted = true;
        d.spinAt = now;
      }
      break;
    }
    case PP_FEEDBACK_DISCONNECTED: {
      d.shownLevel = 0;
      break;
    }
    default: {
      break;
    }
  }
  return cue;
}

PpCue ppDirectorTick(PpDirector& d, bool visible, uint32_t now)
{
  PpCue cue = noCue();
  uint16_t ended = 0;
  if (ppStreakTick(d.streak, now, ended) == PP_STREAK_COOLED) {
    if (visible && d.shownLevel > 0) {
      cue.beat = PP_TS_COOLED;
    }
    d.shownLevel = 0;
    return cue;
  }
  const uint8_t level = ppStreakLevel(d.streak.count);
  if (visible && level > d.shownLevel) {
    // It could not show the steps as they came: the newest one, once.
    cue.beat = stepFor(level);
    d.shownLevel = level;
  }
  // A gap that is over is forgotten, so the clock's wrap can never bring it back.
  if (d.alerted && static_cast<uint32_t>(now - d.alertAt) >= PP_DIRECTOR_ALERT_GAP_MS) {
    d.alerted = false;
  }
  if (d.spinReacted && static_cast<uint32_t>(now - d.spinAt) >= PP_DIRECTOR_SPIN_GAP_MS) {
    d.spinReacted = false;
  }
  return cue;
}

PpTrackState ppDirectorStance(const PpDirector& d)
{
  return static_cast<PpTrackState>(PP_TS_CALM + (d.shownLevel > 4 ? 4 : d.shownLevel));
}
