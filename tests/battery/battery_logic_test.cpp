// Host tests for pp_battery_logic. Build + run from this folder (WSL or any g++):
//   g++ -std=c++17 -Wall -Wextra -Werror -I../../code/nrf_emulator/pgpemu_xiao
//       battery_logic_test.cpp ../../code/nrf_emulator/pgpemu_xiao/pp_battery_logic.cpp -o t
//   ./t
// Or all host tests: bash tests/run.sh

#include <cstdio>

#include "pp_battery_logic.h"

static int failures = 0;

#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) {                                                     \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);      \
      ++failures;                                                      \
    }                                                                  \
  } while (0)

static void testSmooth()
{
  CHECK(ppBatterySmooth(0, 3900) == 3900);
  CHECK(ppBatterySmooth(3700, 3700) == 3700);
  CHECK(ppBatterySmooth(4000, 4000) == 4000);
  CHECK(ppBatterySmooth(4000, 3600) == 3900);
  uint16_t v = 4100;
  for (int i = 0; i < 40; ++i) {
    uint16_t next = ppBatterySmooth(v, 3600);
    CHECK(next <= v);
    v = next;
  }
  CHECK(v >= 3600 && v <= 3603);
  v = 3300;
  for (int i = 0; i < 40; ++i) {
    uint16_t next = ppBatterySmooth(v, 4000);
    CHECK(next >= v);
    v = next;
  }
  CHECK(v >= 3997 && v <= 4000);
}

static void testStablePercent()
{
  CHECK(ppBatteryStablePercent(50, 51, false) == 50);
  CHECK(ppBatteryStablePercent(50, 49, false) == 50);
  CHECK(ppBatteryStablePercent(50, 50, false) == 50);
  CHECK(ppBatteryStablePercent(50, 52, false) == 52);
  CHECK(ppBatteryStablePercent(50, 48, false) == 48);
  CHECK(ppBatteryStablePercent(99, 100, false) == 100);
  CHECK(ppBatteryStablePercent(1, 0, false) == 0);
  CHECK(ppBatteryStablePercent(50, 100, false) == 100);
  CHECK(ppBatteryStablePercent(50, 0, false) == 0);
  CHECK(ppBatteryStablePercent(77, 33, true) == 33);
  CHECK(ppBatteryStablePercent(0, 51, true) == 51);
}

static void testSegments()
{
  const uint8_t in[] = { 0, 9, 10, 29, 30, 54, 55, 79, 80, 100 };
  const uint8_t out[] = { 0, 0, 1, 1, 2, 2, 3, 3, 4, 4 };
  for (unsigned i = 0; i < sizeof(in); ++i) {
    CHECK(ppBatteryFillSegments(in[i]) == out[i]);
  }
}

int main()
{
  testSmooth();
  testStablePercent();
  testSegments();
  if (failures == 0) {
    std::printf("battery_logic_test: all passed\n");
    return 0;
  }
  std::printf("battery_logic_test: %d failure(s)\n", failures);
  return 1;
}
