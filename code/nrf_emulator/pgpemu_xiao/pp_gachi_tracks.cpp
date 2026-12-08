#include "pp_gachi_tracks.h"

#include <string.h>

namespace {

constexpr uint8_t kNone = PP_ROLE_NONE;

// The default track: for each state, the roles to try in order.
struct Choice {
  uint8_t role;
  uint8_t times;
};

struct DefaultState {
  Choice tries[4];     // ends at the first kNone
  uint8_t flags;
  const char* anim;
};

constexpr Choice kEnd = {kNone, 0};

const DefaultState kDefault[PP_TS_COUNT] = {
  /* CALM         */ {{{PP_ROLE_IDLE, 1}, kEnd, kEnd, kEnd}, 0, nullptr},
  /* L1           */ {{{PP_ROLE_IDLE, 1}, kEnd, kEnd, kEnd}, 0, nullptr},
  /* L2           */ {{{PP_ROLE_IDLE, 1}, kEnd, kEnd, kEnd}, 0, nullptr},
  /* L3           */ {{{PP_ROLE_IDLE, 1}, kEnd, kEnd, kEnd}, PP_TF_STAND, nullptr},
  /* L4           */ {{{PP_ROLE_IDLE, 1}, kEnd, kEnd, kEnd}, PP_TF_STAND, nullptr},
  /* STEP1        */ {{{PP_ROLE_CHEER, 1}, {PP_ROLE_HAPPY, 1}, kEnd, kEnd}, 0, nullptr},
  /* STEP2        */ {{{PP_ROLE_JUMP, 2}, {PP_ROLE_HAPPY, 1}, kEnd, kEnd}, 0, nullptr},
  /* STEP3        */ {{{PP_ROLE_SHOWOFF, 1}, {PP_ROLE_HAPPY, 1}, {PP_ROLE_JUMP, 1}, kEnd}, 0, nullptr},
  /* STEP4        */ {{{PP_ROLE_BIG, 1}, {PP_ROLE_SHOWOFF, 1}, {PP_ROLE_JUMP, 2}, {PP_ROLE_HAPPY, 1}}, 0, nullptr},
  /* EXTRA        */ {{{PP_ROLE_JUMP, 1}, kEnd, kEnd, kEnd}, 0, nullptr},
  /* BROKEN_SMALL */ {{{PP_ROLE_SAD, 1}, {PP_ROLE_REFUSE, 1}, kEnd, kEnd}, 0, nullptr},
  /* BROKEN_BIG   */ {{{PP_ROLE_SAD_BIG, 1}, {PP_ROLE_SAD, 1}, {PP_ROLE_REFUSE, 1}, kEnd}, 0, nullptr},
  /* BROKEN_FAINT */ {{{PP_ROLE_FAINT, 1}, {PP_ROLE_SAD_BIG, 1}, {PP_ROLE_SAD, 1}, {PP_ROLE_REFUSE, 1}}, 0, nullptr},
  /* COOLED       */ {{{PP_ROLE_WAIT, 1}, kEnd, kEnd, kEnd}, 0, nullptr},
  /* SPIN_LOOK    */ {{{PP_ROLE_FIDGET, 1}, kEnd, kEnd, kEnd}, 0, "LookUp"},
  /* SPIN_GOT     */ {{{PP_ROLE_CHEER, 1}, {PP_ROLE_HAPPY, 1}, kEnd, kEnd}, 0, nullptr},
  /* SPIN_FULL    */ {{{PP_ROLE_REFUSE, 1}, {PP_ROLE_SAD, 1}, kEnd, kEnd}, 0, nullptr},
};

// A creature's own row: per state, nothing set (the default), nothing shown, a role (the
// default when the pet lacks it), or a role and nothing shown when the pet lacks it.
enum : uint8_t { kUnset, kSilent, kRole, kRoleOrSilent };

struct OwnState {
  uint8_t kind;
  uint8_t role;
  uint8_t times;
  uint8_t flags;
  const char* anim;
};

}  // namespace

struct PpTrack {
  const char* artSet;      // nullptr: the default track
  uint16_t artNumber;
  OwnState own[PP_TS_COUNT];
};

namespace {

constexpr OwnState kDef = {kUnset, kNone, 0, 0, nullptr};
constexpr OwnState kQuiet = {kSilent, kNone, 0, 0, nullptr};

const PpTrack kDefaultTrack = {nullptr, 0, {}};

// A heavy sleeper: asleep while calm, and a streak slowly wakes it. Losing the streak, it
// simply lies back down.
const PpTrack kOwnTracks[] = {
  {"pmd", 143, {
    /* CALM         */ {kRole, PP_ROLE_SLEEP, 1, PP_TF_STAND | PP_TF_NO_ALERT | PP_TF_NO_SPIN, nullptr},
    /* L1           */ {kRole, PP_ROLE_SLEEP, 1, PP_TF_STAND, nullptr},
    /* L2           */ {kRole, PP_ROLE_IDLE, 1, PP_TF_STAND, nullptr},
    /* L3           */ {kRole, PP_ROLE_IDLE, 1, 0, nullptr},
    /* L4           */ {kRole, PP_ROLE_IDLE, 1, PP_TF_STAND, nullptr},
    /* STEP1        */ {kRoleOrSilent, PP_ROLE_WAKE, 1, 0, nullptr},
    /* STEP2        */ {kRoleOrSilent, PP_ROLE_WAKE, 1, 0, nullptr},
    /* STEP3        */ kQuiet,
    /* STEP4        */ {kRole, PP_ROLE_JUMP, 2, 0, nullptr},
    /* EXTRA        */ kDef,
    /* BROKEN_SMALL */ kQuiet,
    /* BROKEN_BIG   */ kQuiet,
    /* BROKEN_FAINT */ kQuiet,
    /* COOLED       */ kQuiet,
    /* SPIN_LOOK    */ kDef,
    /* SPIN_GOT     */ kDef,
    /* SPIN_FULL    */ kDef,
  }},
};

bool has(uint32_t rolesHad, uint8_t role)
{
  return role < 32 && ((rolesHad >> role) & 1u) != 0;
}

}  // namespace

const PpTrack* ppTrackFor(const char* artSet, uint16_t artNumber)
{
  if (artSet != nullptr && artSet[0] != 0) {
    for (const PpTrack& t : kOwnTracks) {
      if (t.artNumber == artNumber && strcmp(t.artSet, artSet) == 0) {
        return &t;
      }
    }
  }
  return &kDefaultTrack;
}

PpTrackPlay ppTrackResolve(const PpTrack* track, PpTrackState state, uint32_t rolesHad)
{
  PpTrackPlay out = {kNone, 0, 0, nullptr};
  if (state >= PP_TS_COUNT) {
    return out;
  }
  if (track != nullptr) {
    const OwnState& o = track->own[state];
    if (o.kind == kSilent) {
      return out;
    }
    if (o.kind == kRoleOrSilent && !has(rolesHad, o.role)) {
      return out;
    }
    if (o.kind != kUnset && has(rolesHad, o.role)) {
      out.role = o.role;
      out.times = o.times;
      out.flags = o.flags;
      out.anim = o.anim;
      return out;
    }
  }
  const DefaultState& d = kDefault[state];
  for (const Choice& c : d.tries) {
    if (c.role == kNone) {
      break;
    }
    if (has(rolesHad, c.role)) {
      out.role = c.role;
      out.times = c.times;
      out.flags = d.flags;
      out.anim = d.anim;
      return out;
    }
  }
  if (state == PP_TS_BROKEN_SMALL || state == PP_TS_BROKEN_BIG || state == PP_TS_BROKEN_FAINT) {
    out.flags = PP_TF_FLOP;
  }
  return out;
}
