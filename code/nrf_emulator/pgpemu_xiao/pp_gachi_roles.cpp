#include "pp_gachi_roles.h"

#include <string.h>

namespace {

constexpr uint32_t bit(PpAnimRole r)
{
  return 1u << r;
}

constexpr uint32_t IDLE = bit(PP_ROLE_IDLE), WALK = bit(PP_ROLE_WALK), JUMP = bit(PP_ROLE_JUMP),
                   FIDGET = bit(PP_ROLE_FIDGET), PLAY = bit(PP_ROLE_PLAY), HAPPY = bit(PP_ROLE_HAPPY),
                   ALERT = bit(PP_ROLE_ALERT), SAD = bit(PP_ROLE_SAD), FAINT = bit(PP_ROLE_FAINT),
                   EAT = bit(PP_ROLE_EAT), REFUSE = bit(PP_ROLE_REFUSE), SLEEP = bit(PP_ROLE_SLEEP),
                   WAKE = bit(PP_ROLE_WAKE), WAIT = bit(PP_ROLE_WAIT), EVOLVE = bit(PP_ROLE_EVOLVE),
                   CHEER = bit(PP_ROLE_CHEER), SHOWOFF = bit(PP_ROLE_SHOWOFF), BIG = bit(PP_ROLE_BIG),
                   SAD_BIG = bit(PP_ROLE_SAD_BIG);
constexpr uint8_t KEEP = PP_ANIM_KEEP_TIMES, GROUND = PP_ANIM_GROUNDED;

// LookUp, Sit, LostBalance and LeapForth are drawn from behind: fine as a fidget, wrong
// under the "!" bubble, so the alert is the startled Cringe alone.
const PpAnimRule kRules[] = {
  // name           roles                    fallback  hold  flags
  {"Idle",          IDLE,                    0,        0,    KEEP | GROUND},
  {"Walk",          WALK,                    0,        0,    KEEP | GROUND},
  {"Hop",           JUMP | PLAY | HAPPY,     0,        0,    KEEP},
  {"Sleep",         SLEEP,                   0,        0,    KEEP | GROUND},
  {"EventSleep",    SLEEP,                   0,        0,    KEEP | GROUND},
  {"Eat",           EAT,                     0,        0,    KEEP | GROUND},
  {"LookUp",        FIDGET,                  0,        1200, GROUND},
  {"Nod",           FIDGET | HAPPY | CHEER,  EAT,      0,    GROUND},
  {"DeepBreath",    FIDGET | HAPPY | SHOWOFF, 0,        0,    GROUND},
  {"Pose",          FIDGET | HAPPY | SHOWOFF, 0,        900,  GROUND},
  {"Rotate",        FIDGET | PLAY | EVOLVE | SHOWOFF | BIG, 0,        0,    GROUND},
  {"Charge",        FIDGET | EVOLVE | SHOWOFF, 0,        0,    GROUND},
  {"Withdraw",      FIDGET,                  0,        800,  GROUND},
  {"Sit",           FIDGET | WAIT,           0,        2000, GROUND},
  {"Laying",        WAIT,                    0,        2000, GROUND},
  {"Tumble",        PLAY | BIG,              0,        0,    0},
  {"TumbleBack",    PLAY | BIG,              0,        0,    0},
  {"Dance",         PLAY | HAPPY | BIG,      0,        0,    0},
  {"Float",         PLAY,                    0,        0,    0},
  {"LeapForth",     PLAY,                    0,        0,    0},
  {"Cringe",        ALERT | SAD,             0,        600,  GROUND},
  {"Trip",          SAD | SAD_BIG,           0,        500,  0},
  {"LostBalance",   SAD | SAD_BIG,           0,        400,  0},
  {"Pain",          SAD | SAD_BIG,           0,        0,    0},
  {"Hurt",          0,                       SAD,      300,  0},
  {"Faint",         FAINT,                   0,        0,    0},
  {"HitGround",     FAINT,                   0,        0,    0},
  {"Shake",         REFUSE,                  0,        0,    GROUND},
  {"Wake",          WAKE,                    0,        0,    GROUND},
};

}  // namespace

const PpAnimRule* ppAnimRule(const char* name)
{
  if (name == nullptr) {
    return nullptr;
  }
  for (const PpAnimRule& r : kRules) {
    if (strcmp(r.name, name) == 0) {
      return &r;
    }
  }
  return nullptr;
}
