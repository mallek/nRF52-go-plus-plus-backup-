#include "pp_gachi_layout.h"

#include <stdio.h>
#include <string.h>

#include "pp_gachi_tuning.h"

namespace {

static constexpr int16_t kGap = 4;           // between the blocks of the text status layout
static constexpr int16_t kButtonH = 36;      // a finger

int16_t lineH(uint8_t size)
{
  return static_cast<int16_t>(8 * size);
}

PpRect rect(int16_t x, int16_t y, int16_t w, int16_t h)
{
  PpRect r;
  r.x = x;
  r.y = y;
  r.w = w;
  r.h = h;
  return r;
}

void zone(PpTouchZone& z, const PpRect& r, uint8_t id)
{
  z.x = r.x;
  z.y = r.y;
  z.w = r.w;
  z.h = r.h;
  z.id = id;
}

// Copies at most `room` characters of s into buf (cap bytes), always terminated.
void copyCut(char* buf, size_t cap, const char* s, int16_t room)
{
  if (cap == 0) {
    return;
  }
  size_t n = strlen(s);
  if (room >= 0 && n > static_cast<size_t>(room)) {
    n = static_cast<size_t>(room);
  }
  if (n > cap - 1) {
    n = cap - 1;
  }
  memcpy(buf, s, n);
  buf[n] = '\0';
}

}  // namespace

int16_t ppGachiTextW(const char* s, uint8_t size)
{
  return static_cast<int16_t>(strlen(s) * ppGachiCharW(size));
}

bool ppGachiLayoutIsTall(int16_t w, int16_t h)
{
  return w > 0 && static_cast<int32_t>(h) * 4 >= static_cast<int32_t>(w) * 5;
}

bool ppGachiTallLayout(int16_t w, int16_t h, int16_t margin, PpGachiTallLayout& out)
{
  // Frame v3. Every number below is the design's layout spec on 172 x 320 with a 6 px
  // margin; the rows are stacked from both ends so the scene takes what is left.
  static constexpr int16_t kHeaderH = 12;
  static constexpr int16_t kTextInset = 4;     // identity, name and hints sit this far in from the margin
  static constexpr int16_t kFrameEdge = 2;     // the frame's line
  static constexpr int16_t kBarH = 22;
  static constexpr int16_t kNameH = 16;
  static constexpr int16_t kSlotH = 60;
  static constexpr int16_t kSlotGap = 6;
  static constexpr int16_t kCounterH = 16;
  static constexpr int16_t kHintH = 8;
  static constexpr int16_t kSceneMinH = 96;
  const int16_t innerW = static_cast<int16_t>(w - 2 * margin);
  if (margin < 0 || innerW < 2 * ppGachiTextW("FIGHT", PP_GACHI_TALL_SLOT_SIZE) + kSlotGap + 8) {
    return false;
  }

  // Header: identity left; link word, bolt and battery from the right.
  out.header = rect(margin, margin, innerW, kHeaderH);
  out.identityX = static_cast<int16_t>(margin + kTextInset);
  out.battery = rect(static_cast<int16_t>(w - margin - 3 - PP_GACHI_TALL_BATTERY_W), static_cast<int16_t>(margin + 1),
                     PP_GACHI_TALL_BATTERY_W, PP_GACHI_TALL_BATTERY_H);
  out.bolt = rect(static_cast<int16_t>(out.battery.x - 2 - PP_GACHI_TALL_BOLT_W), margin, PP_GACHI_TALL_BOLT_W,
                  PP_GACHI_TALL_BOLT_H);
  out.linkRight = static_cast<int16_t>(out.bolt.x - 4);

  // From the bottom up: hints, counters, the two slots, the name row.
  out.hintRow = rect(static_cast<int16_t>(margin + kTextInset), static_cast<int16_t>(h - margin - 4 - kHintH),
                     static_cast<int16_t>(innerW - 2 * kTextInset), kHintH);
  out.counterRow = rect(margin, static_cast<int16_t>(out.hintRow.y - 2 - kCounterH), innerW, kCounterH);
  const int16_t slotY = static_cast<int16_t>(out.counterRow.y - 4 - kSlotH);
  const int16_t slotW = static_cast<int16_t>((innerW - kSlotGap) / 2);
  out.slotFeed = rect(margin, slotY, slotW, kSlotH);
  out.slotFight = rect(static_cast<int16_t>(margin + innerW - slotW), slotY, slotW, kSlotH);
  out.nameRow = rect(static_cast<int16_t>(margin + kTextInset), static_cast<int16_t>(slotY - 5 - kNameH),
                     static_cast<int16_t>(innerW - 2 * kTextInset), kNameH);

  // The frame fills the rest: the scene on top, the action bar under it.
  const int16_t frameY = static_cast<int16_t>(out.header.y + out.header.h + 2);
  out.frame = rect(margin, frameY, innerW, static_cast<int16_t>(out.nameRow.y - 4 - frameY));
  out.scene = rect(static_cast<int16_t>(margin + kFrameEdge), static_cast<int16_t>(frameY + kFrameEdge),
                   static_cast<int16_t>(innerW - 2 * kFrameEdge),
                   static_cast<int16_t>(out.frame.h - 2 * kFrameEdge - kBarH));
  out.feetY = static_cast<int16_t>(out.scene.y + out.scene.h - PP_GACHI_TALL_FEET_INSET);
  out.bar = rect(out.scene.x, static_cast<int16_t>(out.scene.y + out.scene.h), out.scene.w, kBarH);
  out.barLabel = rect(static_cast<int16_t>(out.bar.x + 6), static_cast<int16_t>(out.bar.y + 3),
                      static_cast<int16_t>(out.bar.w - 12), 16);
  const int16_t trackW = static_cast<int16_t>(ppGachiTextW("JOY", PP_GACHI_TALL_TRACK_SIZE) + 3 +
                                              (PP_GACHI_TRACK_PIPS - 1) * PP_GACHI_PIP_PITCH + PP_GACHI_PIP_W);
  out.barTrack = rect(static_cast<int16_t>(out.bar.x + out.bar.w - 4 - trackW), static_cast<int16_t>(out.bar.y + 7),
                      trackW, 8);

  // Touch zones: the stage reaches 2 px around the frame; the slots split the width and
  // run from just above them to the counter row, so a thumb between them still lands.
  out.zoneStage = rect(0, static_cast<int16_t>(out.frame.y - 2), w, static_cast<int16_t>(out.frame.h + 4));
  const int16_t zoneY = static_cast<int16_t>(slotY - 3);
  const int16_t zoneH = static_cast<int16_t>(out.counterRow.y + 1 - zoneY);
  out.zoneFeed = rect(0, zoneY, static_cast<int16_t>(w / 2), zoneH);
  out.zoneFight = rect(static_cast<int16_t>(w / 2), zoneY, static_cast<int16_t>(w - w / 2), zoneH);
  return out.scene.h >= kSceneMinH;
}

bool ppGachiTallHome(int16_t w, int16_t h, PpGachiTallLayout& out)
{
  return ppGachiLayoutIsTall(w, h) && ppGachiTallLayout(w, h, PP_GACHI_TALL_MARGIN, out);
}

PpGachiSlotRows ppGachiSlotRows(const PpRect& slot)
{
  PpGachiSlotRows r;
  r.label = rect(slot.x, static_cast<int16_t>(slot.y + 6), slot.w, 16);
  r.track = rect(slot.x, static_cast<int16_t>(slot.y + 26), slot.w, 8);
  r.count = rect(slot.x, static_cast<int16_t>(slot.y + 42), slot.w, 8);
  return r;
}

PpGachiBankRows ppGachiBankRows(const PpRect& slot)
{
  PpGachiBankRows r;
  r.label = rect(slot.x, static_cast<int16_t>(slot.y + 6), slot.w, 8);
  r.banked = rect(slot.x, static_cast<int16_t>(slot.y + 20), slot.w, 16);
  r.source = rect(slot.x, static_cast<int16_t>(slot.y + 44), slot.w, 8);
  return r;
}

uint8_t ppGachiTallZones(const PpGachiTallLayout& layout, PpTouchZone out[3])
{
  zone(out[0], layout.zoneStage, PP_HOME_STAGE);
  zone(out[1], layout.zoneFeed, PP_HOME_FEED);
  zone(out[2], layout.zoneFight, PP_HOME_FIGHT);
  return 3;
}

uint8_t ppGachiTrackPips(uint8_t value, uint8_t need)
{
  if (need == 0) {
    return 0;
  }
  if (value >= need) {
    return PP_GACHI_TRACK_PIPS;
  }
  uint16_t pips = static_cast<uint16_t>(value) * PP_GACHI_TRACK_PIPS / need;
  if (value > 0 && pips == 0) {
    pips = 1;
  }
  if (pips >= PP_GACHI_TRACK_PIPS) {
    pips = PP_GACHI_TRACK_PIPS - 1;
  }
  return static_cast<uint8_t>(pips);
}

void ppGachiSlotCount(char* buf, size_t cap, PpHomeCtl slot, uint8_t count, bool& full)
{
  char text[16];
  full = false;
  if (slot == PP_HOME_FEED) {
    full = count >= PP_GACHI_BERRY_CAP;
    if (full) {
      snprintf(text, sizeof(text), "%u/%u FULL", static_cast<unsigned>(count), static_cast<unsigned>(PP_GACHI_BERRY_CAP));
    } else {
      snprintf(text, sizeof(text), "%u BERRIES", static_cast<unsigned>(count));
    }
  } else if (slot == PP_HOME_FIGHT) {
    full = count >= PP_GACHI_OPPONENT_CAP;
    if (full) {
      snprintf(text, sizeof(text), "%u/%u FULL", static_cast<unsigned>(count),
               static_cast<unsigned>(PP_GACHI_OPPONENT_CAP));
    } else {
      snprintf(text, sizeof(text), "%u WAITING", static_cast<unsigned>(count));
    }
  } else {
    text[0] = '\0';
  }
  copyCut(buf, cap, text, -1);
}

void ppGachiCountersText(char* buf, size_t cap, unsigned caught, unsigned fled, unsigned spun, int16_t maxChars)
{
  static const char* const kFormats[] = {
      "caught %u  fled %u  spun %u",
      "caught %u fled %u spun %u",
      "C %u  F %u  S %u",
      "C %u F %u S %u",
  };
  if (maxChars < 0) {
    maxChars = 0;
  }
  char text[48];
  for (const char* format : kFormats) {
    int n = snprintf(text, sizeof(text), format, caught, fled, spun);
    if (n >= 0 && n <= maxChars) {
      copyCut(buf, cap, text, maxChars);
      return;
    }
  }
  copyCut(buf, cap, text, maxChars);   // the last, shortest form, cut
}

uint8_t ppTallTextSize(const char* s, int16_t roomW, int16_t roomH, uint8_t maxSize)
{
  for (uint8_t size = maxSize; size > 1; --size) {
    if (ppGachiTextW(s, size) <= roomW && lineH(size) <= roomH) {
      return size;
    }
  }
  return 1;
}

void ppGachiBattleLayout(int16_t w, int16_t h, PpGachiBattleLayout& out)
{
  // The PokeGachi drawing's side margin (kMargin in pp_gachi_ui.cpp) and its large
  // text: 12 px a character at size 2.
  static constexpr int16_t kSide = 6;
  static constexpr int16_t kBigChar = 12;
  int16_t hintChars = static_cast<int16_t>(strlen(PP_GACHI_BATTLE_HINT_LEFT) + strlen(PP_GACHI_BATTLE_HINT_RIGHT) + 1);
  out.hintSize = (hintChars * kBigChar <= w - 2 * kSide) ? 2 : 1;
  // A tall screen keeps the hints inside its safe margin.
  bool tall = ppGachiLayoutIsTall(w, h);
  if (tall) {
    // The triangle: two 50 px rows of buttons, 10 px apart, 12 px above the hints.
    static constexpr int16_t kBtnH = 50;
    static constexpr int16_t kRowGap = 10;
    static constexpr int16_t kPairGap = 6;
    const int16_t m = PP_GACHI_TALL_MARGIN;
    out.hintSize = 1;
    out.pickSize = 2;
    out.hintY = static_cast<int16_t>(h - m - 4 - 8);
    const int16_t lowY = static_cast<int16_t>(out.hintY - 12 - kBtnH);
    const int16_t highY = static_cast<int16_t>(lowY - kRowGap - kBtnH);
    const int16_t pairW = static_cast<int16_t>((w - 2 * m - kPairGap) / 2);
    const int16_t lowW = static_cast<int16_t>(pairW + 1);
    out.picks[0] = rect(m, highY, pairW, kBtnH);
    out.picks[1] = rect(static_cast<int16_t>(w - m - pairW), highY, pairW, kBtnH);
    out.picks[2] = rect(static_cast<int16_t>((w - lowW) / 2), lowY, lowW, kBtnH);
    const int16_t zoneTop = static_cast<int16_t>(highY - 4);
    const int16_t zoneMid = static_cast<int16_t>(lowY - 4);
    out.zones[0] = rect(0, zoneTop, static_cast<int16_t>(w / 2), static_cast<int16_t>(zoneMid - zoneTop));
    out.zones[1] = rect(static_cast<int16_t>(w / 2), zoneTop, static_cast<int16_t>(w - w / 2), static_cast<int16_t>(zoneMid - zoneTop));
    out.zones[2] = rect(0, zoneMid, w, static_cast<int16_t>(out.hintY - 4 - zoneMid));
    return;
  }
  out.hintY = static_cast<int16_t>(tall ? h - PP_GACHI_TALL_MARGIN - 8 * out.hintSize : h - 8 * out.hintSize - 4);
  int16_t cellW = static_cast<int16_t>((w - 2 * kSide) / 3);
  out.pickSize = (5 * kBigChar <= cellW - 4) ? 2 : 1;
  int16_t cellH = static_cast<int16_t>(8 * out.pickSize + 8);
  int16_t rowY = static_cast<int16_t>(out.hintY - cellH - 6);
  // The tap zones: down to the bottom edge (the safe margin on a tall screen),
  // starting higher than the cell when that leaves less than a finger.
  int16_t zoneBottom = static_cast<int16_t>(tall ? h - PP_GACHI_TALL_MARGIN : h);
  int16_t zoneTop = rowY;
  if (zoneBottom - zoneTop < kButtonH) {
    zoneTop = static_cast<int16_t>(zoneBottom - kButtonH);
  }
  for (uint8_t i = 0; i < PP_GACHI_BATTLE_PICKS; ++i) {
    out.picks[i] = rect(static_cast<int16_t>(kSide + i * cellW), rowY, cellW, cellH);
    out.zones[i] = rect(out.picks[i].x, zoneTop, cellW, static_cast<int16_t>(zoneBottom - zoneTop));
  }
}

uint8_t ppGachiBattleZones(const PpGachiBattleLayout& layout, PpTouchZone out[PP_GACHI_BATTLE_PICKS])
{
  for (uint8_t i = 0; i < PP_GACHI_BATTLE_PICKS; ++i) {
    zone(out[i], layout.zones[i], static_cast<uint8_t>(i + 1));
  }
  return PP_GACHI_BATTLE_PICKS;
}

bool ppStatusTallLayout(int16_t w, int16_t h, int16_t margin, PpStatusTallLayout& out)
{
  static constexpr int16_t kNameH = 80;        // the name's area: size 6 with room around it
  static constexpr int16_t kSleepLineGap = 4;  // between "sleep in" and the time
  const int16_t x0 = margin;
  const int16_t y0 = margin;
  const int16_t innerW = static_cast<int16_t>(w - 2 * margin);
  const int16_t bottom = static_cast<int16_t>(h - margin);
  if (margin < 0 || innerW < ppGachiTextW("DISCONNECTED", PP_STATUS_TALL_LINK_SIZE)) {
    return false;
  }

  const int16_t headerH = lineH(PP_STATUS_TALL_HEADER_SIZE);
  out.battery = rect(static_cast<int16_t>(x0 + innerW - PP_GACHI_BATTERY_ICON_W), y0, PP_GACHI_BATTERY_ICON_W,
                     PP_GACHI_BATTERY_ICON_H);
  out.header = rect(x0, y0, static_cast<int16_t>(innerW - PP_GACHI_BATTERY_ICON_W - kGap), headerH);
  out.name = rect(x0, static_cast<int16_t>(y0 + headerH + kGap), innerW, kNameH);

  // From the bottom up: the two hint lines.
  const int16_t hintH = lineH(PP_STATUS_TALL_HINT_SIZE);
  out.hintsBottom = rect(x0, static_cast<int16_t>(bottom - hintH), innerW, hintH);
  out.hintsTop = rect(x0, static_cast<int16_t>(out.hintsBottom.y - kGap - hintH), innerW, hintH);

  // The band between the name and the hints, its five blocks spread evenly in it.
  const int16_t bandY = static_cast<int16_t>(out.name.y + out.name.h + kGap);
  out.band = rect(x0, bandY, innerW, static_cast<int16_t>(out.hintsTop.y - kGap - bandY));
  const int16_t linkH = lineH(PP_STATUS_TALL_LINK_SIZE);
  const int16_t sleepH = lineH(PP_STATUS_TALL_SLEEP_SIZE);
  const int16_t countersH = lineH(PP_STATUS_TALL_COUNTERS_SIZE);
  const int16_t eventH = lineH(PP_STATUS_TALL_EVENT_SIZE);
  const int16_t content = static_cast<int16_t>(linkH + 2 * sleepH + kSleepLineGap + countersH + eventH);
  const int16_t gap = static_cast<int16_t>((out.band.h - content) / 5);
  if (gap < 2) {
    return false;
  }
  int16_t y = static_cast<int16_t>(bandY + gap);
  out.link = rect(x0, y, innerW, linkH);
  y = static_cast<int16_t>(y + linkH + gap);
  out.sleepWord = rect(x0, y, innerW, sleepH);
  y = static_cast<int16_t>(y + sleepH + kSleepLineGap);
  out.sleepTime = rect(x0, y, innerW, sleepH);
  y = static_cast<int16_t>(y + sleepH + gap);
  out.counters = rect(x0, y, innerW, countersH);
  y = static_cast<int16_t>(y + countersH + gap);
  out.event = rect(x0, y, innerW, eventH);
  return true;
}

bool ppStatusTallScreen(int16_t w, int16_t h, PpStatusTallLayout& out)
{
  return ppGachiLayoutIsTall(w, h) && ppStatusTallLayout(w, h, PP_GACHI_TALL_MARGIN, out);
}
