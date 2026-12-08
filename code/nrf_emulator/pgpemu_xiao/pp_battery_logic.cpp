#include "pp_battery_logic.h"

uint16_t ppBatterySmooth(uint16_t prevMv, uint16_t newMv)
{
  if (prevMv == 0) {
    return newMv;
  }
  return static_cast<uint16_t>((prevMv * 3u + newMv) / 4u);
}

uint8_t ppBatteryStablePercent(uint8_t shown, uint8_t measured, bool first)
{
  if (first || measured == 0 || measured == 100) {
    return measured;
  }
  int diff = static_cast<int>(measured) - static_cast<int>(shown);
  if (diff >= 2 || diff <= -2) {
    return measured;
  }
  return shown;
}

uint8_t ppBatteryFillSegments(uint8_t percent)
{
  if (percent < 10) {
    return 0;
  }
  if (percent < 30) {
    return 1;
  }
  if (percent < 55) {
    return 2;
  }
  if (percent < 80) {
    return 3;
  }
  return 4;
}
