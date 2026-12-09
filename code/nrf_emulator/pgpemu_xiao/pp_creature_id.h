#pragma once

#include <stdint.h>

// A creature's id within its pack: 1..PP_CREATURE_ID_MAX, 0 for none.
typedef uint16_t PpCreatureId;
static constexpr PpCreatureId PP_CREATURE_ID_MAX = 1279;
