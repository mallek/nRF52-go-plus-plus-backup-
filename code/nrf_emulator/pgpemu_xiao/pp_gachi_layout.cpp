#include "pp_gachi_layout.h"

#include <stdio.h>
#include <string.h>

#include "pp_gachi_tuning.h"

namespace {

static constexpr int16_t kGap = 4;           // between the blocks of the layout
static constexpr int16_t kTopLineGap = 2;    // between the two lines of the top bar
static constexpr int16_t kButtonH = 36;      // a finger
static constexpr int16_t kButtonPad = 8;     // the longest label plus this is the button width
static constexpr int16_t kStageMinH = 96;    // below this the layout does not fit
static constexpr int16_t kPipMinPitch = 4;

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
  const int16_t x0 = margin;
  const int16_t y0 = margin;
  const int16_t innerW = static_cast<int16_t>(w - 2 * margin);
  const int16_t bottom = static_cast<int16_t>(h - margin);
  const int16_t topLine = lineH(PP_GACHI_TALL_TOP_SIZE);
  const int16_t buttonW = static_cast<int16_t>(ppGachiTextW("FULL 10/10", PP_GACHI_TALL_BUTTON_SIZE) + kButtonPad);
  const int16_t trackW = static_cast<int16_t>(innerW - buttonW - kGap);
  const int16_t trackMinW = static_cast<int16_t>(ppGachiTextW("FOOD", PP_GACHI_TALL_TRACK_SIZE) + kGap +
                                                 PP_GACHI_TRACK_PIPS * kPipMinPitch);
  if (margin < 0 || trackW < trackMinW) {
    return false;
  }

  // Top bar: identity and battery on the first line, the link word on the second.
  out.topBar = rect(x0, y0, innerW, static_cast<int16_t>(2 * topLine + kTopLineGap));
  out.battery = rect(static_cast<int16_t>(x0 + innerW - PP_GACHI_BATTERY_ICON_W), y0, PP_GACHI_BATTERY_ICON_W,
                     PP_GACHI_BATTERY_ICON_H);
  out.identity = rect(x0, y0, static_cast<int16_t>(innerW - PP_GACHI_BATTERY_ICON_W - kGap), topLine);
  out.linkWord = rect(x0, static_cast<int16_t>(y0 + topLine + kTopLineGap), innerW, topLine);

  // From the bottom up: the bottom line, the three track rows with their buttons, the name.
  const int16_t bottomH = lineH(PP_GACHI_TALL_BOTTOM_SIZE);
  out.bottomLine = rect(x0, static_cast<int16_t>(bottom - bottomH), innerW, bottomH);
  const int16_t rowsY = static_cast<int16_t>(out.bottomLine.y - kGap - (3 * kButtonH + 2 * kGap));
  PpRect* tracks[3] = {&out.trackFood, &out.trackJoy, &out.trackXp};
  PpRect* buttons[3] = {&out.feed, &out.play, &out.battle};
  for (int16_t i = 0; i < 3; ++i) {
    int16_t y = static_cast<int16_t>(rowsY + i * (kButtonH + kGap));
    *tracks[i] = rect(x0, y, trackW, kButtonH);
    *buttons[i] = rect(static_cast<int16_t>(x0 + innerW - buttonW), y, buttonW, kButtonH);
  }
  const int16_t nameH = lineH(PP_GACHI_TALL_NAME_SIZE);
  out.nameLine = rect(x0, static_cast<int16_t>(rowsY - kGap - nameH), innerW, nameH);

  // The stage takes what is left between the top bar and the name.
  const int16_t stageY = static_cast<int16_t>(out.topBar.y + out.topBar.h + kGap);
  out.stage = rect(x0, stageY, innerW, static_cast<int16_t>(out.nameLine.y - kGap - stageY));

  // The no-pet text: one small line reaching up into the gap over the name line,
  // the other down into the gap under it, so there are clear rows between them.
  const int16_t waitH = lineH(1);
  out.waitUpper = rect(x0, static_cast<int16_t>(out.nameLine.y - kGap / 2), innerW, waitH);
  out.waitLower = rect(x0, static_cast<int16_t>(out.nameLine.y + out.nameLine.h + kGap / 2 - waitH), innerW, waitH);
  return out.stage.h >= kStageMinH;
}

bool ppGachiTallHome(int16_t w, int16_t h, PpGachiTallLayout& out)
{
  return ppGachiLayoutIsTall(w, h) && ppGachiTallLayout(w, h, PP_GACHI_TALL_MARGIN, out);
}

uint8_t ppGachiTallZones(const PpGachiTallLayout& layout, PpTouchZone out[4])
{
  zone(out[0], layout.feed, PP_TOUCH_FEED);
  zone(out[1], layout.play, PP_TOUCH_PLAY);
  zone(out[2], layout.battle, PP_TOUCH_BATTLE);
  zone(out[3], layout.stage, PP_TOUCH_PET);
  return 4;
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

void ppGachiTallButtonLabel(char* buf, size_t cap, PpGachiTouchId id, uint8_t count)
{
  char text[16];
  if (id == PP_TOUCH_FEED) {
    if (count >= PP_GACHI_BERRY_CAP) {
      snprintf(text, sizeof(text), "FULL %u/%u", static_cast<unsigned>(count), static_cast<unsigned>(PP_GACHI_BERRY_CAP));
    } else {
      snprintf(text, sizeof(text), "FEED %u", static_cast<unsigned>(count));
    }
  } else if (id == PP_TOUCH_BATTLE) {
    if (count >= PP_GACHI_OPPONENT_CAP) {
      snprintf(text, sizeof(text), "FULL %u/%u", static_cast<unsigned>(count),
               static_cast<unsigned>(PP_GACHI_OPPONENT_CAP));
    } else {
      snprintf(text, sizeof(text), "BATTLE %u", static_cast<unsigned>(count));
    }
  } else if (id == PP_TOUCH_PLAY) {
    snprintf(text, sizeof(text), "PLAY");
  } else {
    text[0] = '\0';
  }
  copyCut(buf, cap, text, -1);
}

bool ppGachiTallButtonLive(PpGachiTouchId id, bool hasPet)
{
  if (id == PP_TOUCH_PET) {
    return true;
  }
  if (id == PP_TOUCH_FEED || id == PP_TOUCH_PLAY || id == PP_TOUCH_BATTLE) {
    return hasPet;
  }
  return false;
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
