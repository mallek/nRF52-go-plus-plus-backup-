// Host tests for pp_gachi_layout (the tall PokeGachi home layout). Build + run from
// this folder (WSL or any g++):
//   g++ -std=c++17 -Wall -Wextra -Werror -I../../code/nrf_emulator/pgpemu_xiao
//       layout_test.cpp ../../code/nrf_emulator/pgpemu_xiao/pp_gachi_layout.cpp
//       ../../code/nrf_emulator/pgpemu_xiao/pp_touch_logic.cpp -o t
//   ./t
// Or all host tests: bash tests/run.sh

#include <cstdio>
#include <cstring>

#include "pp_gachi_layout.h"
#include "pp_gachi_tuning.h"
#include "pp_touch_logic.h"

static int failures = 0;

#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) {                                                     \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);      \
      ++failures;                                                      \
    }                                                                  \
  } while (0)

static const int16_t kW = 172;
static const int16_t kH = 320;
static const int16_t kM = 6;

static bool inside(const PpRect& r, int16_t w, int16_t h, int16_t m)
{
  return r.w > 0 && r.h > 0 && r.x >= m && r.y >= m && r.x + r.w <= w - m && r.y + r.h <= h - m;
}

static bool overlap(const PpRect& a, const PpRect& b)
{
  return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

static bool contains(const PpRect& outer, const PpRect& r)
{
  return r.x >= outer.x && r.y >= outer.y && r.x + r.w <= outer.x + outer.w && r.y + r.h <= outer.y + outer.h;
}

static bool sameRect(const PpTouchZone& z, const PpRect& r)
{
  return z.x == r.x && z.y == r.y && z.w == r.w && z.h == r.h;
}

static void testIsTall()
{
  CHECK(!ppGachiLayoutIsTall(240, 240));
  CHECK(!ppGachiLayoutIsTall(240, 200));
  CHECK(ppGachiLayoutIsTall(172, 320));
  CHECK(ppGachiLayoutIsTall(200, 250));   // exactly 5:4
  CHECK(!ppGachiLayoutIsTall(200, 249));
  // The home picks the tall layout only on a tall screen it fits on.
  PpGachiTallLayout L;
  CHECK(!ppGachiTallHome(240, 240, L));
  CHECK(!ppGachiTallHome(240, 200, L));
  CHECK(ppGachiTallHome(172, 320, L));
  PpGachiTallLayout M;
  CHECK(ppGachiTallLayout(172, 320, PP_GACHI_TALL_MARGIN, M));
  CHECK(L.stage.x == M.stage.x && L.stage.y == M.stage.y && L.stage.w == M.stage.w && L.stage.h == M.stage.h);
  CHECK(!ppGachiTallHome(60, 120, L));   // tall, but too small: the CLUE layout
}

static void testFitsAndSafeArea()
{
  PpGachiTallLayout L;
  CHECK(ppGachiTallLayout(kW, kH, kM, L));
  const PpRect all[] = {L.topBar, L.identity, L.battery, L.linkWord, L.stage, L.nameLine, L.trackFood,
                        L.trackJoy, L.trackXp, L.feed, L.play, L.battle, L.bottomLine};
  for (const PpRect& r : all) {
    CHECK(inside(r, kW, kH, kM));
  }
  // The top bar holds its children.
  CHECK(contains(L.topBar, L.identity));
  CHECK(contains(L.topBar, L.battery));
  CHECK(contains(L.topBar, L.linkWord));
  // Nothing but the top bar and its own children overlap.
  const PpRect parts[] = {L.identity, L.battery, L.linkWord, L.stage, L.nameLine, L.trackFood, L.trackJoy,
                          L.trackXp, L.feed, L.play, L.battle, L.bottomLine};
  const int n = static_cast<int>(sizeof(parts) / sizeof(parts[0]));
  for (int i = 0; i < n; ++i) {
    for (int j = i + 1; j < n; ++j) {
      if (overlap(parts[i], parts[j])) {
        std::printf("  overlap %d %d\n", i, j);
      }
      CHECK(!overlap(parts[i], parts[j]));
    }
  }
  CHECK(!overlap(L.topBar, L.stage));
  // Finger-sized buttons of one width.
  CHECK(L.feed.w == L.play.w && L.play.w == L.battle.w);
  CHECK(L.feed.h >= 36 && L.play.h >= 36 && L.battle.h >= 36);
  // The stage keeps its size.
  CHECK(L.stage.h >= 120);
  CHECK(L.stage.w >= 160);
  // A name line holds one line at the name's largest size.
  CHECK(L.nameLine.h >= 8 * PP_GACHI_TALL_NAME_SIZE);
  CHECK(L.bottomLine.h >= 8 * PP_GACHI_TALL_BOTTOM_SIZE);
  CHECK(L.linkWord.h >= 8 * PP_GACHI_TALL_TOP_SIZE);
  CHECK(L.identity.h >= 8 * PP_GACHI_TALL_TOP_SIZE);
  CHECK(L.battery.w >= PP_GACHI_BATTERY_ICON_W && L.battery.h >= PP_GACHI_BATTERY_ICON_H);
}

static void testTooSmall()
{
  PpGachiTallLayout L;
  CHECK(!ppGachiTallLayout(172, 150, kM, L));
  CHECK(!ppGachiTallLayout(60, 320, kM, L));
  // A larger margin found at bring-up still fits.
  CHECK(ppGachiTallLayout(kW, kH, 10, L));
}

static void testZones()
{
  PpGachiTallLayout L;
  CHECK(ppGachiTallLayout(kW, kH, kM, L));
  PpTouchZone z[4];
  CHECK(ppGachiTallZones(L, z) == 4);
  CHECK(z[0].id == PP_TOUCH_FEED && sameRect(z[0], L.feed));
  CHECK(z[1].id == PP_TOUCH_PLAY && sameRect(z[1], L.play));
  CHECK(z[2].id == PP_TOUCH_BATTLE && sameRect(z[2], L.battle));
  CHECK(z[3].id == PP_TOUCH_PET && sameRect(z[3], L.stage));
  CHECK(ppTouchZoneAt(z, 4, L.feed.x + L.feed.w / 2, L.feed.y + L.feed.h / 2) == PP_TOUCH_FEED);
  CHECK(ppTouchZoneAt(z, 4, L.play.x, L.play.y) == PP_TOUCH_PLAY);
  CHECK(ppTouchZoneAt(z, 4, L.battle.x + L.battle.w - 1, L.battle.y + L.battle.h - 1) == PP_TOUCH_BATTLE);
  CHECK(ppTouchZoneAt(z, 4, L.stage.x + L.stage.w / 2, L.stage.y + L.stage.h / 2) == PP_TOUCH_PET);
  // A track row and the gap between buttons are no zone.
  CHECK(ppTouchZoneAt(z, 4, L.trackFood.x + 2, L.trackFood.y + 2) == 0);
  CHECK(ppTouchZoneAt(z, 4, L.feed.x + 2, L.feed.y + L.feed.h + 1) == 0);
}

static void testButtonLabels()
{
  char buf[16];
  ppGachiTallButtonLabel(buf, sizeof(buf), PP_TOUCH_FEED, 3);
  CHECK(std::strcmp(buf, "FEED 3") == 0);
  ppGachiTallButtonLabel(buf, sizeof(buf), PP_TOUCH_FEED, 0);
  CHECK(std::strcmp(buf, "FEED 0") == 0);
  ppGachiTallButtonLabel(buf, sizeof(buf), PP_TOUCH_FEED, PP_GACHI_BERRY_CAP);
  CHECK(std::strcmp(buf, "FULL 10/10") == 0);
  ppGachiTallButtonLabel(buf, sizeof(buf), PP_TOUCH_PLAY, 7);
  CHECK(std::strcmp(buf, "PLAY") == 0);
  ppGachiTallButtonLabel(buf, sizeof(buf), PP_TOUCH_BATTLE, 1);
  CHECK(std::strcmp(buf, "BATTLE 1") == 0);
  ppGachiTallButtonLabel(buf, sizeof(buf), PP_TOUCH_BATTLE, PP_GACHI_OPPONENT_CAP);
  CHECK(std::strcmp(buf, "FULL 5/5") == 0);
  // A short buffer is cut, never overrun.
  char tiny[5];
  ppGachiTallButtonLabel(tiny, sizeof(tiny), PP_TOUCH_FEED, PP_GACHI_BERRY_CAP);
  CHECK(std::strcmp(tiny, "FULL") == 0);
}

static void testStringsFit()
{
  PpGachiTallLayout L;
  CHECK(ppGachiTallLayout(kW, kH, kM, L));
  CHECK(ppGachiTextW("FULL", 1) == 24);
  CHECK(ppGachiTextW("FULL", 2) == 48);
  // The longest button label, with room to spare on both sides.
  CHECK(ppGachiTextW("FULL 10/10", PP_GACHI_TALL_BUTTON_SIZE) <= L.feed.w - 4);
  CHECK(ppGachiTextW("BATTLE 5", PP_GACHI_TALL_BUTTON_SIZE) <= L.battle.w - 4);
  CHECK(ppGachiTextW("FULL 5/5", PP_GACHI_TALL_BUTTON_SIZE) <= L.battle.w - 4);
  // Top bar: a 10 character identity with its index, the battery, DISCONNECTED.
  CHECK(ppGachiTextW("ABCDEFGHIJ 1/3", PP_GACHI_TALL_TOP_SIZE) <= L.identity.w);
  CHECK(ppGachiTextW("DISCONNECTED", PP_GACHI_TALL_TOP_SIZE) <= L.linkWord.w);
  CHECK(!overlap(L.identity, L.battery) && !overlap(L.identity, L.linkWord) && !overlap(L.battery, L.linkWord));
  // Track words and their five pips.
  CHECK(ppGachiTextW("FOOD", PP_GACHI_TALL_TRACK_SIZE) + 4 + PP_GACHI_TRACK_PIPS * 4 <= L.trackFood.w);
  // READY spans the track column.
  CHECK(ppGachiTextW("READY", PP_GACHI_TALL_READY_SIZE) <= L.trackFood.w);
  // Bottom line.
  CHECK(ppGachiTextW("sleep in 59:59", PP_GACHI_TALL_BOTTOM_SIZE) <= L.bottomLine.w);
  CHECK(ppGachiTextW("DISCONNECTED", PP_GACHI_TALL_BOTTOM_SIZE) <= L.bottomLine.w);
  CHECK(ppGachiTextW("POKEMON FULL", PP_GACHI_TALL_BOTTOM_SIZE) <= L.bottomLine.w);
  // The CLUE's counters line does not fit 172 px at 999 each: the tall line shortens it.
  CHECK(ppGachiTextW("caught 999  fled 999  spun 999", PP_GACHI_TALL_BOTTOM_SIZE) > L.bottomLine.w);
}

static void testCounters()
{
  PpGachiTallLayout L;
  CHECK(ppGachiTallLayout(kW, kH, kM, L));
  const int16_t room = L.bottomLine.w / ppGachiCharW(PP_GACHI_TALL_BOTTOM_SIZE);
  char buf[40];
  // Small numbers read as on the CLUE.
  ppGachiCountersText(buf, sizeof(buf), 12, 3, 8, room);
  CHECK(std::strcmp(buf, "caught 12  fled 3  spun 8") == 0);
  ppGachiCountersText(buf, sizeof(buf), 99, 99, 99, room);
  CHECK(std::strcmp(buf, "caught 99  fled 99  spun 99") == 0 || std::strcmp(buf, "caught 99 fled 99 spun 99") == 0);
  CHECK(ppGachiTextW(buf, PP_GACHI_TALL_BOTTOM_SIZE) <= L.bottomLine.w);
  // Single spaces before letters.
  ppGachiCountersText(buf, sizeof(buf), 120, 30, 8, room);
  CHECK(std::strcmp(buf, "caught 120 fled 30 spun 8") == 0);
  // 999 each: the short form.
  ppGachiCountersText(buf, sizeof(buf), 999, 999, 999, room);
  CHECK(std::strcmp(buf, "C 999  F 999  S 999") == 0);
  CHECK(ppGachiTextW(buf, PP_GACHI_TALL_BOTTOM_SIZE) <= L.bottomLine.w);
  // The largest counts still fit.
  ppGachiCountersText(buf, sizeof(buf), 65535, 65535, 65535, room);
  CHECK(ppGachiTextW(buf, PP_GACHI_TALL_BOTTOM_SIZE) <= L.bottomLine.w);
  // A wide room keeps the CLUE format whatever the numbers.
  ppGachiCountersText(buf, sizeof(buf), 999, 999, 999, 100);
  CHECK(std::strcmp(buf, "caught 999  fled 999  spun 999") == 0);
  // Never more than the room or the buffer.
  ppGachiCountersText(buf, sizeof(buf), 65535, 65535, 65535, 10);
  CHECK(std::strlen(buf) <= 10);
  char tiny[6];
  ppGachiCountersText(tiny, sizeof(tiny), 12, 3, 8, room);
  CHECK(std::strlen(tiny) == 5);
}

static void testPips()
{
  CHECK(ppGachiTrackPips(0, 0) == 0);
  CHECK(ppGachiTrackPips(3, 0) == 0);
  CHECK(ppGachiTrackPips(0, 5) == 0);
  CHECK(ppGachiTrackPips(4, 5) == 4);
  CHECK(ppGachiTrackPips(5, 5) == 5);
  CHECK(ppGachiTrackPips(9, 5) == 5);
  // Any progress shows one pip; only full fills all five.
  CHECK(ppGachiTrackPips(1, 99) == 1);
  CHECK(ppGachiTrackPips(98, 99) == 4);
  CHECK(ppGachiTrackPips(99, 99) == 5);
  CHECK(ppGachiTrackPips(50, 100) == 2);
  CHECK(ppGachiTrackPips(5, 10) == 2);
  CHECK(ppGachiTrackPips(10, 10) == 5);
}

// The no-pet text: two small lines around the name line, with clear rows between them.
static void testWaitLines()
{
  PpGachiTallLayout L;
  CHECK(ppGachiTallLayout(kW, kH, kM, L));
  CHECK(inside(L.waitUpper, kW, kH, kM));
  CHECK(inside(L.waitLower, kW, kH, kM));
  CHECK(L.waitUpper.h >= 8 && L.waitLower.h >= 8);
  // The font's ink is 7 rows of its 8: at least 4 clear rows between the two lines.
  CHECK(L.waitLower.y >= L.waitUpper.y + 7 + 4);
  const PpRect others[] = {L.topBar, L.stage, L.trackFood, L.trackJoy, L.trackXp, L.feed, L.play, L.battle, L.bottomLine};
  for (const PpRect& r : others) {
    CHECK(!overlap(L.waitUpper, r));
    CHECK(!overlap(L.waitLower, r));
  }
  CHECK(!overlap(L.waitUpper, L.waitLower));
  CHECK(ppGachiTextW("to meet your first pet", 1) <= L.waitLower.w);
  CHECK(ppGachiTextW("Your next pet is", 1) <= L.waitUpper.w);
}

static void testTallTextSize()
{
  CHECK(ppTallTextSize("ABCD", 160, 80, 6) == 6);
  CHECK(ppTallTextSize("ABCDEFG", 160, 80, 6) == 3);
  CHECK(ppTallTextSize("ABCDEFGHIJ", 160, 80, 6) == 2);
  CHECK(ppTallTextSize("ABCDEFGHIJ", 160, 80, 4) == 2);
  CHECK(ppTallTextSize("AB", 160, 20, 6) == 2);       // the height limits it
  CHECK(ppTallTextSize("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123", 160, 80, 6) == 1);   // too wide even at 1: 1, cut by the caller
  CHECK(ppTallTextSize("", 160, 80, 4) == 4);
}

// The tall text status screen (PokeGachi off).
static void testStatusLayout()
{
  PpStatusTallLayout S;
  CHECK(!ppStatusTallScreen(240, 240, S));
  CHECK(!ppStatusTallScreen(240, 200, S));
  CHECK(ppStatusTallScreen(kW, kH, S));
  CHECK(!ppStatusTallLayout(172, 150, kM, S));
  CHECK(ppStatusTallLayout(kW, kH, 10, S));
  CHECK(ppStatusTallLayout(kW, kH, kM, S));
  const PpRect parts[] = {S.header, S.battery, S.name, S.link, S.sleepWord, S.sleepTime, S.counters, S.event,
                          S.hintsTop, S.hintsBottom};
  const int n = static_cast<int>(sizeof(parts) / sizeof(parts[0]));
  for (int i = 0; i < n; ++i) {
    CHECK(inside(parts[i], kW, kH, kM));
    for (int j = i + 1; j < n; ++j) {
      if (overlap(parts[i], parts[j])) {
        std::printf("  status overlap %d %d\n", i, j);
      }
      CHECK(!overlap(parts[i], parts[j]));
    }
  }
  // The band holds what ppStatusDrawLines redraws, and nothing of the frame.
  CHECK(inside(S.band, kW, kH, kM));
  CHECK(contains(S.band, S.link) && contains(S.band, S.sleepWord) && contains(S.band, S.sleepTime));
  CHECK(contains(S.band, S.counters) && contains(S.band, S.event));
  CHECK(!overlap(S.band, S.header) && !overlap(S.band, S.battery) && !overlap(S.band, S.name));
  CHECK(!overlap(S.band, S.hintsTop) && !overlap(S.band, S.hintsBottom));
  // Heights for the text sizes drawn.
  CHECK(S.header.h >= 8 * PP_STATUS_TALL_HEADER_SIZE);
  CHECK(S.link.h >= 8 * PP_STATUS_TALL_LINK_SIZE);
  CHECK(S.sleepWord.h >= 8 * PP_STATUS_TALL_SLEEP_SIZE && S.sleepTime.h >= 8 * PP_STATUS_TALL_SLEEP_SIZE);
  CHECK(S.counters.h >= 8 * PP_STATUS_TALL_COUNTERS_SIZE);
  CHECK(S.event.h >= 8 * PP_STATUS_TALL_EVENT_SIZE);
  CHECK(S.hintsTop.h >= 8 * PP_STATUS_TALL_HINT_SIZE && S.hintsBottom.h >= 8 * PP_STATUS_TALL_HINT_SIZE);
  CHECK(S.battery.w >= PP_GACHI_BATTERY_ICON_W && S.battery.h >= PP_GACHI_BATTERY_ICON_H);
  // The longest texts fit their rects.
  CHECK(ppGachiTextW("PGP+ CLONE  10/10", PP_STATUS_TALL_HEADER_SIZE) <= S.header.w);
  CHECK(ppGachiTextW("DISCONNECTED", PP_STATUS_TALL_LINK_SIZE) <= S.link.w);
  CHECK(ppGachiTextW("sleep in", PP_STATUS_TALL_SLEEP_SIZE) <= S.sleepWord.w);
  CHECK(ppGachiTextW("59:59", PP_STATUS_TALL_SLEEP_SIZE) <= S.sleepTime.w);
  CHECK(ppGachiTextW("POKEMON FULL", PP_STATUS_TALL_EVENT_SIZE) <= S.event.w);
  CHECK(ppTallTextSize("RESET - pair in GO", S.event.w, S.event.h, PP_STATUS_TALL_EVENT_SIZE) == 1);
  CHECK(ppGachiTextW("RESET - pair in GO", 1) <= S.event.w);
  char buf[40];
  ppGachiCountersText(buf, sizeof(buf), 65535, 65535, 65535,
                      static_cast<int16_t>(S.counters.w / ppGachiCharW(PP_STATUS_TALL_COUNTERS_SIZE)));
  CHECK(ppGachiTextW(buf, PP_STATUS_TALL_COUNTERS_SIZE) <= S.counters.w);
  // Two hints share the upper line with a gap; the third is under them.
  CHECK(ppGachiTextW("A hold: reset", PP_STATUS_TALL_HINT_SIZE) + ppGachiCharW(PP_STATUS_TALL_HINT_SIZE) +
            ppGachiTextW("B: wake", PP_STATUS_TALL_HINT_SIZE) <= S.hintsTop.w);
  CHECK(ppGachiTextW("A+B: menu", PP_STATUS_TALL_HINT_SIZE) <= S.hintsBottom.w);
  // The three hints in one line would not fit: that is why there are two.
  CHECK(ppGachiTextW("A hold: reset  A+B: menu  B: wake", PP_STATUS_TALL_HINT_SIZE) > S.hintsTop.w);
}

// The buttons are live (drawn enabled, tappable) exactly when there is a pet; a FULL
// pantry does not change that. The pet zone always is.
static void testButtonLive()
{
  CHECK(ppGachiTallButtonLive(PP_TOUCH_PET, false));
  CHECK(ppGachiTallButtonLive(PP_TOUCH_PET, true));
  CHECK(!ppGachiTallButtonLive(PP_TOUCH_FEED, false));
  CHECK(!ppGachiTallButtonLive(PP_TOUCH_PLAY, false));
  CHECK(!ppGachiTallButtonLive(PP_TOUCH_BATTLE, false));
  CHECK(ppGachiTallButtonLive(PP_TOUCH_FEED, true));
  CHECK(ppGachiTallButtonLive(PP_TOUCH_PLAY, true));
  CHECK(ppGachiTallButtonLive(PP_TOUCH_BATTLE, true));
  CHECK(!ppGachiTallButtonLive(static_cast<PpGachiTouchId>(0), true));   // no zone
}

// The battle picks: the numbers the drawing has always used, three cells side by side
// above the hint line, and a tap on each hits that pick.
static void testBattleLayout()
{
  PpGachiBattleLayout b;
  // The CLUE: hints at size 2, picks at size 2.
  ppGachiBattleLayout(240, 240, b);
  CHECK(b.hintSize == 2 && b.hintY == 240 - 16 - 4);
  CHECK(b.pickSize == 2);
  CHECK(b.picks[0].x == 6 && b.picks[0].y == 190 && b.picks[0].w == 76 && b.picks[0].h == 24);
  CHECK(b.picks[1].x == 82 && b.picks[2].x == 158);
  // The 1.47: both at size 1, the hints inside the safe margin.
  ppGachiBattleLayout(kW, kH, b);
  CHECK(b.hintSize == 1 && b.hintY == kH - kM - 8);
  CHECK(b.pickSize == 1);
  CHECK(b.picks[0].x == 6 && b.picks[0].y == 284 && b.picks[0].w == 53 && b.picks[0].h == 16);
  for (uint8_t i = 0; i < PP_GACHI_BATTLE_PICKS; ++i) {
    CHECK(inside(b.picks[i], kW, kH, kM));
    CHECK(b.picks[i].y + b.picks[i].h <= b.hintY);
    for (uint8_t j = static_cast<uint8_t>(i + 1); j < PP_GACHI_BATTLE_PICKS; ++j) {
      CHECK(!overlap(b.picks[i], b.picks[j]));
    }
  }
  // The tap zones: a finger tall (the cell is 16), from 6 px above the cell (only 30 px
  // are left below its top) to the safe margin, each the cell's third of the width.
  for (uint8_t i = 0; i < PP_GACHI_BATTLE_PICKS; ++i) {
    const PpRect& zr = b.zones[i];
    CHECK(zr.h >= 36);
    CHECK(zr.y == 278 && zr.y + zr.h == kH - kM);
    CHECK(zr.x == b.picks[i].x && zr.w == b.picks[i].w);
    CHECK(contains(zr, b.picks[i]));
    CHECK(inside(zr, kW, kH, kM));
    for (uint8_t j = static_cast<uint8_t>(i + 1); j < PP_GACHI_BATTLE_PICKS; ++j) {
      CHECK(!overlap(zr, b.zones[j]));
    }
  }
  PpTouchZone z[PP_GACHI_BATTLE_PICKS];
  CHECK(ppGachiBattleZones(b, z) == PP_GACHI_BATTLE_PICKS);
  for (uint8_t i = 0; i < PP_GACHI_BATTLE_PICKS; ++i) {
    CHECK(sameRect(z[i], b.zones[i]));
    CHECK(z[i].id == i + 1);
    int16_t cx = static_cast<int16_t>(b.picks[i].x + b.picks[i].w / 2);
    int16_t cy = static_cast<int16_t>(b.picks[i].y + b.picks[i].h / 2);
    CHECK(ppTouchZoneAt(z, PP_GACHI_BATTLE_PICKS, cx, cy) == i + 1);
    // Just above the cell and on the hint line under it still count.
    CHECK(ppTouchZoneAt(z, PP_GACHI_BATTLE_PICKS, cx, static_cast<int16_t>(b.picks[i].y - 3)) == i + 1);
    CHECK(ppTouchZoneAt(z, PP_GACHI_BATTLE_PICKS, cx, static_cast<int16_t>(b.hintY + 2)) == i + 1);
  }
  // The sprites above, the strip over the zones and the margin below hit nothing.
  CHECK(ppTouchZoneAt(z, PP_GACHI_BATTLE_PICKS, 86, 100) == 0);
  CHECK(ppTouchZoneAt(z, PP_GACHI_BATTLE_PICKS, 86, 277) == 0);
  CHECK(ppTouchZoneAt(z, PP_GACHI_BATTLE_PICKS, 86, static_cast<int16_t>(kH - kM)) == 0);
  // A press on FIRE released on WATER is no tap on either.
  CHECK(!ppTouchSameZone(z, PP_GACHI_BATTLE_PICKS, 10, 290, 70, 290));
  CHECK(ppTouchSameZone(z, PP_GACHI_BATTLE_PICKS, 10, 290, 20, 300));
  // The CLUE (no touch, but the numbers still hold): already a finger tall below the cell.
  ppGachiBattleLayout(240, 240, b);
  CHECK(b.zones[0].y == b.picks[0].y && b.zones[0].y + b.zones[0].h == 240 && b.zones[0].h >= 36);
  CHECK(contains(b.zones[2], b.picks[2]));
}

int main()
{
  testIsTall();
  testFitsAndSafeArea();
  testTooSmall();
  testZones();
  testButtonLabels();
  testStringsFit();
  testCounters();
  testPips();
  testWaitLines();
  testTallTextSize();
  testStatusLayout();
  testButtonLive();
  testBattleLayout();
  if (failures == 0) {
    std::printf("layout: all passed\n");
  }
  return failures == 0 ? 0 : 1;
}
