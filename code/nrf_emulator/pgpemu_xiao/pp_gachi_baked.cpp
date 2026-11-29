#include "pp_gachi_baked.h"

#if defined(__has_include)
#if __has_include("pp_gachi_packs.generated.h")
#include "pp_gachi_packs.generated.h"
#define PP_GACHI_HAVE_PACKS 1
#endif
#endif

#ifndef PP_GACHI_HAVE_PACKS
struct PpGachiBakedEntry {
  const uint8_t* bytes;
  uint32_t length;
};
static const PpGachiBakedEntry PP_GACHI_BAKED[] = {{nullptr, 0}};
static const uint8_t PP_GACHI_BAKED_COUNT = 0;
#endif

uint8_t ppGachiBakedCount()
{
  return PP_GACHI_BAKED_COUNT;
}

PpPackSource ppGachiBakedSource(uint8_t index)
{
  if (index >= PP_GACHI_BAKED_COUNT) {
    return ppPackMemorySource(nullptr, 0);
  }
  return ppPackMemorySource(PP_GACHI_BAKED[index].bytes, PP_GACHI_BAKED[index].length);
}
