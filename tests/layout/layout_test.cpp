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
#include "pp_home_condition.h"
#include "pp_home_focus.h"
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

static bool sameRect(const PpRect& a, int16_t x, int16_t y, int16_t w, int16_t h)
{
  return a.x == x && a.y == y && a.w == w && a.h == h;
}

static void testIsTall()
{
  CHECK(!ppGachiLayoutIsTall(240, 240));
  CHECK(!ppGachiLayoutIsTall(240, 200));
  CHECK(ppGachiLayoutIsTall(172, 320));
  CHECK(ppGachiLayoutIsTall(200, 250));   // exactly 5:4
  CHECK(!ppGachiLayoutIsTall(200, 249));
  PpGachiTallLayout L;
  PpGachiTallLayout M;
  CHECK(!ppGachiTallHome(240, 240, L));
  CHECK(!ppGachiTallHome(240, 200, L));
  CHECK(ppGachiTallHome(172, 320, L));
  CHECK(ppGachiTallLayout(172, 320, PP_GACHI_TALL_MARGIN, M));
  CHECK(L.scene.x == M.scene.x && L.scene.y == M.scene.y && L.scene.w == M.scene.w && L.scene.h == M.scene.h);
  CHECK(!ppGachiTallHome(60, 120, L));   // tall, but too small: the CLUE layout
}

// Every number of the design's home layout spec (frame v3), on 172 x 320 with 6 px.
static void testFrameV3Spec()
{
  PpGachiTallLayout L;
  CHECK(ppGachiTallLayout(kW, kH, kM, L));
  CHECK(sameRect(L.header, 6, 6, 160, 12));
  CHECK(L.identityX == 10);
  CHECK(L.linkRight == 132);
  CHECK(sameRect(L.bolt, 136, 6, 7, 12));
  CHECK(sameRect(L.battery, 145, 7, 18, 9));
  CHECK(sameRect(L.frame, 6, 20, 160, 175));
  CHECK(sameRect(L.scene, 8, 22, 156, 149));
  CHECK(L.feetY == 169);
  CHECK(sameRect(L.bar, 8, 171, 156, 22));
  CHECK(L.barLabel.x == 14 && L.barLabel.y == 174 && L.barLabel.h == 16);
  CHECK(sameRect(L.barTrack, 96, 178, 64, 8));
  CHECK(sameRect(L.nameRow, 10, 199, 152, 16));
  CHECK(sameRect(L.slotFeed, 6, 220, 77, 60));
  CHECK(sameRect(L.slotFight, 89, 220, 77, 60));
  CHECK(sameRect(L.counterRow, 6, 284, 160, 16));
  CHECK(sameRect(L.hintRow, 10, 302, 152, 8));
  CHECK(sameRect(L.zoneStage, 0, 18, 172, 179));
  CHECK(sameRect(L.zoneFeed, 0, 217, 86, 68));
  CHECK(sameRect(L.zoneFight, 86, 217, 86, 68));
  PpGachiSlotRows rows = ppGachiSlotRows(L.slotFeed);
  CHECK(rows.label.y == 226 && rows.track.y == 246 && rows.count.y == 262);
  PpGachiBankRows bank = ppGachiBankRows(L.slotFight);
  CHECK(bank.label.y == 226 && bank.banked.y == 240 && bank.source.y == 264);
  // The scene holds the tallest pack frame at 3x: 147 px from its top to the feet line.
  CHECK(L.feetY - L.scene.y == 147);
}

static void testFitsAndSafeArea()
{
  PpGachiTallLayout L;
  CHECK(ppGachiTallLayout(kW, kH, kM, L));
  const PpRect drawn[] = {L.header, L.bolt, L.battery, L.frame, L.scene, L.bar, L.nameRow,
                          L.slotFeed, L.slotFight, L.counterRow, L.hintRow};
  for (const PpRect& r : drawn) {
    CHECK(inside(r, kW, kH, kM));
  }
  CHECK(contains(L.frame, L.scene));
  CHECK(contains(L.frame, L.bar));
  CHECK(contains(L.bar, L.barLabel));
  CHECK(contains(L.bar, L.barTrack));
  CHECK(!overlap(L.scene, L.bar));
  CHECK(contains(L.header, L.bolt));
  const PpRect rows[] = {L.header, L.frame, L.nameRow, L.slotFeed, L.counterRow, L.hintRow};
  for (size_t i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i) {
    for (size_t j = i + 1; j < sizeof(rows) / sizeof(rows[0]); ++j) {
      CHECK(!overlap(rows[i], rows[j]));
    }
  }
  CHECK(!overlap(L.slotFeed, L.slotFight));
  CHECK(!overlap(L.bolt, L.battery));
}

static void testTooSmall()
{
  PpGachiTallLayout L;
  CHECK(!ppGachiTallLayout(172, 200, kM, L));
  CHECK(!ppGachiTallLayout(60, 320, kM, L));
  // A wider margin still fits on the 1.47.
  CHECK(ppGachiTallLayout(kW, kH, 10, L));
}

// Three zones, each at least 68 px in its smaller side; nothing on the name row or below
// the slots.
static void testZones()
{
  PpGachiTallLayout L;
  CHECK(ppGachiTallLayout(kW, kH, kM, L));
  PpTouchZone z[3];
  CHECK(ppGachiTallZones(L, z) == 3);
  CHECK(z[0].id == PP_HOME_STAGE && sameRect(z[0], L.zoneStage));
  CHECK(z[1].id == PP_HOME_FEED && sameRect(z[1], L.zoneFeed));
  CHECK(z[2].id == PP_HOME_FIGHT && sameRect(z[2], L.zoneFight));
  for (const PpTouchZone& t : z) {
    CHECK(t.w >= 68 && t.h >= 68);
  }
  CHECK(contains(L.zoneStage, L.frame));
  CHECK(contains(L.zoneFeed, L.slotFeed));
  CHECK(contains(L.zoneFight, L.slotFight));
  CHECK(ppTouchZoneAt(z, 3, 86, 100) == PP_HOME_STAGE);
  CHECK(ppTouchZoneAt(z, 3, 40, 250) == PP_HOME_FEED);
  CHECK(ppTouchZoneAt(z, 3, 130, 250) == PP_HOME_FIGHT);
  // The name row and the rows under the slots take no taps.
  for (int16_t y = 197; y < 217; ++y) {
    CHECK(ppTouchZoneAt(z, 3, 86, y) == 0);
  }
  CHECK(ppTouchZoneAt(z, 3, 86, 285) == 0);
  CHECK(ppTouchZoneAt(z, 3, 30, 305) == 0);
}

static void testSlotCount()
{
  char buf[16];
  bool full = true;
  ppGachiSlotCount(buf, sizeof(buf), PP_HOME_FEED, 3, full);
  CHECK(std::strcmp(buf, "3 BERRIES") == 0 && !full);
  ppGachiSlotCount(buf, sizeof(buf), PP_HOME_FEED, 0, full);
  CHECK(std::strcmp(buf, "0 BERRIES") == 0 && !full);
  ppGachiSlotCount(buf, sizeof(buf), PP_HOME_FEED, PP_GACHI_BERRY_CAP, full);
  CHECK(std::strcmp(buf, "10/10 FULL") == 0 && full);
  ppGachiSlotCount(buf, sizeof(buf), PP_HOME_FIGHT, 1, full);
  CHECK(std::strcmp(buf, "1 WAITING") == 0 && !full);
  ppGachiSlotCount(buf, sizeof(buf), PP_HOME_FIGHT, PP_GACHI_OPPONENT_CAP, full);
  CHECK(std::strcmp(buf, "5/5 FULL") == 0 && full);
  ppGachiSlotCount(buf, sizeof(buf), PP_HOME_STAGE, 3, full);
  CHECK(buf[0] == '\0' && !full);
  char tiny[5];
  ppGachiSlotCount(tiny, sizeof(tiny), PP_HOME_FEED, PP_GACHI_BERRY_CAP, full);
  CHECK(std::strcmp(tiny, "10/1") == 0);
}

static void testStringsFit()
{
  PpGachiTallLayout L;
  CHECK(ppGachiTallLayout(kW, kH, kM, L));
  PpGachiSlotRows rows = ppGachiSlotRows(L.slotFeed);
  // Slot labels at size 2, counts at size 1, inside a 77 px slot with its 2 px border.
  CHECK(ppGachiTextW("FIGHT", PP_GACHI_TALL_SLOT_SIZE) <= rows.label.w - 4);
  CHECK(ppGachiTextW("10/10 FULL", PP_GACHI_TALL_TRACK_SIZE) <= rows.count.w - 4);
  CHECK(ppGachiTextW("5 WAITING", PP_GACHI_TALL_TRACK_SIZE) <= rows.count.w - 4);
  // FOOD and its pips.
  CHECK(ppGachiTextW("FOOD", PP_GACHI_TALL_TRACK_SIZE) + 3 + 4 * PP_GACHI_PIP_PITCH + PP_GACHI_PIP_W <= rows.track.w - 4);
  // No pet: FROM CATCHES (72 px) in the 77 px tile.
  CHECK(ppGachiTextW("FROM CATCHES", 1) <= L.slotFight.w - 4);
  CHECK(ppGachiTextW("OPPONENTS", 1) <= L.slotFight.w - 4);
  // The bar: EVOLVE / RETIRE at size 2 left of READY.
  CHECK(L.barLabel.x + ppGachiTextW("EVOLVE", PP_GACHI_TALL_BAR_SIZE) < L.barTrack.x + L.barTrack.w -
        ppGachiTextW("READY", PP_GACHI_TALL_TRACK_SIZE));
  CHECK(L.barLabel.x + ppGachiTextW("PLAY", PP_GACHI_TALL_BAR_SIZE) < L.barTrack.x);
  CHECK(ppGachiTextW("WAITING FOR A CATCH", 1) <= L.bar.w);
  // Header: a 10 character name with its index left of the link word.
  CHECK(L.identityX + ppGachiTextW("TRAVIS 1/3", PP_GACHI_TALL_TOP_SIZE) + 6 <=
        L.linkRight - ppGachiTextW("CONNECTED", PP_GACHI_TALL_TOP_SIZE));
  // Name row: the longest critter name and a stage count at size 2.
  CHECK(ppGachiTextW("ROCKRHINO", PP_GACHI_TALL_NAME_SIZE) + 6 + ppGachiTextW("3/3", PP_GACHI_TALL_NAME_SIZE) <= L.nameRow.w);
  CHECK(ppGachiTextW("NO PET YET", PP_GACHI_TALL_NAME_SIZE) <= L.nameRow.w);
  // Counter row.
  CHECK(ppGachiTextW("sleep in 59:59", PP_GACHI_TALL_COUNTER_SIZE) <= L.counterRow.w);
  CHECK(ppGachiTextW("POKEMON FULL", PP_GACHI_TALL_CONDITION_SIZE) <= L.counterRow.w);
  CHECK(ppGachiTextW("caught 999  fled 999  spun 999", PP_GACHI_TALL_COUNTER_SIZE) > L.counterRow.w);
  // Hints.
  CHECK(ppGachiTextW("A:retire", PP_GACHI_TALL_HINT_SIZE) + 6 + ppGachiTextW("B:next", PP_GACHI_TALL_HINT_SIZE) <= L.hintRow.w);
}

static void testCounters()
{
  PpGachiTallLayout L;
  CHECK(ppGachiTallLayout(kW, kH, kM, L));
  const int16_t room = L.counterRow.w / ppGachiCharW(PP_GACHI_TALL_COUNTER_SIZE);
  char buf[40];
  // Small numbers read as on the CLUE.
  ppGachiCountersText(buf, sizeof(buf), 12, 3, 8, room);
  CHECK(std::strcmp(buf, "caught 12  fled 3  spun 8") == 0);
  ppGachiCountersText(buf, sizeof(buf), 99, 99, 99, room);
  CHECK(std::strcmp(buf, "caught 99  fled 99  spun 99") == 0 || std::strcmp(buf, "caught 99 fled 99 spun 99") == 0);
  CHECK(ppGachiTextW(buf, PP_GACHI_TALL_COUNTER_SIZE) <= L.counterRow.w);
  // Single spaces before letters.
  ppGachiCountersText(buf, sizeof(buf), 120, 30, 8, room);
  CHECK(std::strcmp(buf, "caught 120 fled 30 spun 8") == 0);
  // 999 each: the short form.
  ppGachiCountersText(buf, sizeof(buf), 999, 999, 999, room);
  CHECK(std::strcmp(buf, "C 999  F 999  S 999") == 0);
  CHECK(ppGachiTextW(buf, PP_GACHI_TALL_COUNTER_SIZE) <= L.counterRow.w);
  // The largest counts still fit.
  ppGachiCountersText(buf, sizeof(buf), 65535, 65535, 65535, room);
  CHECK(ppGachiTextW(buf, PP_GACHI_TALL_COUNTER_SIZE) <= L.counterRow.w);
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

// What can act, by state (boards 1 to 6).
static void testHomeLive()
{
  PpHomeLive l = ppHomeLive(false, false, 3, 1);   // no pet: nothing
  CHECK(!l.stage && !l.feed && !l.fight && ppHomeLiveCount(l) == 0);
  l = ppHomeLive(true, false, 3, 1);               // board 2
  CHECK(l.stage && l.feed && l.fight && ppHomeLiveCount(l) == 3);
  l = ppHomeLive(true, false, 10, 1);              // board 3: a full pantry stays live
  CHECK(l.feed);
  l = ppHomeLive(true, false, 0, 0);               // board 4: flat tiles, PLAY live
  CHECK(l.stage && !l.feed && !l.fight && ppHomeLiveCount(l) == 1);
  l = ppHomeLive(true, true, 3, 1);                // boards 5 and 6: FEED is a FULL tile
  CHECK(l.stage && !l.feed && l.fight);
  l = ppHomeLive(true, true, 3, 0);
  CHECK(l.stage && !l.feed && !l.fight);
  CHECK(!ppHomeIsLive(ppHomeLive(true, false, 3, 1), PP_HOME_NONE));
}

static void testFocus()
{
  PpHomeLive all = ppHomeLive(true, false, 3, 1);
  CHECK(ppHomeFocusStart(all) == PP_HOME_STAGE);
  CHECK(ppHomeFocusNext(PP_HOME_STAGE, all) == PP_HOME_FEED);
  CHECK(ppHomeFocusNext(PP_HOME_FEED, all) == PP_HOME_FIGHT);
  CHECK(ppHomeFocusNext(PP_HOME_FIGHT, all) == PP_HOME_STAGE);
  // Flat tiles are skipped.
  PpHomeLive noFeed = ppHomeLive(true, true, 3, 1);
  CHECK(ppHomeFocusStart(noFeed) == PP_HOME_STAGE);
  CHECK(ppHomeFocusNext(PP_HOME_STAGE, noFeed) == PP_HOME_FIGHT);
  CHECK(ppHomeFocusNext(PP_HOME_FIGHT, noFeed) == PP_HOME_STAGE);
  // One live control: B has nowhere to go.
  PpHomeLive onlyStage = ppHomeLive(true, false, 0, 0);
  CHECK(ppHomeFocusNext(PP_HOME_STAGE, onlyStage) == PP_HOME_STAGE);
  // Nothing live.
  PpHomeLive none = ppHomeLive(false, false, 0, 0);
  CHECK(ppHomeFocusStart(none) == PP_HOME_NONE);
  CHECK(ppHomeFocusNext(PP_HOME_NONE, none) == PP_HOME_NONE);
  CHECK(ppHomeFocusNext(PP_HOME_FEED, none) == PP_HOME_NONE);
  // A control that went flat under the focus: back to the start.
  CHECK(ppHomeFocusKeep(PP_HOME_FEED, onlyStage) == PP_HOME_STAGE);
  CHECK(ppHomeFocusKeep(PP_HOME_FIGHT, all) == PP_HOME_FIGHT);
  CHECK(ppHomeFocusNext(PP_HOME_FEED, noFeed) == PP_HOME_STAGE);
}

static void testWords()
{
  CHECK(std::strcmp(ppHomeStageWord(false, false), "PLAY") == 0);
  CHECK(std::strcmp(ppHomeStageWord(false, true), "PLAY") == 0);
  CHECK(std::strcmp(ppHomeStageWord(true, false), "EVOLVE") == 0);
  CHECK(std::strcmp(ppHomeStageWord(true, true), "RETIRE") == 0);
  CHECK(std::strcmp(ppHomeActionWord(PP_HOME_STAGE, false, false), "play") == 0);
  CHECK(std::strcmp(ppHomeActionWord(PP_HOME_STAGE, true, false), "evolve") == 0);
  CHECK(std::strcmp(ppHomeActionWord(PP_HOME_STAGE, true, true), "retire") == 0);
  CHECK(std::strcmp(ppHomeActionWord(PP_HOME_FEED, true, true), "feed") == 0);
  CHECK(std::strcmp(ppHomeActionWord(PP_HOME_FIGHT, false, false), "fight") == 0);
  CHECK(ppHomeActionWord(PP_HOME_NONE, false, false)[0] == '\0');
}

// A acts on the release of a short press alone.
static void testPress()
{
  PpHomePress p;
  ppHomePressReset(p);
  // Nothing without a press that may act.
  CHECK(!ppHomePressUpdate(p, false, true, false, 0));
  CHECK(!ppHomePressUpdate(p, false, false, false, 10));
  // A short tap.
  CHECK(!ppHomePressUpdate(p, true, true, false, 100));
  CHECK(!ppHomePressUpdate(p, false, true, false, 300));
  CHECK(ppHomePressUpdate(p, false, false, false, 400));
  CHECK(!ppHomePressUpdate(p, false, false, false, 410));   // once
  // Held past the limit (the reset hold included): nothing.
  CHECK(!ppHomePressUpdate(p, true, true, false, 1000));
  CHECK(!ppHomePressUpdate(p, false, true, false, 2000));
  CHECK(!ppHomePressUpdate(p, false, false, false, 2001));
  // Exactly at the limit is too long.
  CHECK(!ppHomePressUpdate(p, true, true, false, 3000));
  CHECK(!ppHomePressUpdate(p, false, false, false, 3000 + PP_HOME_PRESS_MAX_MS));
  // B joins in: a chord does nothing, even after B lets go first.
  CHECK(!ppHomePressUpdate(p, true, true, false, 5000));
  CHECK(!ppHomePressUpdate(p, false, true, true, 5100));
  CHECK(!ppHomePressUpdate(p, false, true, false, 5200));
  CHECK(!ppHomePressUpdate(p, false, false, false, 5300));
  // B already down when A went down.
  CHECK(!ppHomePressUpdate(p, true, true, true, 6000));
  CHECK(!ppHomePressUpdate(p, false, false, false, 6100));
  // A press started and released in one loop still acts.
  CHECK(ppHomePressUpdate(p, true, false, false, 7000));
  // A reset forgets a press in progress.
  CHECK(!ppHomePressUpdate(p, true, true, false, 8000));
  ppHomePressReset(p);
  CHECK(!ppHomePressUpdate(p, false, false, false, 8100));
  // millis() wrap.
  CHECK(!ppHomePressUpdate(p, true, true, false, 0xFFFFFF00u));
  CHECK(ppHomePressUpdate(p, false, false, false, 0x00000050u));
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
  // The 1.47: the triangle of big buttons (the design's numbers), hints at size 1.
  ppGachiBattleLayout(kW, kH, b);
  CHECK(b.hintSize == 1 && b.hintY == 302);
  CHECK(b.pickSize == 2);
  CHECK(b.picks[0].x == 6 && b.picks[0].y == 180 && b.picks[0].w == 77 && b.picks[0].h == 50);
  CHECK(b.picks[1].x == 89 && b.picks[1].y == 180 && b.picks[1].w == 77 && b.picks[1].h == 50);
  CHECK(b.picks[2].x == 47 && b.picks[2].y == 240 && b.picks[2].w == 78 && b.picks[2].h == 50);
  for (uint8_t i = 0; i < PP_GACHI_BATTLE_PICKS; ++i) {
    CHECK(inside(b.picks[i], kW, kH, kM));
    CHECK(b.picks[i].y + b.picks[i].h <= b.hintY);
    for (uint8_t j = static_cast<uint8_t>(i + 1); j < PP_GACHI_BATTLE_PICKS; ++j) {
      CHECK(!overlap(b.picks[i], b.picks[j]));
    }
  }
  // The tap zones: FIRE 0,176 86x60, WATER 86,176 86x60, GRASS 0,236 172x62; each at
  // least 60 px each way, holding its button.
  CHECK(b.zones[0].x == 0 && b.zones[0].y == 176 && b.zones[0].w == 86 && b.zones[0].h == 60);
  CHECK(b.zones[1].x == 86 && b.zones[1].y == 176 && b.zones[1].w == 86 && b.zones[1].h == 60);
  CHECK(b.zones[2].x == 0 && b.zones[2].y == 236 && b.zones[2].w == 172 && b.zones[2].h == 62);
  for (uint8_t i = 0; i < PP_GACHI_BATTLE_PICKS; ++i) {
    const PpRect& zr = b.zones[i];
    CHECK(zr.h >= 60 && zr.w >= 60);
    CHECK(contains(zr, b.picks[i]));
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
    // Just above the button still counts.
    CHECK(ppTouchZoneAt(z, PP_GACHI_BATTLE_PICKS, cx, static_cast<int16_t>(b.picks[i].y - 3)) == i + 1);
  }
  // The sprites above and the hint line below hit nothing.
  CHECK(ppTouchZoneAt(z, PP_GACHI_BATTLE_PICKS, 86, 100) == 0);
  CHECK(ppTouchZoneAt(z, PP_GACHI_BATTLE_PICKS, 86, 175) == 0);
  CHECK(ppTouchZoneAt(z, PP_GACHI_BATTLE_PICKS, 86, static_cast<int16_t>(b.hintY + 2)) == 0);
  // A press on FIRE released on WATER is no tap on either.
  CHECK(!ppTouchSameZone(z, PP_GACHI_BATTLE_PICKS, 10, 200, 120, 200));
  CHECK(ppTouchSameZone(z, PP_GACHI_BATTLE_PICKS, 10, 200, 20, 210));
  // The CLUE (no touch, but the numbers still hold): already a finger tall below the cell.
  ppGachiBattleLayout(240, 240, b);
  CHECK(b.zones[0].y == b.picks[0].y && b.zones[0].y + b.zones[0].h == 240 && b.zones[0].h >= 36);
  CHECK(contains(b.zones[2], b.picks[2]));
}

// Lasting conditions: set by their signal, kept until the event that clears them.
static void testConditions()
{
  PpHomeConditions c;
  ppHomeConditionsInit(c);
  CHECK(ppHomeConditionShown(c) == PP_COND_NONE);
  CHECK(std::strcmp(ppHomeConditionText(PP_COND_NONE), "") == 0);

  // Storage full: a catch or a flee clears it; a spin, a disconnect or a reconnect does not.
  CHECK(ppHomeConditionsOnEvent(c, PP_FEEDBACK_POKEMON_FULL));
  CHECK(ppHomeConditionShown(c) == PP_COND_BOX_FULL);
  CHECK(std::strcmp(ppHomeConditionText(PP_COND_BOX_FULL), "BOX FULL") == 0);
  CHECK(!ppHomeConditionsOnEvent(c, PP_FEEDBACK_POKESTOP_SPUN));
  CHECK(!ppHomeConditionsOnEvent(c, PP_FEEDBACK_DISCONNECTED));
  CHECK(!ppHomeConditionsOnEvent(c, PP_FEEDBACK_READY));
  CHECK(!ppHomeConditionsOnEvent(c, PP_FEEDBACK_POKEMON_FULL));
  CHECK(ppHomeConditionsOnEvent(c, PP_FEEDBACK_FLED));
  CHECK(ppHomeConditionShown(c) == PP_COND_NONE);
  ppHomeConditionsOnEvent(c, PP_FEEDBACK_POKEMON_FULL);
  CHECK(ppHomeConditionsOnEvent(c, PP_FEEDBACK_CAUGHT));
  CHECK(ppHomeConditionShown(c) == PP_COND_NONE);

  // No balls: only a catch clears it, a flee does not.
  CHECK(ppHomeConditionsOnEvent(c, PP_FEEDBACK_BALLS_EMPTY));
  CHECK(ppHomeConditionShown(c) == PP_COND_NO_BALLS);
  CHECK(std::strcmp(ppHomeConditionText(PP_COND_NO_BALLS), "NO BALLS") == 0);
  CHECK(!ppHomeConditionsOnEvent(c, PP_FEEDBACK_FLED));
  CHECK(ppHomeConditionShown(c) == PP_COND_NO_BALLS);

  // Both: storage full shows first; a flee leaves no balls showing.
  CHECK(ppHomeConditionsOnEvent(c, PP_FEEDBACK_POKEMON_FULL));
  CHECK(ppHomeConditionShown(c) == PP_COND_BOX_FULL);
  CHECK(ppHomeConditionsOnEvent(c, PP_FEEDBACK_FLED));
  CHECK(ppHomeConditionShown(c) == PP_COND_NO_BALLS);
  CHECK(ppHomeConditionsOnEvent(c, PP_FEEDBACK_CAUGHT));
  CHECK(ppHomeConditionShown(c) == PP_COND_NONE);

  // The ambiguous signals are not conditions.
  CHECK(!ppHomeConditionsOnEvent(c, PP_FEEDBACK_BAG_FULL));
  CHECK(!ppHomeConditionsOnEvent(c, PP_FEEDBACK_STORAGE_FULL));

  // The bag: three turned-down spins in a row make it a guess; a working spin clears it.
  CHECK(!ppHomeConditionsOnEvent(c, PP_FEEDBACK_SPIN_FAILED));
  CHECK(!ppHomeConditionsOnEvent(c, PP_FEEDBACK_SPIN_FAILED));
  CHECK(!ppHomeConditionsOnEvent(c, PP_FEEDBACK_POKESTOP_SPUN));
  CHECK(!ppHomeConditionsOnEvent(c, PP_FEEDBACK_SPIN_FAILED));
  CHECK(!ppHomeConditionsOnEvent(c, PP_FEEDBACK_SPIN_FAILED));
  CHECK(!ppHomeConditionsOnEvent(c, PP_FEEDBACK_CAUGHT));   // a catch does not reset the run
  CHECK(ppHomeConditionsOnEvent(c, PP_FEEDBACK_SPIN_FAILED));
  CHECK(ppHomeConditionShown(c) == PP_COND_BAG_FULL);
  CHECK(std::strcmp(ppHomeConditionText(PP_COND_BAG_FULL), "BAG FULL?") == 0);
  CHECK(!ppHomeConditionsOnEvent(c, PP_FEEDBACK_SPIN_FAILED));
  CHECK(!ppHomeConditionsOnEvent(c, PP_FEEDBACK_DISCONNECTED));
  // The certain ones show over it, and it is back when they clear.
  CHECK(ppHomeConditionsOnEvent(c, PP_FEEDBACK_POKEMON_FULL));
  CHECK(ppHomeConditionShown(c) == PP_COND_BOX_FULL);
  CHECK(ppHomeConditionsOnEvent(c, PP_FEEDBACK_FLED));
  CHECK(ppHomeConditionShown(c) == PP_COND_BAG_FULL);
  CHECK(ppHomeConditionsOnEvent(c, PP_FEEDBACK_POKESTOP_SPUN));
  CHECK(ppHomeConditionShown(c) == PP_COND_NONE);
  CHECK(!ppHomeConditionsOnEvent(c, PP_FEEDBACK_SPIN_FAILED));
  // A full bag as logged: every stop ends in stop-passed; mixed with turned-down spins too.
  ppHomeConditionsOnEvent(c, PP_FEEDBACK_POKESTOP_SPUN);
  CHECK(!ppHomeConditionsOnEvent(c, PP_FEEDBACK_POKESTOP_NEARBY));
  CHECK(!ppHomeConditionsOnEvent(c, PP_FEEDBACK_STOP_PASSED));
  CHECK(!ppHomeConditionsOnEvent(c, PP_FEEDBACK_POKESTOP_NEARBY));
  CHECK(!ppHomeConditionsOnEvent(c, PP_FEEDBACK_SPIN_FAILED));
  CHECK(!ppHomeConditionsOnEvent(c, PP_FEEDBACK_POKESTOP_NEARBY));
  CHECK(ppHomeConditionsOnEvent(c, PP_FEEDBACK_STOP_PASSED));
  CHECK(ppHomeConditionShown(c) == PP_COND_BAG_FULL);
  CHECK(ppHomeConditionsOnEvent(c, PP_FEEDBACK_POKESTOP_SPUN));

  // Every condition line fits the counter row at the condition size.
  PpGachiTallLayout L;
  CHECK(ppGachiTallHome(172, 320, L));
  CHECK(ppGachiTextW(ppHomeConditionText(PP_COND_BOX_FULL), PP_GACHI_TALL_CONDITION_SIZE) <= L.counterRow.w);
  CHECK(ppGachiTextW(ppHomeConditionText(PP_COND_NO_BALLS), PP_GACHI_TALL_CONDITION_SIZE) <= L.counterRow.w);
  CHECK(ppGachiTextW(ppHomeConditionText(PP_COND_BAG_FULL), PP_GACHI_TALL_CONDITION_SIZE) <= L.counterRow.w);
}

static void testCountdownText()
{
  char buf[20];
  ppHomeCountdownText(buf, sizeof(buf), 299);
  CHECK(std::strcmp(buf, "OFF IN 4:59") == 0);
  ppHomeCountdownText(buf, sizeof(buf), 5);
  CHECK(std::strcmp(buf, "OFF IN 0:05") == 0);
  ppHomeCountdownText(buf, sizeof(buf), 0);
  CHECK(std::strcmp(buf, "OFF IN 0:00") == 0);
  // The longest a countdown can read still fits the counter row at the condition size.
  ppHomeCountdownText(buf, sizeof(buf), 99 * 60 + 59);
  CHECK(std::strcmp(buf, "OFF IN 99:59") == 0);
  PpGachiTallLayout L;
  CHECK(ppGachiTallHome(172, 320, L));
  CHECK(ppGachiTextW(buf, PP_GACHI_TALL_CONDITION_SIZE) <= L.counterRow.w);
  // A short buffer is cut, never overrun.
  char tiny[4];
  ppHomeCountdownText(tiny, sizeof(tiny), 299);
  CHECK(std::strlen(tiny) == 3);
}

int main()
{
  testIsTall();
  testFrameV3Spec();
  testFitsAndSafeArea();
  testTooSmall();
  testZones();
  testSlotCount();
  testStringsFit();
  testCounters();
  testPips();
  testTallTextSize();
  testStatusLayout();
  testHomeLive();
  testFocus();
  testWords();
  testPress();
  testConditions();
  testCountdownText();
  testBattleLayout();
  if (failures == 0) {
    std::printf("layout: all passed\n");
  }
  return failures == 0 ? 0 : 1;
}
