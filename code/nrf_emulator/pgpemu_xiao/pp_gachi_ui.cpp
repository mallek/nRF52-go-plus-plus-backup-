#include "pp_gachi_ui.h"

#if PP_HAS_DISPLAY

#include <string.h>

#include "pp_gachi_sprites.h"
#include "pp_gachi_stage_draw.h"
#include "pp_gachi_tuning.h"
#include "pp_home_focus.h"

namespace {

static constexpr int16_t kMargin = 6;
static constexpr int16_t kTopY = 4;          // small top line
static constexpr int16_t kBigChar = 12;      // text size 2: 12 x 16
static constexpr int16_t kSmallChar = 6;     // text size 1: 6 x 8
static constexpr int16_t kCardBoxY = 10;     // top of a card's sprite area

static constexpr uint16_t kRed = 0xF800;
static constexpr uint16_t kGreen = 0x07E0;
static constexpr uint16_t kYellow = 0xFFE0;

int16_t charW(uint8_t size)
{
  return static_cast<int16_t>(6 * size);
}

int16_t minI(int16_t a, int16_t b)
{
  return a < b ? a : b;
}

// Prints at most maxChars characters of s, so a long text is cut, never wrapped.
void printCut(Adafruit_GFX& gfx, int16_t x, int16_t y, const char* s, int16_t maxChars, uint8_t size, uint16_t color)
{
  if (maxChars <= 0) {
    return;
  }
  gfx.setTextSize(size);
  gfx.setTextColor(color);
  gfx.setCursor(x, y);
  for (int16_t i = 0; i < maxChars && s[i] != '\0'; ++i) {
    gfx.write(static_cast<uint8_t>(s[i]));
  }
}

int16_t cutLen(const char* s, int16_t maxChars)
{
  int16_t len = static_cast<int16_t>(strlen(s));
  if (maxChars < 0) {
    return 0;
  }
  return len < maxChars ? len : maxChars;
}

// Text size 2 when every given text fits in maxW at that size, else size 1.
uint8_t fitSize(int16_t maxW, const char* a, const char* b)
{
  int16_t la = static_cast<int16_t>(strlen(a));
  int16_t lb = b != nullptr ? static_cast<int16_t>(strlen(b)) : 0;
  int16_t longest = la > lb ? la : lb;
  return (longest * kBigChar <= maxW) ? 2 : 1;
}

// Centred in the width w and cut to maxW.
void printCentered(Adafruit_GFX& gfx, int16_t w, int16_t y, const char* s, uint8_t size, uint16_t color)
{
  int16_t room = w - 2 * kMargin;
  int16_t n = cutLen(s, room / charW(size));
  printCut(gfx, (w - n * charW(size)) / 2, y, s, n, size, color);
}

// Small append helpers for building a line in a fixed buffer.
void putStr(char* buf, int16_t cap, int16_t& pos, const char* s)
{
  while (*s != '\0' && pos < cap - 1) {
    buf[pos++] = *s++;
  }
  buf[pos] = '\0';
}

void putUint(char* buf, int16_t cap, int16_t& pos, unsigned v)
{
  char tmp[6];
  int16_t n = 0;
  do {
    tmp[n++] = static_cast<char>('0' + (v % 10));
    v /= 10;
  } while (v != 0 && n < 5);
  while (n > 0 && pos < cap - 1) {
    buf[pos++] = tmp[--n];
  }
  buf[pos] = '\0';
}

// The empty, open ball centred in a box, sized as in step 1.
void drawBoxedBall(Adafruit_GFX& gfx, int16_t x, int16_t y, int16_t boxW, int16_t boxH)
{
  int16_t r = boxH * 10 / 28;
  int16_t rw = boxW * 10 / 30;
  if (rw < r) {
    r = rw;
  }
  if (r < 6) {
    r = 6;
  }
  int16_t ey = y + (boxH - r * 25 / 10) / 2 + r * 15 / 10;   // equator of the lower half
  ppGachiDrawEmptyBall(gfx, x + boxW / 2, ey + r, r);
}

// Scale and ground point for a sprite in a box: the scale fits every animation in
// `anims` (Idle always), and the Idle frame's crop is centred in the box. Frames of
// other animations stand on the same ground point, so nothing jumps between them.
// False when the sprite cannot be drawn in the box.
bool spriteAnchor(const PpGachiSprite* spr, const PpGachiAnim* other, int16_t x, int16_t y, int16_t boxW, int16_t boxH,
                  uint8_t& scale, int16_t& cx, int16_t& groundY)
{
  const PpGachiAnim* idle = ppGachiSpriteAnim(spr, PP_SANIM_IDLE);
  uint8_t s = ppGachiSpriteScale(spr, boxW, boxH);
  if (idle == nullptr || s == 0) {
    return false;
  }
  if (other != nullptr && other != idle) {
    while (s > 1 && (other->w * s > boxW || other->h * s > boxH)) {
      --s;
    }
  }
  scale = s;
  int16_t left = x + (boxW - idle->w * s) / 2;
  cx = left + idle->originX * s;
  groundY = y + (boxH - idle->h * s) / 2 + idle->baseline * s;
  if (other != nullptr && other != idle) {
    // Keep the other animation inside the box too.
    int16_t topLimit = y + other->baseline * s;
    if (groundY < topLimit) {
      groundY = topLimit;
    }
    if (groundY > y + boxH) {
      groundY = y + boxH;
    }
  }
  return true;
}

// Height of one of the four text rows in the home band.
int16_t homeRowPitch(int16_t w, int16_t h)
{
  return (h - ppGachiHomeLinesTop(w, h) - 4) / 4;
}

// "NAME  2/3", with " *" for a shiny; "?" for a species the pack does not have.
void petNameText(const PpGachiState& st, char* name, int16_t cap)
{
  PpCreature sp;
  int16_t pos = 0;
  name[0] = '\0';
  if (ppGachiCreature(st.petDex, sp)) {
    putStr(name, cap, pos, sp.name);
    putStr(name, cap, pos, "  ");
    putUint(name, cap, pos, sp.stage);
    putStr(name, cap, pos, "/");
    putUint(name, cap, pos, sp.stages);
  } else {
    putStr(name, cap, pos, "?");
  }
  if (st.petShiny) {
    putStr(name, cap, pos, " *");
  }
}

void drawTracks(Adafruit_GFX& gfx, int16_t w, int16_t y, const PpGachiState& st, const PpMenuColors& colors)
{
  uint8_t need = ppGachiNeed(st, ppGachiActivePack());
  int16_t trackW = (w - 2 * kMargin) / 3;
  int16_t room = trackW - kBigChar - 4 - 5;   // what the bars of one track may use
  int16_t segPitch = need > 0 ? room / need : 0;
  if (segPitch > 10) {
    segPitch = 10;
  }
  int16_t segW = segPitch > 2 ? segPitch - 1 : 1;
  const char letters[3] = {'N', 'H', 'X'};
  const uint8_t values[3] = {st.nutrition, st.happiness, st.experience};
  for (int16_t t = 0; t < 3; ++t) {
    int16_t x0 = kMargin + t * trackW;
    char one[2] = {letters[t], '\0'};
    printCut(gfx, x0, y, one, 1, 2, colors.fg);
    int16_t bx = x0 + kBigChar + 4;
    if (need > 0 && segPitch < 3) {
      // Too many points for one box each: one bar for the whole track, filled by the share reached.
      // Empty is the outline alone; any progress shows at least one column; only full fills the bar.
      uint8_t v = values[t] < need ? values[t] : need;
      int16_t barW = room;
      int16_t fillW = static_cast<int16_t>(static_cast<int32_t>(barW - 2) * v / need);
      if (v > 0 && fillW < 1) {
        fillW = 1;
      }
      if (v < need && fillW > barW - 3) {
        fillW = static_cast<int16_t>(barW - 3);   // one more point than this must still look full, and this not
      }
      gfx.drawRect(bx, y + 2, barW, 12, colors.dim);
      if (fillW > 0) {
        gfx.fillRect(bx + 1, y + 3, fillW, 10, colors.fg);
      }
      continue;
    }
    for (uint8_t i = 0; i < need; ++i) {
      int16_t sx = bx + i * segPitch;
      if (i < values[t]) {
        gfx.fillRect(sx, y + 2, segW, 12, colors.fg);
      } else {
        gfx.drawRect(sx, y + 2, segW, 12, colors.dim);
      }
    }
  }
}

// ---------------------------------------------------------------- tall home layout (frame v3)

static constexpr uint16_t kGrey = 0x7BEF;       // empty pips, the no-pet frame
static constexpr uint16_t kTileFlat = 0x2104;   // a slot that cannot act: rgb(34, 34, 34)
static constexpr int16_t kRadius = 6;

// s inside r, cut to its width and with its ink centred in r's height.
// align: 0 left, 1 centre, 2 right.
void printInRect(Adafruit_GFX& gfx, const PpRect& r, const char* s, uint8_t size, uint16_t color, uint8_t align)
{
  int16_t n = cutLen(s, r.w / charW(size));
  int16_t textW = static_cast<int16_t>(n * charW(size));
  int16_t x = r.x;
  if (align == 1) {
    x = static_cast<int16_t>(r.x + (r.w - textW) / 2);
  } else if (align == 2) {
    x = static_cast<int16_t>(r.x + r.w - textW);
  }
  int16_t y = static_cast<int16_t>(r.y + (r.h - 7 * size) / 2);   // the font's ink is 7 rows of its 8
  printCut(gfx, x, y, s, n, size, color);
}

// A 2 px rounded outline.
void outline2(Adafruit_GFX& gfx, const PpRect& r, uint16_t color)
{
  gfx.drawRoundRect(r.x, r.y, r.w, r.h, kRadius, color);
  gfx.drawRoundRect(static_cast<int16_t>(r.x + 1), static_cast<int16_t>(r.y + 1), static_cast<int16_t>(r.w - 2),
                    static_cast<int16_t>(r.h - 2), kRadius - 1, color);
}

// Five 7 x 8 pips from x: `on` filled, the rest outlined.
void drawPips(Adafruit_GFX& gfx, int16_t x, int16_t y, uint8_t on, uint16_t full, uint16_t empty)
{
  for (uint8_t i = 0; i < PP_GACHI_TRACK_PIPS; ++i) {
    int16_t px = static_cast<int16_t>(x + i * PP_GACHI_PIP_PITCH);
    if (i < on) {
      gfx.fillRect(px, y, PP_GACHI_PIP_W, PP_GACHI_PIP_H, full);
    } else {
      gfx.drawRect(px, y, PP_GACHI_PIP_W, PP_GACHI_PIP_H, empty);
    }
  }
}

int16_t pipsW()
{
  return static_cast<int16_t>((PP_GACHI_TRACK_PIPS - 1) * PP_GACHI_PIP_PITCH + PP_GACHI_PIP_W);
}

// A track: its word, 3 px, then the pips. align 1 centres the whole track in r, 2 puts
// it at r's right edge.
void drawTrack(Adafruit_GFX& gfx, const PpRect& r, const char* word, uint8_t on, uint16_t wordColor, uint16_t full,
               uint16_t empty, uint8_t align)
{
  int16_t total = static_cast<int16_t>(ppGachiTextW(word, PP_GACHI_TALL_TRACK_SIZE) + 3 + pipsW());
  int16_t x = align == 2 ? static_cast<int16_t>(r.x + r.w - total) : static_cast<int16_t>(r.x + (r.w - total) / 2);
  printCut(gfx, x, r.y, word, static_cast<int16_t>(strlen(word)), PP_GACHI_TALL_TRACK_SIZE, wordColor);
  drawPips(gfx, static_cast<int16_t>(x + total - pipsW()), r.y, on, full, empty);
}

struct TallPet {
  bool ready;
  bool final;
  uint8_t need;
  PpHomeLive live;
};

TallPet tallPet(const PpGachiState& st)
{
  TallPet p;
  const PpPack& pack = ppGachiActivePack();
  p.ready = st.hasPet && ppGachiReady(st, pack);
  PpCreature c;
  p.final = st.hasPet && ppGachiCreature(st.petDex, c) && c.evolvesTo == 0;
  p.need = st.hasPet ? ppGachiNeed(st, pack) : 0;
  p.live = ppHomeLive(st.hasPet, p.ready, st.berries, st.opponentCount);
  return p;
}

// The stage frame and its action bar. Filled orange when the stage has the focus, else
// black inside the orange frame; grey frame and a caption with no pet.
void drawTallFrame(Adafruit_GFX& gfx, const PpGachiTallLayout& L, const PpGachiState& st, const TallPet& p,
                   uint8_t focus, const PpMenuColors& colors)
{
  if (!st.hasPet) {
    gfx.fillRect(L.bar.x, L.bar.y, L.bar.w, L.bar.h, colors.bg);
    printInRect(gfx, L.bar, "WAITING FOR A CATCH", 1, colors.fg, 1);
    outline2(gfx, L.frame, kGrey);
    return;
  }
  bool on = focus == PP_HOME_STAGE;
  uint16_t ink = on ? colors.bg : colors.fg;
  gfx.fillRect(L.bar.x, L.bar.y, L.bar.w, L.bar.h, on ? colors.accent : colors.bg);
  printInRect(gfx, L.barLabel, ppHomeStageWord(p.ready, p.final), PP_GACHI_TALL_BAR_SIZE, ink, 0);
  if (p.ready) {
    printInRect(gfx, L.barTrack, "READY", PP_GACHI_TALL_TRACK_SIZE, on ? colors.bg : kGreen, 2);
  } else {
    drawTrack(gfx, L.barTrack, "JOY", ppGachiTrackPips(st.happiness, p.need), on ? colors.bg : colors.dim, ink,
              on ? colors.bg : kGrey, 2);
  }
  outline2(gfx, L.frame, colors.accent);
}

// A slot with a pet: live (orange outline, filled when focused) or a flat tile.
void drawTallSlot(Adafruit_GFX& gfx, const PpRect& slot, PpHomeCtl ctl, const PpGachiState& st, const TallPet& p,
                  uint8_t focus, const PpMenuColors& colors, bool flash = false)
{
  bool live = ppHomeIsLive(p.live, ctl);
  bool on = live && focus == ctl;
  uint16_t fill = on ? colors.accent : (live ? colors.bg : kTileFlat);
  gfx.fillRoundRect(slot.x, slot.y, slot.w, slot.h, kRadius, fill);
  if (live) {
    outline2(gfx, slot, colors.accent);
  }
  PpGachiSlotRows rows = ppGachiSlotRows(slot);
  uint16_t ink = on ? colors.bg : colors.fg;
  const char* label = ctl == PP_HOME_FEED ? (p.ready ? "FULL" : "FEED") : "FIGHT";
  printInRect(gfx, rows.label, label, PP_GACHI_TALL_SLOT_SIZE, live ? ink : colors.dim, 1);
  if (p.ready) {
    printInRect(gfx, rows.track, "READY", PP_GACHI_TALL_TRACK_SIZE, on ? colors.bg : kGreen, 1);
  } else {
    const char* word = ctl == PP_HOME_FEED ? "FOOD" : "XP";
    uint8_t value = ctl == PP_HOME_FEED ? st.nutrition : st.experience;
    drawTrack(gfx, rows.track, word, ppGachiTrackPips(value, p.need), ink, ink, on ? colors.bg : kGrey, 1);
  }
  char count[16];
  bool full = false;
  ppGachiSlotCount(count, sizeof(count), ctl, ctl == PP_HOME_FEED ? st.berries : st.opponentCount, full);
  uint16_t countColor = on ? colors.bg : ((full && live) ? colors.accent : colors.fg);
  if (flash && full) {
    // A spin that did not fit: the full line inverts for a moment.
    gfx.fillRect(rows.count.x, rows.count.y, rows.count.w, rows.count.h, colors.accent);
    countColor = colors.bg;
  }
  printInRect(gfx, rows.count, count, PP_GACHI_TALL_TRACK_SIZE, countColor, 1);
}

// A slot with no pet yet: a flat tile with what is already banking.
void drawTallBank(Adafruit_GFX& gfx, const PpRect& slot, bool berries, const PpGachiState& st, const PpMenuColors& colors)
{
  gfx.fillRoundRect(slot.x, slot.y, slot.w, slot.h, kRadius, kTileFlat);
  PpGachiBankRows rows = ppGachiBankRows(slot);
  char banked[12];
  int16_t pos = 0;
  banked[0] = '\0';
  putUint(banked, sizeof(banked), pos, berries ? st.berries : st.opponentCount);
  putStr(banked, sizeof(banked), pos, "/");
  putUint(banked, sizeof(banked), pos, berries ? PP_GACHI_BERRY_CAP : PP_GACHI_OPPONENT_CAP);
  printInRect(gfx, rows.label, berries ? "BERRIES" : "OPPONENTS", 1, colors.dim, 1);
  printInRect(gfx, rows.banked, banked, PP_GACHI_TALL_SLOT_SIZE, colors.fg, 1);
  printInRect(gfx, rows.source, berries ? "FROM SPINS" : "FROM CATCHES", 1, colors.dim, 1);
}

// A small yellow sparkle: a plus with a dot in each corner, centred at (x, y).
void drawShinySparkle(Adafruit_GFX& gfx, int16_t x, int16_t y)
{
  gfx.drawFastHLine(static_cast<int16_t>(x - 3), y, 7, kYellow);
  gfx.drawFastVLine(x, static_cast<int16_t>(y - 3), 7, kYellow);
}

void drawTallNameRow(Adafruit_GFX& gfx, const PpGachiTallLayout& L, const PpGachiState& st, const PpMenuColors& colors)
{
  if (!st.hasPet) {
    printInRect(gfx, L.nameRow, "NO PET YET", PP_GACHI_TALL_NAME_SIZE, colors.fg, 1);
    return;
  }
  PpCreature c;
  char name[PP_CREATURE_NAME_MAX + 1];
  char count[8];
  name[0] = '?';
  name[1] = '\0';
  count[0] = '\0';
  if (ppGachiCreature(st.petDex, c)) {
    strncpy(name, c.name, sizeof(name) - 1);
    name[sizeof(name) - 1] = '\0';
    int16_t pos = 0;
    putUint(count, sizeof(count), pos, c.stage);
    putStr(count, sizeof(count), pos, "/");
    putUint(count, sizeof(count), pos, c.stages);
  }
  int16_t sparkleW = st.petShiny ? 10 : 0;
  uint8_t size = PP_GACHI_TALL_NAME_SIZE;
  if (ppGachiTextW(name, size) + sparkleW + 6 + ppGachiTextW(count, size) > L.nameRow.w) {
    size = 1;
  }
  printInRect(gfx, L.nameRow, count, size, colors.fg, 2);
  PpRect nameBox = L.nameRow;
  nameBox.w = static_cast<int16_t>(L.nameRow.w - ppGachiTextW(count, size) - 6 - sparkleW);
  printInRect(gfx, nameBox, name, size, colors.fg, 0);
  if (st.petShiny) {
    int16_t nameW = minI(ppGachiTextW(name, size), nameBox.w);
    drawShinySparkle(gfx, static_cast<int16_t>(nameBox.x + nameW + 6), static_cast<int16_t>(L.nameRow.y + L.nameRow.h / 2));
  }
}

void drawTallLines(Adafruit_GFX& gfx, int16_t w, int16_t h, const PpGachiTallLayout& L, const PpGachiState& st,
                   const PpGachiHomeLines& lines, const PpMenuColors& colors)
{
  // The band from the action bar down; the frame's sides there go with it.
  int16_t top = L.bar.y;
  gfx.setTextWrap(false);
  gfx.fillRect(0, top, w, static_cast<int16_t>(h - top), colors.bg);
  TallPet p = tallPet(st);
  uint8_t focus = lines.focus;

  drawTallFrame(gfx, L, st, p, focus, colors);
  drawTallNameRow(gfx, L, st, colors);
  if (st.hasPet) {
    drawTallSlot(gfx, L.slotFeed, PP_HOME_FEED, st, p, focus, colors, lines.feedFlash);
    drawTallSlot(gfx, L.slotFight, PP_HOME_FIGHT, st, p, focus, colors);
  } else {
    drawTallBank(gfx, L.slotFeed, true, st, colors);
    drawTallBank(gfx, L.slotFight, false, st, colors);
  }

  // The counter row: the countdown while there is one, else a condition (size 2 when
  // it fits) or the counters.
  if (lines.pantryOverride != nullptr) {
    printInRect(gfx, L.counterRow, lines.pantryOverride, PP_GACHI_TALL_COUNTER_SIZE, colors.fg, 1);
  } else if (lines.bottom != nullptr) {
    uint8_t size = PP_GACHI_TALL_COUNTER_SIZE;
    if (lines.bottomIsCondition && ppGachiTextW(lines.bottom, PP_GACHI_TALL_CONDITION_SIZE) <= L.counterRow.w) {
      size = PP_GACHI_TALL_CONDITION_SIZE;
    }
    printInRect(gfx, L.counterRow, lines.bottom, size, lines.bottomColor, 1);
  }

  // Hints: what A does on the focus, and B:next while B has somewhere to go.
  if (st.hasPet && focus != PP_HOME_NONE) {
    char hint[16];
    int16_t pos = 0;
    hint[0] = '\0';
    putStr(hint, sizeof(hint), pos, "A:");
    putStr(hint, sizeof(hint), pos, ppHomeActionWord(static_cast<PpHomeCtl>(focus), p.ready, p.final));
    printInRect(gfx, L.hintRow, hint, PP_GACHI_TALL_HINT_SIZE, colors.dim, 0);
    if (ppHomeLiveCount(p.live) >= 2) {
      printInRect(gfx, L.hintRow, "B:next", PP_GACHI_TALL_HINT_SIZE, colors.dim, 2);
    }
  }
}

// The header's battery: an 18 x 9 body with its nub, four segments by charge (red at one,
// a red outline at none), and the 7 x 12 bolt left of it while charging.
void drawTallBattery(Adafruit_GFX& gfx, const PpGachiTallLayout& L, const PpBatteryView& b, const PpMenuColors& colors)
{
  static const uint8_t kBolt[12] = {0x0E, 0x1C, 0x38, 0x70, 0x7F, 0x0E, 0x1C, 0x18, 0x30, 0x20, 0x40, 0x00};
  static constexpr int16_t kNubW = 2;
  const PpRect& r = L.battery;
  int16_t bodyW = static_cast<int16_t>(r.w - kNubW);
  // Low (one segment or none): a red outline and one red bar.
  uint8_t segments = ppBatteryFillSegments(b.percent);
  bool low = segments <= 1;
  if (low) {
    segments = 1;
  }
  uint16_t edge = low ? kRed : colors.fg;
  gfx.drawRect(r.x, r.y, bodyW, r.h, edge);
  gfx.fillRect(static_cast<int16_t>(r.x + bodyW), static_cast<int16_t>(r.y + 2), kNubW, static_cast<int16_t>(r.h - 4), edge);
  uint16_t fill = low ? kRed : kGreen;
  for (uint8_t i = 0; i < segments; ++i) {
    gfx.fillRect(static_cast<int16_t>(r.x + 2 + i * 3), static_cast<int16_t>(r.y + 2), 2, static_cast<int16_t>(r.h - 4), fill);
  }
  if (b.charging) {
    for (int16_t row = 0; row < PP_GACHI_TALL_BOLT_H; ++row) {
      for (int16_t col = 0; col < PP_GACHI_TALL_BOLT_W; ++col) {
        if ((kBolt[row] & (0x40 >> col)) != 0) {
          gfx.drawPixel(static_cast<int16_t>(L.bolt.x + col), static_cast<int16_t>(L.bolt.y + row), kYellow);
        }
      }
    }
  }
}

void drawTallHeader(Adafruit_GFX& gfx, const PpGachiTallLayout& L, const PpGachiHomeLines& lines,
                    const PpMenuColors& colors);

void drawTallHome(Adafruit_GFX& gfx, int16_t w, int16_t h, const PpGachiTallLayout& L, const PpGachiState& st,
                  const PpGachiHomeLines& lines, const PpMenuColors& colors)
{
  // The header band and the strips beside the scene; the scene itself is the caller's.
  int16_t right = static_cast<int16_t>(L.scene.x + L.scene.w);
  gfx.fillRect(0, 0, w, L.scene.y, colors.bg);
  gfx.fillRect(0, L.scene.y, L.scene.x, L.scene.h, colors.bg);
  gfx.fillRect(right, L.scene.y, static_cast<int16_t>(w - right), L.scene.h, colors.bg);
  drawTallHeader(gfx, L, lines, colors);
  drawTallLines(gfx, w, h, L, st, lines, colors);
}

// The header row: identity, link word and battery. Draws over what is there.
void drawTallHeader(Adafruit_GFX& gfx, const PpGachiTallLayout& L, const PpGachiHomeLines& lines,
                    const PpMenuColors& colors)
{
  gfx.setTextWrap(false);
  int16_t textY = static_cast<int16_t>(L.header.y + 2);
  int16_t linkLeft = L.linkRight;
  if (lines.topRight != nullptr) {
    int16_t n = cutLen(lines.topRight, (L.linkRight - L.identityX) / charW(PP_GACHI_TALL_TOP_SIZE));
    linkLeft = static_cast<int16_t>(L.linkRight - n * charW(PP_GACHI_TALL_TOP_SIZE));
    printCut(gfx, linkLeft, textY, lines.topRight, n, PP_GACHI_TALL_TOP_SIZE, lines.topRightColor);
  }
  if (lines.topLeft != nullptr) {
    int16_t room = static_cast<int16_t>((linkLeft - 6 - L.identityX) / charW(PP_GACHI_TALL_TOP_SIZE));
    printCut(gfx, L.identityX, textY, lines.topLeft, cutLen(lines.topLeft, room), PP_GACHI_TALL_TOP_SIZE, colors.fg);
  }
  if (lines.battery.present) {
    drawTallBattery(gfx, L, lines.battery, colors);
  }
}

}  // namespace

// Outline, four segments by charge (red when one is left, a red outline when none),
// the nub on the right; a bolt to its left while charging. Right-aligned in r.
void ppGachiDrawBatteryIcon(Adafruit_GFX& gfx, const PpRect& r, const PpBatteryView& b, const PpMenuColors& colors)
{
  static constexpr int16_t kNubW = 2;
  static constexpr int16_t kBodyW = 15;
  static constexpr int16_t kBodyH = 8;
  // The bolt, 5 x 8, one row per byte, 0x10 is its left column.
  static const uint8_t kBolt[8] = {0x03, 0x06, 0x0C, 0x1F, 0x06, 0x0C, 0x18, 0x10};
  int16_t bodyX = static_cast<int16_t>(r.x + r.w - kNubW - kBodyW);
  int16_t y = static_cast<int16_t>(r.y + (r.h - kBodyH) / 2);
  uint8_t segments = ppBatteryFillSegments(b.percent);
  uint16_t edge = segments == 0 ? kRed : colors.fg;   // empty: a red outline
  gfx.drawRect(bodyX, y, kBodyW, kBodyH, edge);
  gfx.fillRect(static_cast<int16_t>(bodyX + kBodyW), static_cast<int16_t>(y + 2), kNubW, kBodyH - 4, edge);
  uint16_t fill = segments <= 1 ? kRed : kGreen;
  for (uint8_t i = 0; i < segments; ++i) {
    gfx.fillRect(static_cast<int16_t>(bodyX + 2 + i * 3), static_cast<int16_t>(y + 2), 2, kBodyH - 4, fill);
  }
  if (b.charging) {
    int16_t bx = static_cast<int16_t>(bodyX - 7);
    for (int16_t row = 0; row < 8; ++row) {
      for (int16_t col = 0; col < 5; ++col) {
        if ((kBolt[row] & (0x10 >> col)) != 0) {
          gfx.drawPixel(static_cast<int16_t>(bx + col), static_cast<int16_t>(y + row), kYellow);
        }
      }
    }
  }
}

void ppGachiDrawTallHeaderRow(Adafruit_GFX& gfx, int16_t w, int16_t h, const PpGachiHomeLines& lines,
                              const PpMenuColors& colors)
{
  PpGachiTallLayout L;
  if (!ppGachiTallHome(w, h, L)) {
    return;
  }
  gfx.fillRect(0, 0, w, static_cast<int16_t>(L.header.y + L.header.h), colors.bg);
  drawTallHeader(gfx, L, lines, colors);
}

int16_t ppGachiHomeLinesTop(int16_t w, int16_t h)
{
  PpGachiTallLayout tall;
  if (ppGachiTallHome(w, h, tall)) {
    return tall.bar.y;
  }
  return static_cast<int16_t>(h * 55 / 100 + 2);
}

int16_t ppGachiCardBandBottom(int16_t w, int16_t h)
{
  (void)w;
  return static_cast<int16_t>(h * 55 / 100 + 2);
}

void ppGachiDrawSprite(Adafruit_GFX& gfx, int16_t x, int16_t y, int16_t boxW, int16_t boxH, PpArtRole role, PpCreatureId dex, bool shiny, const PpMenuColors& colors)
{
  const PpGachiSprite* spr = ppGachiSpriteFor(role, dex, shiny);
  uint8_t scale = 0;
  int16_t cx = 0;
  int16_t groundY = 0;
  if (!spriteAnchor(spr, nullptr, x, y, boxW, boxH, scale, cx, groundY)) {
    ppGachiDrawPlaceholder(gfx, x, y, boxW, boxH, dex, false, colors);
    return;
  }
  ppGachiDrawFrame(gfx, cx, groundY, scale, spr, ppGachiSpriteAnim(spr, PP_SANIM_IDLE), 0, false, false);
}

void ppGachiDrawCardSprite(Adafruit_GFX& gfx, int16_t w, int16_t h, const PpGachiCard& card, uint8_t frame, const PpMenuColors& colors)
{
  int16_t boxW = w - 2 * kMargin;
  int16_t boxH = h * 55 / 100 - kCardBoxY;
  gfx.fillRect(kMargin, kCardBoxY, boxW, boxH, colors.bg);
  if (card.dex == 0) {
    if (card.emptyBall) {
      drawBoxedBall(gfx, kMargin, kCardBoxY, boxW, boxH);
    }
    return;
  }
  // With a berry, the sprite keeps to the left part of the box and the berry stands beside it.
  int16_t berryR = boxH / 12 > 5 ? boxH / 12 : 5;
  int16_t spriteW = card.berry ? boxW - 2 * (2 * berryR + 6) : boxW;
  int16_t spriteX = kMargin + (boxW - spriteW) / 2;
  const PpGachiSprite* spr = ppGachiSpriteFor(PP_ART_PET, card.dex, card.shiny);
  PpStageAnim want = card.spriteAnim < PP_SANIM_COUNT ? static_cast<PpStageAnim>(card.spriteAnim) : PP_SANIM_IDLE;
  const PpGachiAnim* anim = ppGachiSpriteAnim(spr, want);
  uint8_t scale = 0;
  int16_t cx = 0;
  int16_t groundY = 0;
  int16_t halfW = 0;
  if (spriteAnchor(spr, anim, spriteX, kCardBoxY, spriteW, boxH, scale, cx, groundY)) {
    ppGachiDrawFrame(gfx, cx, groundY, scale, spr, anim, frame, false, false);
    const PpGachiAnim* idle = ppGachiSpriteAnim(spr, PP_SANIM_IDLE);
    halfW = static_cast<int16_t>(idle->w * scale / 2);
  } else {
    ppGachiDrawPlaceholder(gfx, spriteX, kCardBoxY, spriteW, boxH, card.dex, false, colors);
    int16_t side = minI(spriteW, boxH) - 4;
    cx = spriteX + spriteW / 2;
    groundY = kCardBoxY + (boxH + side) / 2;
    halfW = side / 2;
  }
  if (card.berry) {
    int16_t bx = cx + halfW + berryR + 4;
    int16_t maxX = kMargin + boxW - berryR - 1;
    if (bx > maxX) {
      bx = maxX;
    }
    ppGachiDrawBerry(gfx, bx, groundY - berryR - 1, berryR);
  }
}

void ppGachiDrawHomeLines(Adafruit_GFX& gfx, int16_t w, int16_t h, const PpGachiState& st, const PpGachiHomeLines& lines, const PpMenuColors& colors)
{
  PpGachiTallLayout tall;
  if (ppGachiTallHome(w, h, tall)) {
    drawTallLines(gfx, w, h, tall, st, lines, colors);
    return;
  }
  int16_t top = ppGachiHomeLinesTop(w, h);
  int16_t pitch = homeRowPitch(w, h);
  gfx.setTextWrap(false);
  gfx.fillRect(0, top, w, h - top, colors.bg);
  int16_t room = w - 2 * kMargin;
  int16_t row0 = top + 2;
  int16_t row1 = row0 + pitch;
  int16_t row2 = row1 + pitch;
  int16_t row3 = row2 + pitch;

  if (!st.hasPet) {
    const char* a = ppGachiDexEmpty(st) ? "Catch a Pokemon" : "Your next pet is";
    const char* b = ppGachiDexEmpty(st) ? "to meet your first pet" : "one catch away";
    uint8_t size = fitSize(room, a, b);
    printCentered(gfx, w, row0, a, size, colors.fg);
    printCentered(gfx, w, row0 + 8 * size + 6, b, size, colors.dim);
  } else {
    char name[40];
    petNameText(st, name, sizeof(name));
    printCentered(gfx, w, row0, name, fitSize(room, name, nullptr), colors.fg);
    if (ppGachiReady(st, ppGachiActivePack())) {
      printCentered(gfx, w, row1 - 4, "READY", 3, colors.accent);
    } else {
      drawTracks(gfx, w, row1, st, colors);
    }
  }

  char pantry[40];
  if (lines.pantryOverride != nullptr) {
    printCentered(gfx, w, row2 + 2, lines.pantryOverride, fitSize(room, lines.pantryOverride, nullptr), colors.fg);
  } else {
    int16_t pos = 0;
    pantry[0] = '\0';
    putStr(pantry, sizeof(pantry), pos, "berries ");
    putUint(pantry, sizeof(pantry), pos, st.berries);
    putStr(pantry, sizeof(pantry), pos, "/");
    putUint(pantry, sizeof(pantry), pos, PP_GACHI_BERRY_CAP);
    putStr(pantry, sizeof(pantry), pos, "  opp ");
    putUint(pantry, sizeof(pantry), pos, st.opponentCount);
    putStr(pantry, sizeof(pantry), pos, "/");
    putUint(pantry, sizeof(pantry), pos, PP_GACHI_OPPONENT_CAP);
    printCentered(gfx, w, row2 + 2, pantry, fitSize(room, pantry, nullptr), colors.fg);
  }
  if (lines.bottom != nullptr) {
    printCentered(gfx, w, row3 + 2, lines.bottom, fitSize(room, lines.bottom, nullptr), lines.bottomColor);
  }
}

void ppGachiDrawHome(Adafruit_GFX& gfx, int16_t w, int16_t h, const PpGachiState& st, const PpGachiHomeLines& lines, const PpMenuColors& colors)
{
  // Clears the top band only; the stage rectangle under it is the caller's, and
  // ppGachiDrawHomeLines clears its own band.
  PpGachiTallLayout tall;
  if (ppGachiTallHome(w, h, tall)) {
    drawTallHome(gfx, w, h, tall, st, lines, colors);
    return;
  }
  int16_t stageX = 0;
  int16_t stageY = 0;
  int16_t stageW = 0;
  int16_t stageH = 0;
  ppGachiStageRect(w, h, stageX, stageY, stageW, stageH);
  gfx.fillRect(0, 0, w, stageY, colors.bg);
  gfx.setTextWrap(false);

  // Top line, small: identity on the left, the link word on the right.
  int16_t rightN = lines.topRight != nullptr ? cutLen(lines.topRight, (w - 2 * kMargin) / kSmallChar) : 0;
  if (rightN > 0) {
    printCut(gfx, w - kMargin - rightN * kSmallChar, kTopY, lines.topRight, rightN, 1, lines.topRightColor);
  }
  if (lines.topLeft != nullptr) {
    int16_t leftRoom = (w - 2 * kMargin - rightN * kSmallChar - kSmallChar) / kSmallChar;
    printCut(gfx, kMargin, kTopY, lines.topLeft, cutLen(lines.topLeft, leftRoom), 1, colors.fg);
  }
  ppGachiDrawHomeLines(gfx, w, h, st, lines, colors);
}

void ppGachiDrawCard(Adafruit_GFX& gfx, int16_t w, int16_t h, const PpGachiCard& card, const PpMenuColors& colors)
{
  gfx.fillScreen(colors.bg);
  gfx.setTextWrap(false);
  int16_t boxY = kCardBoxY;
  int16_t boxH = h * 55 / 100 - boxY;
  ppGachiDrawCardSprite(gfx, w, h, card, 0, colors);
  const char* a = card.line1 != nullptr ? card.line1 : "";
  const char* b = card.line2 != nullptr ? card.line2 : "";
  uint8_t size = fitSize(w - 2 * kMargin, a, b);
  int16_t y1 = boxY + boxH + 12;
  printCentered(gfx, w, y1, a, size, colors.fg);
  printCentered(gfx, w, y1 + 8 * size + 10, b, size, colors.dim);
}

void ppGachiDrawBattle(Adafruit_GFX& gfx, int16_t w, int16_t h, const PpGachiBattle& battle, bool roundShowing, PpCreatureId myDex, bool myShiny, const PpMenuColors& colors)
{
  gfx.fillScreen(colors.bg);
  gfx.setTextWrap(false);
  // A tall screen keeps the top line and the hints inside its safe margin.
  bool tall = ppGachiLayoutIsTall(w, h);
  int16_t topY = tall ? PP_GACHI_TALL_MARGIN : kTopY;

  // Top line: "VS NAME" on the left, the score on the right.
  PpCreature opp;
  bool haveOpp = ppGachiCreature(battle.opponentDex, opp);
  char title[24];
  int16_t pos = 0;
  title[0] = '\0';
  putStr(title, sizeof(title), pos, "VS ");
  putStr(title, sizeof(title), pos, haveOpp ? opp.name : "?");
  char score[24];
  pos = 0;
  score[0] = '\0';
  putStr(score, sizeof(score), pos, "you ");
  putUint(score, sizeof(score), pos, battle.myWins);
  putStr(score, sizeof(score), pos, "  them ");
  putUint(score, sizeof(score), pos, battle.theirWins);
  int16_t room = w - 2 * kMargin;
  int16_t scoreN = cutLen(score, room / kSmallChar);
  int16_t titleLen = static_cast<int16_t>(strlen(title));
  // The score shares the title line when both fit at the large size, else it takes a line of its own.
  bool twoLines = (titleLen * kBigChar + scoreN * kSmallChar + kSmallChar > room);
  uint8_t titleSize = (titleLen * kBigChar <= room) ? 2 : 1;
  printCut(gfx, kMargin, topY, title, cutLen(title, room / charW(titleSize)), titleSize, colors.fg);
  int16_t scoreY = twoLines ? topY + 8 * titleSize + 4 : topY + 4;
  int16_t scoreX = twoLines ? kMargin : w - kMargin - scoreN * kSmallChar;
  printCut(gfx, scoreX, scoreY, score, scoreN, 1, colors.fg);

  // The two sprites side by side.
  int16_t spriteTop = twoLines ? topY + 8 * titleSize + 18 : 26;
  int16_t spriteH = h * 38 / 100;
  int16_t colW = (w - 3 * kMargin) / 2;
  int16_t leftX = kMargin;
  int16_t rightX = 2 * kMargin + colW;
  ppGachiDrawSprite(gfx, leftX, spriteTop, colW, spriteH, PP_ART_PET, myDex, myShiny, colors);
  ppGachiDrawSprite(gfx, rightX, spriteTop, colW, spriteH, PP_ART_GUEST, battle.opponentDex, false, colors);

  // Hints at the bottom, the pick names above them. The places come from
  // ppGachiBattleLayout, which also gives the picks' tap zones.
  PpGachiBattleLayout bl;
  ppGachiBattleLayout(w, h, bl);
  const char* hintL = PP_GACHI_BATTLE_HINT_LEFT;
  const char* hintR = PP_GACHI_BATTLE_HINT_RIGHT;
  uint8_t hintSize = bl.hintSize;
  int16_t hintY = bl.hintY;
  printCut(gfx, kMargin, hintY, hintL, cutLen(hintL, (w / 2) / charW(hintSize)), hintSize, colors.dim);
  int16_t hintRn = cutLen(hintR, (w / 2) / charW(hintSize));
  printCut(gfx, w - kMargin - hintRn * charW(hintSize), hintY, hintR, hintRn, hintSize, colors.dim);

  uint8_t pickSize = bl.pickSize;
  int16_t rowY = bl.picks[0].y;
  static_assert(PP_PICK_COUNT == PP_GACHI_BATTLE_PICKS, "one cell per pick");
  for (uint8_t i = 0; i < PP_PICK_COUNT; ++i) {
    int16_t cx = bl.picks[i].x;
    int16_t cellW = bl.picks[i].w;
    int16_t cellH = bl.picks[i].h;
    const char* nm = ppGachiPickName(static_cast<PpGachiPick>(i));
    bool on = (battle.cursor == i);
    if (on) {
      gfx.fillRect(cx + 1, rowY, cellW - 2, cellH, colors.accent);
    }
    int16_t n = cutLen(nm, (cellW - 2) / charW(pickSize));
    printCut(gfx, cx + (cellW - n * charW(pickSize)) / 2, rowY + 4, nm, n, pickSize, on ? colors.bg : colors.fg);
  }

  // Both picks and the round result while a thrown round is on screen.
  if (roundShowing) {
    int16_t labelY = spriteTop + spriteH + 4;
    const char* mine = ppGachiPickName(battle.myPick);
    const char* theirs = ppGachiPickName(battle.theirPick);
    uint8_t ls = (5 * kBigChar <= colW) ? 2 : 1;
    int16_t mn = cutLen(mine, colW / charW(ls));
    int16_t tn = cutLen(theirs, colW / charW(ls));
    printCut(gfx, leftX + (colW - mn * charW(ls)) / 2, labelY, mine, mn, ls, colors.fg);
    printCut(gfx, rightX + (colW - tn * charW(ls)) / 2, labelY, theirs, tn, ls, colors.fg);
    const char* word = "TIE";
    uint16_t wordColor = colors.dim;
    if (battle.lastRound == PP_ROUND_WIN) {
      word = "WIN";
      wordColor = kGreen;
    } else if (battle.lastRound == PP_ROUND_LOSE) {
      word = "LOSE";
      wordColor = kRed;
    }
    int16_t wordY = labelY + 8 * ls + 8;
    if (wordY + 24 <= rowY) {
      printCentered(gfx, w, wordY, word, 3, wordColor);
    }
  }
}

// ---------------------------------------------------------------- tall cards and battle

namespace {

constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b)
{
  return static_cast<uint16_t>(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

static constexpr uint16_t kLabel = rgb565(200, 200, 200);    // track labels, hints, small captions
static constexpr uint16_t kFrameGrey = rgb565(128, 128, 128); // the frame on a card, hollow pips
static constexpr uint16_t kOrange = rgb565(255, 165, 0);
static constexpr uint16_t kWinGreen = rgb565(0, 255, 0);
static constexpr uint16_t kLoseRed = rgb565(255, 48, 48);
static constexpr uint16_t kStarYellow = rgb565(255, 230, 82);
static constexpr uint16_t kHeartPink = rgb565(255, 80, 120);
static constexpr int16_t kCardPipW = 20;
static constexpr int16_t kCardPipH = 12;
static constexpr int16_t kCardPipPitch = 24;
static constexpr int16_t kHintX = 10;

// Centred on the screen at y, cut to the width inside the margins.
void centreAt(Adafruit_GFX& gfx, int16_t w, int16_t y, const char* s, uint8_t size, uint16_t color)
{
  if (s == nullptr) {
    return;
  }
  printCentered(gfx, w, y, s, size, color);
}

// Right-aligned so its last glyph's ink ends at x = right.
void printRightAt(Adafruit_GFX& gfx, int16_t right, int16_t y, const char* s, uint8_t size, uint16_t color)
{
  int16_t n = static_cast<int16_t>(strlen(s));
  printCut(gfx, static_cast<int16_t>(right - n * charW(size) + size), y, s, n, size, color);
}

// A card track: its label (light grey), 6 px, then five 20 x 12 pips; centred.
void drawCardTrack(Adafruit_GFX& gfx, int16_t w, int16_t y, const PpGachiTallCard& t, const PpMenuColors& colors)
{
  const char* word = t.track == PP_CARD_TRACK_FOOD ? "FOOD" : (t.track == PP_CARD_TRACK_JOY ? "JOY" : "XP");
  if (t.trackReady) {
    centreAt(gfx, w, static_cast<int16_t>(y + 2), "READY", 1, kWinGreen);
    return;
  }
  int16_t pipsTotal = static_cast<int16_t>(4 * kCardPipPitch + kCardPipW);
  int16_t total = static_cast<int16_t>(ppGachiTextW(word, 1) + 6 + pipsTotal);
  int16_t x = static_cast<int16_t>((w - total) / 2);
  printCut(gfx, x, static_cast<int16_t>(y + 2), word, static_cast<int16_t>(strlen(word)), 1, kLabel);
  int16_t px0 = static_cast<int16_t>(x + total - pipsTotal);
  for (uint8_t i = 0; i < PP_GACHI_TRACK_PIPS; ++i) {
    int16_t px = static_cast<int16_t>(px0 + i * kCardPipPitch);
    if (i < t.trackPips) {
      bool newest = t.trackNew && i + 1 == t.trackPips;
      gfx.fillRect(px, y, kCardPipW, kCardPipH, newest ? kOrange : colors.fg);
    } else {
      gfx.drawRect(px, y, kCardPipW, kCardPipH, kFrameGrey);
    }
  }
}

// Headline, track and detail lines from `top` (the headline's y), the hint at the bottom.
// Without a track the details move up into its place.
void drawCardBody(Adafruit_GFX& gfx, int16_t w, int16_t h, const PpGachiTallCard& t, int16_t top, int16_t trackY,
                  const PpMenuColors& colors)
{
  uint8_t size = t.headlineSize == 2 ? 2 : 3;
  if (t.headline != nullptr) {
    // A size 3 headline that does not fit drops to size 2.
    if (size == 3 && ppGachiTextW(t.headline, 3) > w - 2 * kMargin) {
      size = 2;
    }
    centreAt(gfx, w, size == 2 ? static_cast<int16_t>(top + 4) : top, t.headline, size,
             t.headlineColor != 0 ? t.headlineColor : colors.fg);
  }
  int16_t detailY = static_cast<int16_t>(trackY + 2);
  if (t.track != PP_CARD_TRACK_NONE) {
    drawCardTrack(gfx, w, trackY, t, colors);
    detailY = static_cast<int16_t>(trackY + 24);
  }
  if (t.detail1 != nullptr) {
    centreAt(gfx, w, detailY, t.detail1, 1, t.detail1Color != 0 ? t.detail1Color : colors.fg);
    detailY = static_cast<int16_t>(detailY + 14);
  }
  centreAt(gfx, w, detailY, t.detail2, 1, colors.fg);
  if (t.hint != nullptr) {
    printCut(gfx, kHintX, static_cast<int16_t>(h - PP_GACHI_TALL_MARGIN - 4 - 8), t.hint,
             static_cast<int16_t>(strlen(t.hint)), 1, kLabel);
  }
}

// A 9 x 9 four-point star from its top-left corner.
void star9(Adafruit_GFX& gfx, int16_t x, int16_t y, uint16_t color)
{
  gfx.drawFastVLine(static_cast<int16_t>(x + 4), y, 9, color);
  gfx.drawFastHLine(x, static_cast<int16_t>(y + 4), 9, color);
  gfx.fillRect(static_cast<int16_t>(x + 3), static_cast<int16_t>(y + 3), 3, 3, color);
}

// A 13 x 12 heart from its top-left corner.
void heart13(Adafruit_GFX& gfx, int16_t x, int16_t y, uint16_t color)
{
  gfx.fillCircle(static_cast<int16_t>(x + 3), static_cast<int16_t>(y + 3), 3, color);
  gfx.fillCircle(static_cast<int16_t>(x + 9), static_cast<int16_t>(y + 3), 3, color);
  gfx.fillTriangle(x, static_cast<int16_t>(y + 4), static_cast<int16_t>(x + 12), static_cast<int16_t>(y + 4),
                   static_cast<int16_t>(x + 6), static_cast<int16_t>(y + 11), color);
}

// "YOU oo - oo THEM" at y: two 7 x 7 dots a side, filled for each round won.
void drawScoreLine(Adafruit_GFX& gfx, int16_t y, uint8_t mine, uint8_t theirs, const PpMenuColors& colors)
{
  printCut(gfx, 34, y, "YOU", 3, 1, colors.fg);
  printCut(gfx, 116, y, "THEM", 4, 1, colors.fg);
  static const int16_t kDotX[4] = {58, 68, 96, 106};
  for (uint8_t i = 0; i < 4; ++i) {
    bool on = i < 2 ? i < mine : (i - 2) < theirs;
    int16_t cx = static_cast<int16_t>(kDotX[i] + 3);
    int16_t cy = static_cast<int16_t>(y + 3);
    if (on) {
      gfx.fillCircle(cx, cy, 3, colors.fg);
    } else {
      gfx.drawCircle(cx, cy, 3, colors.fg);
    }
  }
  gfx.drawFastHLine(82, static_cast<int16_t>(y + 3), 5, colors.fg);
}

// A fighter at the tall stage's scale with its feet on groundY. edge: the crop's left
// edge (align 0), its centre (1) or its right edge (2, drawn facing left).
void drawFighter(Adafruit_GFX& gfx, PpArtRole role, PpCreatureId dex, bool shiny, int16_t x, uint8_t align, int16_t groundY,
                 const PpMenuColors& colors)
{
  const PpGachiSprite* spr = ppGachiSpriteFor(role, dex, shiny);
  const PpGachiAnim* idle = ppGachiSpriteAnim(spr, PP_SANIM_IDLE);
  uint8_t s = ppGachiTallScale(spr);
  if (idle == nullptr || s == 0) {
    int16_t side = 72;
    int16_t left = align == 0 ? x : (align == 1 ? static_cast<int16_t>(x - side / 2) : static_cast<int16_t>(x - side));
    ppGachiDrawPlaceholder(gfx, left, static_cast<int16_t>(groundY - side), side, side, dex, true, colors);
    return;
  }
  int16_t cropW = static_cast<int16_t>(idle->w * s);
  int16_t ox = static_cast<int16_t>(idle->originX * s);
  if (align == 2) {
    ppGachiDrawFrame(gfx, static_cast<int16_t>(x - ox), groundY, s, spr, idle, 0, true, false);
    return;
  }
  int16_t left = align == 0 ? x : static_cast<int16_t>(x - cropW / 2);
  ppGachiDrawFrame(gfx, static_cast<int16_t>(left + ox), groundY, s, spr, idle, 0, false, false);
}

// "VS NAME" at the top of the battle screens.
void drawVersus(Adafruit_GFX& gfx, int16_t w, PpCreatureId opponentDex, const PpMenuColors& colors)
{
  char name[16];
  ppGachiUpperName(opponentDex, name, sizeof(name));
  char title[24];
  int16_t pos = 0;
  title[0] = '\0';
  putStr(title, sizeof(title), pos, "VS ");
  putStr(title, sizeof(title), pos, name);
  printCut(gfx, 10, 22, title, cutLen(title, (w - 16) / charW(2)), 2, colors.fg);
}

// A battle button: rounded, 2 px orange edge; filled orange with a black label when it
// has the cursor, else black with a white label.
void drawPickButton(Adafruit_GFX& gfx, const PpRect& r, const char* label, bool on, const PpMenuColors& colors)
{
  gfx.fillRoundRect(r.x, r.y, r.w, r.h, 4, on ? kOrange : colors.bg);
  gfx.drawRoundRect(r.x, r.y, r.w, r.h, 4, kOrange);
  gfx.drawRoundRect(static_cast<int16_t>(r.x + 1), static_cast<int16_t>(r.y + 1), static_cast<int16_t>(r.w - 2),
                    static_cast<int16_t>(r.h - 2), 3, kOrange);
  printInRect(gfx, r, label, 2, on ? colors.bg : colors.fg, 1);
}

// The header, the card frame in grey and the black band under it, leaving the scene.
void drawStageCardFrame(Adafruit_GFX& gfx, int16_t w, int16_t h, const PpGachiTallLayout& L,
                        const PpGachiHomeLines& header, const char* caption, const PpMenuColors& colors)
{
  int16_t right = static_cast<int16_t>(L.scene.x + L.scene.w);
  gfx.fillRect(0, 0, w, L.scene.y, colors.bg);
  gfx.fillRect(0, L.scene.y, L.scene.x, L.scene.h, colors.bg);
  gfx.fillRect(right, L.scene.y, static_cast<int16_t>(w - right), L.scene.h, colors.bg);
  gfx.fillRect(0, L.bar.y, w, static_cast<int16_t>(h - L.bar.y), colors.bg);
  drawTallHeader(gfx, L, header, colors);
  outline2(gfx, L.frame, kFrameGrey);
  if (caption != nullptr) {
    printInRect(gfx, L.bar, caption, 1, colors.fg, 1);
  }
}

}  // namespace

void ppGachiUpperName(PpCreatureId dex, char* out, int16_t cap)
{
  if (cap <= 0) {
    return;
  }
  PpCreature c;
  const char* src = ppGachiCreature(dex, c) ? c.name : "?";
  int16_t i = 0;
  for (; i < cap - 1 && src[i] != '\0'; ++i) {
    char ch = src[i];
    out[i] = (ch >= 'a' && ch <= 'z') ? static_cast<char>(ch - 'a' + 'A') : ch;
  }
  out[i] = '\0';
}

void ppGachiDrawTallCard(Adafruit_GFX& gfx, int16_t w, int16_t h, const PpGachiCard& card,
                         const PpGachiHomeLines& header, const PpMenuColors& colors)
{
  PpGachiTallLayout L;
  if (!ppGachiTallHome(w, h, L)) {
    ppGachiDrawCard(gfx, w, h, card, colors);
    return;
  }
  gfx.setTextWrap(false);
  const PpGachiTallCard& t = card.tall;
  if (t.look == PP_CARD_LOOK_FIGHT) {
    gfx.fillScreen(colors.bg);
    drawTallHeader(gfx, L, header, colors);
    drawVersus(gfx, w, t.opponentDex, colors);
    drawFighter(gfx, PP_ART_PET, card.dex, card.shiny, static_cast<int16_t>(w / 2), 1, 164, colors);
    if (t.fightMark == 1) {
      heart13(gfx, 90, 45, kHeartPink);
      heart13(gfx, 118, 47, kHeartPink);
      heart13(gfx, 104, 61, kHeartPink);
    } else if (t.fightMark == 2) {
      star9(gfx, 82, 48, kStarYellow);
      star9(gfx, 56, 58, kStarYellow);
      star9(gfx, 108, 58, kStarYellow);
    }
    drawScoreLine(gfx, 168, t.myWins, t.theirWins, colors);
    drawCardBody(gfx, w, h, t, 190, 230, colors);
    return;
  }
  drawStageCardFrame(gfx, w, h, L, header, t.caption, colors);
  drawCardBody(gfx, w, h, t, 204, 238, colors);
}

void ppGachiDrawTallCaption(Adafruit_GFX& gfx, int16_t w, int16_t h, const char* caption, const PpMenuColors& colors)
{
  PpGachiTallLayout L;
  if (!ppGachiTallHome(w, h, L)) {
    return;
  }
  gfx.setTextWrap(false);
  gfx.fillRect(L.bar.x, L.bar.y, L.bar.w, L.bar.h, colors.bg);
  if (caption != nullptr) {
    printInRect(gfx, L.bar, caption, 1, colors.fg, 1);
  }
}

void ppGachiDrawTallBattle(Adafruit_GFX& gfx, int16_t w, int16_t h, const PpGachiBattle& battle, bool roundShowing,
                           PpCreatureId myDex, bool myShiny, const PpGachiHomeLines& header, const PpMenuColors& colors)
{
  PpGachiTallLayout L;
  if (!ppGachiTallHome(w, h, L)) {
    ppGachiDrawBattle(gfx, w, h, battle, roundShowing, myDex, myShiny, colors);
    return;
  }
  gfx.fillScreen(colors.bg);
  gfx.setTextWrap(false);
  drawTallHeader(gfx, L, header, colors);
  drawVersus(gfx, w, battle.opponentDex, colors);
  // Fixed anchors on a diagonal: the opponent at the top right facing left, the pet at
  // the lower left facing right, drawn over it.
  drawFighter(gfx, PP_ART_GUEST, battle.opponentDex, false, 166, 2, 138, colors);
  drawFighter(gfx, PP_ART_PET, myDex, myShiny, 6, 0, 164, colors);
  drawScoreLine(gfx, 168, battle.myWins, battle.theirWins, colors);
  int16_t hintY = static_cast<int16_t>(h - PP_GACHI_TALL_MARGIN - 4 - 8);
  if (!roundShowing) {
    PpGachiBattleLayout bl;
    ppGachiBattleLayout(w, h, bl);
    for (uint8_t i = 0; i < PP_PICK_COUNT; ++i) {
      drawPickButton(gfx, bl.picks[i], ppGachiPickName(static_cast<PpGachiPick>(i)), battle.cursor == i, colors);
    }
    printCut(gfx, kHintX, hintY, PP_GACHI_BATTLE_HINT_LEFT, 7, 1, kLabel);
    printRightAt(gfx, 162, hintY, PP_GACHI_BATTLE_HINT_RIGHT, 1, kLabel);
    return;
  }
  printCut(gfx, 10, 182, "YOU", 3, 1, kLabel);
  printRightAt(gfx, 162, 182, "THEM", 1, kLabel);
  const char* mine = ppGachiPickName(battle.myPick);
  const char* theirs = ppGachiPickName(battle.theirPick);
  printCut(gfx, 10, 194, mine, static_cast<int16_t>(strlen(mine)), 2, colors.fg);
  printRightAt(gfx, 162, 194, theirs, 2, colors.fg);
  const char* word = "TIE";
  uint16_t color = kLabel;
  char why[24];
  int16_t pos = 0;
  why[0] = '\0';
  if (battle.lastRound == PP_ROUND_WIN) {
    word = "WIN";
    color = kWinGreen;
    putStr(why, sizeof(why), pos, mine);
    putStr(why, sizeof(why), pos, " BEATS ");
    putStr(why, sizeof(why), pos, theirs);
  } else if (battle.lastRound == PP_ROUND_LOSE) {
    word = "LOSE";
    color = kLoseRed;
    putStr(why, sizeof(why), pos, theirs);
    putStr(why, sizeof(why), pos, " BEATS ");
    putStr(why, sizeof(why), pos, mine);
  } else {
    putStr(why, sizeof(why), pos, "BOTH PICKED ");
    putStr(why, sizeof(why), pos, mine);
  }
  centreAt(gfx, w, 224, word, 3, color);
  centreAt(gfx, w, 262, why, 1, colors.fg);
  printCut(gfx, kHintX, hintY, "A:next", 6, 1, kLabel);
}

void ppGachiDrawTallConfirm(Adafruit_GFX& gfx, int16_t w, int16_t h, const char* caption, const char* question,
                            const char* yes, const char* detail, uint8_t cursor, const PpGachiHomeLines& header,
                            const PpMenuColors& colors)
{
  PpGachiTallLayout L;
  if (!ppGachiTallHome(w, h, L)) {
    return;
  }
  gfx.setTextWrap(false);
  drawStageCardFrame(gfx, w, h, L, header, caption, colors);
  printInRect(gfx, L.nameRow, question != nullptr ? question : "", 2, colors.fg, 1);
  drawPickButton(gfx, L.slotFeed, "KEEP", cursor == 0, colors);
  drawPickButton(gfx, L.slotFight, yes != nullptr ? yes : "YES", cursor == 1, colors);
  if (detail != nullptr) {
    printInRect(gfx, L.counterRow, detail, 1, colors.fg, 1);
  }
  printCut(gfx, kHintX, L.hintRow.y, "A:choose", 8, 1, kLabel);
  printRightAt(gfx, 162, L.hintRow.y, "B:next", 1, kLabel);
}

#endif  // PP_HAS_DISPLAY
