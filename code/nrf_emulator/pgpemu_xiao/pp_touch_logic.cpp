#include "pp_touch_logic.h"

namespace {

int16_t absDiff(int16_t a, int16_t b)
{
  int32_t d = (int32_t)a - (int32_t)b;
  return (int16_t)(d < 0 ? -d : d);
}

}  // namespace

void ppTouchReset(PpTouchState& s)
{
  s.phase = 0;
  s.moved = false;
  s.downAt = 0;
  s.lastChangeAt = 0;
  s.x0 = s.y0 = s.x1 = s.y1 = 0;
}

bool ppTouchUpdate(PpTouchState& s, const PpTouchSample& sample, uint32_t now, PpTouchTap& tap)
{
  if (sample.down) {
    if (s.phase == 0) {
      s.phase = 1;
      s.moved = false;
      s.downAt = now;
      s.lastChangeAt = now;
      s.x0 = s.x1 = sample.x;
      s.y0 = s.y1 = sample.y;
    } else {
      s.x1 = sample.x;
      s.y1 = sample.y;
      if (absDiff(sample.x, s.x0) > PP_TOUCH_SLOP_PX || absDiff(sample.y, s.y0) > PP_TOUCH_SLOP_PX) {
        s.moved = true;
      }
    }
    return false;
  }
  if (s.phase == 0) {
    return false;
  }
  s.phase = 0;
  s.lastChangeAt = now;
  uint32_t held = now - s.downAt;
  if (s.moved || held < PP_TOUCH_DEBOUNCE_MS || held > PP_TOUCH_TAP_MAX_MS) {
    return false;
  }
  tap.x = s.x0;
  tap.y = s.y0;
  return true;
}

uint8_t ppTouchZoneAt(const PpTouchZone* zones, uint8_t n, int16_t x, int16_t y)
{
  if (zones == nullptr) {
    return 0;
  }
  for (uint8_t i = 0; i < n; ++i) {
    const PpTouchZone& z = zones[i];
    if (z.id != 0 && x >= z.x && y >= z.y && (int32_t)x < (int32_t)z.x + z.w &&
        (int32_t)y < (int32_t)z.y + z.h) {
      return z.id;
    }
  }
  return 0;
}

bool ppTouchSameZone(const PpTouchZone* zones, uint8_t n, int16_t x0, int16_t y0, int16_t x1, int16_t y1)
{
  uint8_t a = ppTouchZoneAt(zones, n, x0, y0);
  return a != 0 && a == ppTouchZoneAt(zones, n, x1, y1);
}

bool ppTouchMayAct(bool screenLit, bool litByButton)
{
  return screenLit && litByButton;
}
