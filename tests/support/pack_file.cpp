#include "pack_file.h"

#include <cstdio>

#include "pp_gachi_baked.h"

static constexpr uint32_t kSlotSize = 262144;
static constexpr uint8_t kSlots = 6;
alignas(4) static uint8_t gSlots[kSlots][kSlotSize];

uint8_t* testPackBytes(uint8_t slot) {
  return slot < kSlots ? gSlots[slot] : nullptr;
}

PpPackSource testPackSource(uint8_t slot, const char* path) {
  if (slot >= kSlots) {
    return ppPackMemorySource(gSlots[0], 0);
  }
  std::FILE* f = std::fopen(path, "rb");
  if (f == nullptr) {
    return ppPackMemorySource(gSlots[slot], 0);
  }
  size_t n = std::fread(gSlots[slot], 1, kSlotSize, f);
  bool tooBig = std::fgetc(f) != EOF;
  std::fclose(f);
  return ppPackMemorySource(gSlots[slot], tooBig ? 0 : (uint32_t)n);
}

// ---- host stand-in for pp_gachi_baked ----

static PpPackSource gBaked[4];
static uint8_t gBakedCount = 0;

void testBakedSet(const char* const* paths, uint8_t count) {
  gBakedCount = count > 4 ? 4 : count;
  for (uint8_t i = 0; i < gBakedCount; ++i) {
    gBaked[i] = testPackSource(i, paths[i]);
  }
}

uint8_t ppGachiBakedCount() {
  return gBakedCount;
}

PpPackSource ppGachiBakedSource(uint8_t index) {
  if (index >= gBakedCount) {
    return ppPackMemorySource(gSlots[0], 0);
  }
  return gBaked[index];
}
