#include "pp_demo_script.h"

namespace {

const PpDemoStep kSteps[] = {
  // A stroll, then something is near.
  {3000, PP_FEEDBACK_POKEMON_NEARBY, false},
  // Eight catches in a row, with a stop spun on the way.
  {5500, PP_FEEDBACK_CAUGHT, false},
  {8000, PP_FEEDBACK_CAUGHT, false},
  {10500, PP_FEEDBACK_CAUGHT, false},
  {13000, PP_FEEDBACK_CAUGHT, false},
  {15500, PP_FEEDBACK_CAUGHT, false},
  {16700, PP_FEEDBACK_POKESTOP_SPUN, true},
  {18000, PP_FEEDBACK_CAUGHT, false},
  {20500, PP_FEEDBACK_CAUGHT, false},
  {23000, PP_FEEDBACK_CAUGHT, false},
  // One gets away.
  {26000, PP_FEEDBACK_FLED, false},
  // Calm again: a stop, something near, and a new streak begins.
  {33000, PP_FEEDBACK_POKESTOP_SPUN, true},
  {40000, PP_FEEDBACK_POKEMON_NEARBY, false},
  {43000, PP_FEEDBACK_CAUGHT, false},
  {45500, PP_FEEDBACK_CAUGHT, false},
  // The phone goes away and comes back.
  {60000, PP_FEEDBACK_DISCONNECTED, false},
  {66000, PP_FEEDBACK_READY, false},
  {75000, PP_FEEDBACK_NONE, false},
};

constexpr uint16_t kCount = sizeof(kSteps) / sizeof(kSteps[0]);

}  // namespace

uint16_t ppDemoStepCount()
{
  return kCount;
}

const PpDemoStep& ppDemoStepAt(uint16_t i)
{
  return kSteps[i < kCount ? i : kCount - 1];
}
