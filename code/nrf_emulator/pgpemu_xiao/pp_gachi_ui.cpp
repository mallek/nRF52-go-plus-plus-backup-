#include "pp_gachi_ui.h"

#if PP_HAS_DISPLAY

#include <string.h>

#include "pp_gachi_sprites.h"
#include "pp_gachi_stage_draw.h"
#include "pp_gachi_tuning.h"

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

// ---------------------------------------------------------------- tall home layout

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

// A track row: its word, then five pips filled by the share of the stage's need.
void drawTallTrack(Adafruit_GFX& gfx, const PpRect& r, const char* word, uint8_t value, uint8_t need,
                   const PpMenuColors& colors)
{
  printInRect(gfx, r, word, PP_GACHI_TALL_TRACK_SIZE, colors.fg, 0);
  int16_t px = static_cast<int16_t>(r.x + ppGachiTextW("FOOD", PP_GACHI_TALL_TRACK_SIZE) + 6);
  int16_t pitch = static_cast<int16_t>((r.x + r.w - px) / PP_GACHI_TRACK_PIPS);
  if (pitch > 12) {
    pitch = 12;
  }
  int16_t pipW = static_cast<int16_t>(pitch - 2);
  int16_t pipH = 12;
  int16_t py = static_cast<int16_t>(r.y + (r.h - pipH) / 2);
  uint8_t on = ppGachiTrackPips(value, need);
  for (uint8_t i = 0; i < PP_GACHI_TRACK_PIPS; ++i) {
    int16_t sx = static_cast<int16_t>(px + i * pitch);
    if (i < on) {
      gfx.fillRect(sx, py, pipW, pipH, colors.fg);
    } else {
      gfx.drawRect(sx, py, pipW, pipH, colors.dim);
    }
  }
}

// A touch button: a rounded outline (two pixels when it can be used) and its text.
void drawTallButton(Adafruit_GFX& gfx, const PpRect& r, const char* label, bool enabled, const PpMenuColors& colors)
{
  uint16_t edge = enabled ? colors.accent : colors.dim;
  gfx.drawRoundRect(r.x, r.y, r.w, r.h, 5, edge);
  if (enabled) {
    gfx.drawRoundRect(static_cast<int16_t>(r.x + 1), static_cast<int16_t>(r.y + 1), static_cast<int16_t>(r.w - 2),
                      static_cast<int16_t>(r.h - 2), 4, edge);
  }
  printInRect(gfx, r, label, PP_GACHI_TALL_BUTTON_SIZE, enabled ? colors.fg : colors.dim, 1);
}

void drawTallLines(Adafruit_GFX& gfx, int16_t w, int16_t h, const PpGachiTallLayout& L, const PpGachiState& st,
                   const PpGachiHomeLines& lines, const PpMenuColors& colors)
{
  int16_t top = static_cast<int16_t>(L.stage.y + L.stage.h);
  gfx.setTextWrap(false);
  gfx.fillRect(0, top, w, static_cast<int16_t>(h - top), colors.bg);

  if (!st.hasPet) {
    // The waiting text, two small lines around the name line.
    const char* a = ppGachiDexEmpty(st) ? "Catch a Pokemon" : "Your next pet is";
    const char* b = ppGachiDexEmpty(st) ? "to meet your first pet" : "one catch away";
    printInRect(gfx, L.waitUpper, a, 1, colors.fg, 1);
    printInRect(gfx, L.waitLower, b, 1, colors.dim, 1);
  } else {
    char name[40];
    petNameText(st, name, sizeof(name));
    uint8_t size = ppGachiTextW(name, PP_GACHI_TALL_NAME_SIZE) <= L.nameLine.w ? PP_GACHI_TALL_NAME_SIZE : 1;
    printInRect(gfx, L.nameLine, name, size, colors.fg, 1);
    const PpPack& pack = ppGachiActivePack();
    if (ppGachiReady(st, pack)) {
      PpRect column = {L.trackFood.x, L.trackFood.y, L.trackFood.w,
                       static_cast<int16_t>(L.trackXp.y + L.trackXp.h - L.trackFood.y)};
      printInRect(gfx, column, "READY", PP_GACHI_TALL_READY_SIZE, colors.accent, 1);
    } else {
      uint8_t need = ppGachiNeed(st, pack);
      drawTallTrack(gfx, L.trackFood, "FOOD", st.nutrition, need, colors);
      drawTallTrack(gfx, L.trackJoy, "JOY", st.happiness, need, colors);
      drawTallTrack(gfx, L.trackXp, "XP", st.experience, need, colors);
    }
  }

  char feed[16];
  char play[16];
  char battle[16];
  ppGachiTallButtonLabel(feed, sizeof(feed), PP_TOUCH_FEED, st.berries);
  ppGachiTallButtonLabel(play, sizeof(play), PP_TOUCH_PLAY, 0);
  ppGachiTallButtonLabel(battle, sizeof(battle), PP_TOUCH_BATTLE, st.opponentCount);
  // Enabled exactly when a tap on it acts (ppGachiTallButtonLive), FULL included.
  drawTallButton(gfx, L.feed, lines.feedLabel != nullptr ? lines.feedLabel : feed,
                 ppGachiTallButtonLive(PP_TOUCH_FEED, st.hasPet), colors);
  drawTallButton(gfx, L.play, play, ppGachiTallButtonLive(PP_TOUCH_PLAY, st.hasPet), colors);
  drawTallButton(gfx, L.battle, lines.battleLabel != nullptr ? lines.battleLabel : battle,
                 ppGachiTallButtonLive(PP_TOUCH_BATTLE, st.hasPet), colors);

  // One bottom line: the countdown when there is one, else the counters or the warning.
  if (lines.pantryOverride != nullptr) {
    printInRect(gfx, L.bottomLine, lines.pantryOverride, PP_GACHI_TALL_BOTTOM_SIZE, colors.fg, 1);
  } else if (lines.bottom != nullptr) {
    printInRect(gfx, L.bottomLine, lines.bottom, PP_GACHI_TALL_BOTTOM_SIZE, lines.bottomColor, 1);
  }
}

void drawTallHome(Adafruit_GFX& gfx, int16_t w, int16_t h, const PpGachiTallLayout& L, const PpGachiState& st,
                  const PpGachiHomeLines& lines, const PpMenuColors& colors)
{
  // The top band and the strips beside the stage; the stage itself is the caller's.
  int16_t right = static_cast<int16_t>(L.stage.x + L.stage.w);
  gfx.fillRect(0, 0, w, L.stage.y, colors.bg);
  gfx.fillRect(0, L.stage.y, L.stage.x, L.stage.h, colors.bg);
  gfx.fillRect(right, L.stage.y, static_cast<int16_t>(w - right), L.stage.h, colors.bg);
  gfx.setTextWrap(false);
  if (lines.topLeft != nullptr) {
    printInRect(gfx, L.identity, lines.topLeft, PP_GACHI_TALL_TOP_SIZE, colors.fg, 0);
  }
  if (lines.battery.present) {
    ppGachiDrawBatteryIcon(gfx, L.battery, lines.battery, colors);
  }
  if (lines.topRight != nullptr) {
    printInRect(gfx, L.linkWord, lines.topRight, PP_GACHI_TALL_TOP_SIZE, lines.topRightColor, 2);
  }
  drawTallLines(gfx, w, h, L, st, lines, colors);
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

int16_t ppGachiHomeLinesTop(int16_t w, int16_t h)
{
  PpGachiTallLayout tall;
  if (ppGachiTallHome(w, h, tall)) {
    return static_cast<int16_t>(tall.stage.y + tall.stage.h);
  }
  return static_cast<int16_t>(h * 55 / 100 + 2);
}

int16_t ppGachiCardBandBottom(int16_t w, int16_t h)
{
  (void)w;
  return static_cast<int16_t>(h * 55 / 100 + 2);
}

void ppGachiDrawSprite(Adafruit_GFX& gfx, int16_t x, int16_t y, int16_t boxW, int16_t boxH, PpArtRole role, uint8_t dex, bool shiny, const PpMenuColors& colors)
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

void ppGachiDrawBattle(Adafruit_GFX& gfx, int16_t w, int16_t h, const PpGachiBattle& battle, bool roundShowing, uint8_t myDex, bool myShiny, const PpMenuColors& colors)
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

#endif  // PP_HAS_DISPLAY
