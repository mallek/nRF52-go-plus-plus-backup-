// Host tests for pp_touch_logic. Build + run from this folder (WSL or any g++):
//   g++ -std=c++17 -Wall -Wextra -Werror -I../../code/nrf_emulator/pgpemu_xiao
//       touch_logic_test.cpp ../../code/nrf_emulator/pgpemu_xiao/pp_touch_logic.cpp -o t
//   ./t
// Or all host tests: bash tests/run.sh

#include <cstdio>

#include "pp_touch_logic.h"

static int failures = 0;

#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) {                                                     \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);      \
      ++failures;                                                      \
    }                                                                  \
  } while (0)

// ---- fixture -------------------------------------------------------------

static const PpTouchZone kZones[] = {
  { 10, 20, 50, 40, 1 },
  { 100, 20, 50, 40, 2 },
};
static constexpr uint8_t kZoneCount = 2;

static PpTouchSample down(int16_t x, int16_t y) { return PpTouchSample{ true, x, y }; }
static PpTouchSample up() { return PpTouchSample{ false, 0, 0 }; }

// ---- tests ---------------------------------------------------------------

static void testTapInZone()
{
  PpTouchState s;
  PpTouchTap tap = { -1, -1 };
  ppTouchReset(s);
  CHECK(!ppTouchUpdate(s, down(30, 30), 1000, tap));
  CHECK(!ppTouchUpdate(s, down(31, 30), 1050, tap));
  CHECK(ppTouchUpdate(s, up(), 1100, tap));
  CHECK(tap.x == 30 && tap.y == 30);
  CHECK(ppTouchZoneAt(kZones, kZoneCount, tap.x, tap.y) == 1);
}

static void testShortPressIsNoTap()
{
  PpTouchState s;
  PpTouchTap tap = { 0, 0 };
  ppTouchReset(s);
  CHECK(!ppTouchUpdate(s, down(30, 30), 1000, tap));
  CHECK(!ppTouchUpdate(s, up(), 1020, tap));
}

static void testDebounceBoundary()
{
  PpTouchState s;
  PpTouchTap tap = { 0, 0 };
  ppTouchReset(s);
  ppTouchUpdate(s, down(30, 30), 1000, tap);
  CHECK(ppTouchUpdate(s, up(), 1000 + PP_TOUCH_DEBOUNCE_MS, tap));
  ppTouchUpdate(s, down(30, 30), 2000, tap);
  CHECK(!ppTouchUpdate(s, up(), 2000 + PP_TOUCH_DEBOUNCE_MS - 1, tap));
}

static void testHoldIsNoTap()
{
  PpTouchState s;
  PpTouchTap tap = { 0, 0 };
  ppTouchReset(s);
  ppTouchUpdate(s, down(30, 30), 1000, tap);
  CHECK(!ppTouchUpdate(s, down(30, 30), 1400, tap));
  CHECK(!ppTouchUpdate(s, up(), 1700, tap));
  ppTouchUpdate(s, down(30, 30), 3000, tap);
  CHECK(ppTouchUpdate(s, up(), 3000 + PP_TOUCH_TAP_MAX_MS, tap));
  ppTouchUpdate(s, down(30, 30), 5000, tap);
  CHECK(!ppTouchUpdate(s, up(), 5000 + PP_TOUCH_TAP_MAX_MS + 1, tap));
}

static void testDragIsNoTap()
{
  PpTouchState s;
  PpTouchTap tap = { 0, 0 };
  ppTouchReset(s);
  ppTouchUpdate(s, down(30, 30), 1000, tap);
  ppTouchUpdate(s, down(50, 30), 1050, tap);
  CHECK(!ppTouchUpdate(s, up(), 1100, tap));
}

static void testSlopBoundaryAndDragBack()
{
  PpTouchState s;
  PpTouchTap tap = { 0, 0 };
  ppTouchReset(s);
  ppTouchUpdate(s, down(30, 30), 1000, tap);
  ppTouchUpdate(s, down(30 + PP_TOUCH_SLOP_PX, 30), 1050, tap);
  CHECK(ppTouchUpdate(s, up(), 1100, tap));
  ppTouchUpdate(s, down(30, 30), 2000, tap);
  ppTouchUpdate(s, down(30 + PP_TOUCH_SLOP_PX + 1, 30), 2050, tap);
  ppTouchUpdate(s, down(30, 30), 2080, tap);
  CHECK(!ppTouchUpdate(s, up(), 2100, tap));
}

static void testSameZone()
{
  CHECK(ppTouchSameZone(kZones, kZoneCount, 20, 30, 40, 50));
  CHECK(!ppTouchSameZone(kZones, kZoneCount, 20, 30, 120, 30));
  CHECK(!ppTouchSameZone(kZones, kZoneCount, 20, 30, 80, 30));
  CHECK(!ppTouchSameZone(kZones, kZoneCount, 80, 30, 85, 30));
  CHECK(!ppTouchSameZone(nullptr, 0, 20, 30, 20, 30));
}

static void testPressInOneReleaseInOther()
{
  PpTouchState s;
  PpTouchTap tap = { 0, 0 };
  ppTouchReset(s);
  ppTouchUpdate(s, down(30, 30), 1000, tap);
  ppTouchUpdate(s, down(120, 30), 1100, tap);
  bool released = ppTouchUpdate(s, up(), 1200, tap);
  // Whether or not the update calls it a tap, the caller must reject it.
  CHECK(!(released && ppTouchSameZone(kZones, kZoneCount, tap.x, tap.y, s.x1, s.y1)));
  CHECK(ppTouchZoneAt(kZones, kZoneCount, s.x0, s.y0) == 1);
  CHECK(ppTouchZoneAt(kZones, kZoneCount, s.x1, s.y1) == 2);
}

static void testReleasePointExposed()
{
  PpTouchState s;
  PpTouchTap tap = { 0, 0 };
  ppTouchReset(s);
  ppTouchUpdate(s, down(30, 30), 1000, tap);
  ppTouchUpdate(s, down(33, 32), 1050, tap);
  CHECK(ppTouchUpdate(s, up(), 1100, tap));
  CHECK(tap.x == 30 && tap.y == 30);
  CHECK(s.x0 == 30 && s.y0 == 30);
  CHECK(s.x1 == 33 && s.y1 == 32);
}

static void testClockWrap()
{
  PpTouchState s;
  PpTouchTap tap = { 0, 0 };
  ppTouchReset(s);
  ppTouchUpdate(s, down(30, 30), 0xFFFFFFF0u, tap);
  CHECK(ppTouchUpdate(s, up(), 0x00000020u, tap));  // 48 ms across the wrap
  ppTouchUpdate(s, down(30, 30), 0xFFFFFF00u, tap);
  CHECK(!ppTouchUpdate(s, up(), 0x00000400u, tap));  // 1280 ms: too long
}

static void testMayAct()
{
  CHECK(!ppTouchMayAct(false, false));
  CHECK(!ppTouchMayAct(false, true));
  CHECK(!ppTouchMayAct(true, false));
  CHECK(ppTouchMayAct(true, true));
}

static void testTwoTapsInARow()
{
  PpTouchState s;
  PpTouchTap tap = { 0, 0 };
  ppTouchReset(s);
  int taps = 0;
  ppTouchUpdate(s, down(30, 30), 1000, tap);
  taps += ppTouchUpdate(s, up(), 1100, tap) ? 1 : 0;
  taps += ppTouchUpdate(s, up(), 1110, tap) ? 1 : 0;  // idle polls do not repeat it
  CHECK(taps == 1);
  ppTouchUpdate(s, down(120, 30), 1200, tap);
  taps += ppTouchUpdate(s, up(), 1300, tap) ? 1 : 0;
  CHECK(taps == 2);
  CHECK(tap.x == 120 && tap.y == 30);
}

static void testHeldDownReportsNothingUntilRelease()
{
  PpTouchState s;
  PpTouchTap tap = { 0, 0 };
  ppTouchReset(s);
  for (uint32_t t = 1000; t < 1400; t += 20) {
    CHECK(!ppTouchUpdate(s, down(30, 30), t, tap));
  }
}

static void testZoneEdges()
{
  CHECK(ppTouchZoneAt(kZones, kZoneCount, 10, 20) == 1);
  CHECK(ppTouchZoneAt(kZones, kZoneCount, 59, 59) == 1);
  CHECK(ppTouchZoneAt(kZones, kZoneCount, 60, 30) == 0);
  CHECK(ppTouchZoneAt(kZones, kZoneCount, 30, 60) == 0);
  CHECK(ppTouchZoneAt(kZones, kZoneCount, 9, 30) == 0);
  CHECK(ppTouchZoneAt(kZones, kZoneCount, 30, 19) == 0);
  CHECK(ppTouchZoneAt(kZones, kZoneCount, 100, 20) == 2);
  CHECK(ppTouchZoneAt(kZones, kZoneCount, 149, 59) == 2);
  CHECK(ppTouchZoneAt(nullptr, 0, 10, 20) == 0);
  CHECK(ppTouchZoneAt(kZones, 0, 10, 20) == 0);
}

int main()
{
  testTapInZone();
  testShortPressIsNoTap();
  testDebounceBoundary();
  testHoldIsNoTap();
  testDragIsNoTap();
  testSlopBoundaryAndDragBack();
  testSameZone();
  testPressInOneReleaseInOther();
  testReleasePointExposed();
  testClockWrap();
  testMayAct();
  testTwoTapsInARow();
  testHeldDownReportsNothingUntilRelease();
  testZoneEdges();
  if (failures == 0) {
    std::printf("touch_logic: all passed\n");
    return 0;
  }
  std::printf("touch_logic: %d failure(s)\n", failures);
  return 1;
}
