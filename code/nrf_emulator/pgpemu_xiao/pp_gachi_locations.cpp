#include "pp_gachi_locations.h"

namespace {

const char* const kNames[PP_LOC_COUNT] = {"MEADOW", "FOREST", "BEACH", "CAMP",   "POND",
                                          "SNOW",   "DESERT", "CAVE",  "CLOUDS", "MOON"};

const char* const kChase[PP_LOC_COUNT] = {
    "CHASING A BUTTERFLY", "CHASING A LEAF",      "CHASING A BALL",       "CHASING A FIREFLY",
    "CHASING A DRAGONFLY", "CHASING A SNOWFLAKE", "CHASING A TUMBLEWEED", "CHASING A WISP",
    "CHASING A STAR",      "CHASING A COMET"};

}  // namespace

const char* ppLocationName(uint8_t loc)
{
  if (loc >= PP_LOC_COUNT) {
    return kNames[0];
  }
  return kNames[loc];
}

const char* ppLocationChaseText(uint8_t loc)
{
  if (loc >= PP_LOC_COUNT) {
    return kChase[0];
  }
  return kChase[loc];
}

#if PP_HAS_DISPLAY

namespace {

// 0xRRGGBB to RGB565.
constexpr uint16_t hx(uint32_t c)
{
  return static_cast<uint16_t>(((c >> 8) & 0xF800) | ((c >> 5) & 0x07E0) | ((c >> 3) & 0x001F));
}

constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b)
{
  return static_cast<uint16_t>(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

constexpr uint16_t kBlack = 0x0000;
constexpr uint16_t kWhite = 0xFFFF;

// The lighter strip under the walk area at night.
constexpr int16_t kMoonlitTop = 118;
constexpr uint8_t kMoonlitPct = 45;

enum Kind : uint8_t { K_BAND, K_RECT, K_RRECT, K_CIRCLE, K_RING, K_TRI, K_MARKS };

enum Flag : uint8_t {
  F_DAY = 1,      // not drawn at night
  F_NIGHT = 2,    // not drawn by day
  F_GROUND = 4,   // the ground band; its colour feeds the shadow and the moonlit strip
  F_MOONLIT = 8,  // at night the moonlit strip is drawn right after this layer
};

struct Mark {
  uint8_t x;
  uint8_t y;
};

// v holds the shape's numbers:
//   band  y0, y1 (y1 not drawn)
//   rect  x, y, w, h        rrect x, y, w, h, r
//   circle cx, cy, r        ring  cx, cy, r, thickness (inward from r)
//   tri   x1, y1, x2, y2, x3, y3
//   marks count (positions in `marks`)
struct Layer {
  uint8_t kind;
  uint8_t flags;
  int16_t v[6];
  uint16_t day;
  uint16_t night;
  const Mark* marks;
};

constexpr Layer band(int16_t y0, int16_t y1, uint32_t d, uint32_t n, uint8_t f = 0)
{
  return Layer{K_BAND, f, {y0, y1, 0, 0, 0, 0}, hx(d), hx(n), nullptr};
}

constexpr Layer rect(int16_t x, int16_t y, int16_t w, int16_t h, uint32_t d, uint32_t n, uint8_t f = 0)
{
  return Layer{K_RECT, f, {x, y, w, h, 0, 0}, hx(d), hx(n), nullptr};
}

constexpr Layer rrect(int16_t x, int16_t y, int16_t w, int16_t h, int16_t r, uint32_t d, uint32_t n, uint8_t f = 0)
{
  return Layer{K_RRECT, f, {x, y, w, h, r, 0}, hx(d), hx(n), nullptr};
}

constexpr Layer circ(int16_t cx, int16_t cy, int16_t r, uint32_t d, uint32_t n, uint8_t f = 0)
{
  return Layer{K_CIRCLE, f, {cx, cy, r, 0, 0, 0}, hx(d), hx(n), nullptr};
}

constexpr Layer ring(int16_t cx, int16_t cy, int16_t r, int16_t t, uint32_t d, uint32_t n, uint8_t f = 0)
{
  return Layer{K_RING, f, {cx, cy, r, t, 0, 0}, hx(d), hx(n), nullptr};
}

constexpr Layer tri(int16_t x1, int16_t y1, int16_t x2, int16_t y2, int16_t x3, int16_t y3, uint32_t d, uint32_t n,
                    uint8_t f = 0)
{
  return Layer{K_TRI, f, {x1, y1, x2, y2, x3, y3}, hx(d), hx(n), nullptr};
}

constexpr Layer marks(const Mark* m, int16_t count, uint32_t d, uint32_t n, uint8_t f = 0)
{
  return Layer{K_MARKS, f, {count, 0, 0, 0, 0, 0}, hx(d), hx(n), m};
}

// Night stars shared by every location with a night sky.
const Mark kStars[] = {{70, 10}, {14, 12}, {96, 26}, {40, 30}, {60, 44}, {22, 48}};
const Mark kMoonStars[] = {{70, 10}, {14, 12}, {40, 30}, {84, 30}, {60, 44}, {22, 48}, {96, 60}, {146, 70}};
const Mark kTufts[] = {{132, 124}, {12, 126}, {106, 141}, {30, 112}, {46, 138}, {146, 112}};
const Mark kShells[] = {{140, 116}, {14, 130}, {124, 140}};
const Mark kEmbers[] = {{114, 99}, {120, 98}, {126, 99}};
const Mark kReedHeads[] = {{128, 84}, {134, 90}};
const Mark kGlints[] = {{19, 74}, {130, 70}, {30, 92}, {142, 94}};

const Layer kMeadow[] = {
    band(0, 26, 0x418de6, 0x0e143a),
    band(26, 52, 0x62a5f6, 0x141e50),
    band(52, 78, 0x83bef6, 0x1c2a66),
    band(78, 104, 0xacd6ff, 0x26387c),
    circ(128, 22, 14, 0xffe652, 0xececc8),
    circ(120, 17, 13, 0, 0x0e143a, F_NIGHT),
    marks(kStars, 6, 0, 0xffffff, F_NIGHT),
    circ(62, 214, 140, 0x7bba5a, 0x245434),
    circ(218, 222, 140, 0x62aa4a, 0x1e482e),
    band(104, 149, 0x419539, 0x184026, F_GROUND | F_MOONLIT),
    band(104, 105, 0x317929, 0x10301c),
    marks(kTufts, 6, 0x296929, 0x0e2818),
};

const Layer kForest[] = {
    band(0, 26, 0x4696aa, 0x0e143a),
    band(26, 52, 0x60acb4, 0x141e50),
    band(52, 78, 0x7cc2be, 0x1c2a66),
    band(78, 104, 0x96d2c8, 0x26387c),
    marks(kStars, 6, 0, 0xffffff, F_NIGHT),
    band(56, 104, 0x22663c, 0x0e281e),
    circ(4, 56, 20, 0x287842, 0x123424),
    circ(34, 56, 20, 0x287842, 0x123424),
    circ(64, 56, 20, 0x287842, 0x123424),
    circ(94, 56, 20, 0x287842, 0x123424),
    circ(124, 56, 20, 0x287842, 0x123424),
    circ(154, 56, 20, 0x287842, 0x123424),
    rect(18, 34, 10, 70, 0x604024, 0x281c16),
    rect(84, 34, 10, 70, 0x604024, 0x281c16),
    rect(136, 34, 10, 70, 0x604024, 0x281c16),
    circ(23, 26, 26, 0x348c4a, 0x163e28),
    circ(89, 26, 26, 0x348c4a, 0x163e28),
    circ(141, 26, 26, 0x348c4a, 0x163e28),
    band(104, 149, 0x3a803e, 0x143822, F_GROUND | F_MOONLIT),
    band(104, 105, 0x286030, 0x0c2418),
};

const Layer kBeach[] = {
    band(0, 26, 0x418de6, 0x0e143a),
    band(26, 52, 0x62a5f6, 0x141e50),
    band(52, 78, 0x83bef6, 0x1c2a66),
    band(78, 104, 0xacd6ff, 0x26387c),
    circ(128, 22, 14, 0xffe652, 0xececc8),
    circ(120, 17, 13, 0, 0x0e143a, F_NIGHT),
    marks(kStars, 6, 0, 0xffffff, F_NIGHT),
    band(78, 94, 0x2878dc, 0x0c1e5a),
    band(94, 103, 0x46a0eb, 0x143074),
    band(103, 104, 0xffffff, 0x7882a0),
    band(104, 149, 0xecd696, 0x4a4654, F_GROUND | F_MOONLIT),
    rect(18, 48, 6, 58, 0x966432, 0x322622),
    tri(21, 50, 0, 58, 10, 44, 0x289646, 0x123828),
    tri(21, 50, 44, 58, 34, 44, 0x289646, 0x123828),
    tri(21, 50, 4, 36, 16, 38, 0x34aa54, 0x16422e),
    tri(21, 50, 40, 36, 28, 38, 0x34aa54, 0x16422e),
    marks(kShells, 3, 0xffffff, 0x78788c),
};

const Layer kCamp[] = {
    band(0, 26, 0x3c3c8c, 0x0e143a),
    band(26, 52, 0x8c5a96, 0x141e50),
    band(52, 78, 0xe6826e, 0x1c2a66),
    band(78, 104, 0xfab46e, 0x26387c),
    marks(kStars, 6, 0, 0xffffff, F_NIGHT),
    circ(128, 22, 12, 0, 0xececc8, F_NIGHT),
    circ(121, 18, 11, 0, 0x0e143a, F_NIGHT),
    tri(60, 104, 84, 104, 72, 62, 0x1e463c, 0x0c1e22),
    tri(82, 104, 106, 104, 94, 72, 0x1e463c, 0x0c1e22),
    tri(132, 104, 156, 104, 144, 62, 0x1e463c, 0x0c1e22),
    tri(-6, 104, 18, 104, 6, 72, 0x1e463c, 0x0c1e22),
    band(104, 149, 0x46783c, 0x163624, F_GROUND | F_MOONLIT),
    tri(16, 104, 60, 104, 38, 64, 0xdc5a3c, 0x5a2c2c),
    tri(31, 104, 45, 104, 38, 82, 0x78281e, 0x281418),
    rect(108, 100, 24, 5, 0x6e4628, 0x32221a),
    tri(111, 100, 129, 100, 120, 76, 0xffa500, 0, F_DAY),
    tri(115, 100, 125, 100, 120, 86, 0xffe652, 0, F_DAY),
    marks(kEmbers, 3, 0, 0xff3030, F_NIGHT),
};

const Layer kPond[] = {
    band(0, 26, 0x418de6, 0x0e143a),
    band(26, 52, 0x62a5f6, 0x141e50),
    band(52, 78, 0x83bef6, 0x1c2a66),
    band(78, 104, 0xacd6ff, 0x26387c),
    circ(128, 22, 14, 0xffe652, 0xececc8),
    circ(120, 17, 13, 0, 0x0e143a, F_NIGHT),
    marks(kStars, 6, 0, 0xffffff, F_NIGHT),
    circ(96, 220, 150, 0x7bba5a, 0x245434),
    band(104, 149, 0x419539, 0x184026, F_GROUND | F_MOONLIT),
    rrect(12, 108, 132, 22, 11, 0x4696e6, 0x142c6e),
    circ(40, 118, 5, 0x3caa50, 0x18462c),
    circ(96, 122, 6, 0x3caa50, 0x18462c),
    rect(128, 84, 2, 28, 0x3c6e32, 0x18321e),
    rect(134, 90, 2, 22, 0x3c6e32, 0x18321e),
    marks(kReedHeads, 2, 0x785028, 0x32241a),
};

const Layer kSnow[] = {
    band(0, 26, 0x96beeb, 0x0e143a),
    band(26, 52, 0xafd0f2, 0x141e50),
    band(52, 78, 0xc8e0f8, 0x1c2a66),
    band(78, 104, 0xe0eefc, 0x26387c),
    circ(128, 22, 14, 0xffe652, 0xececc8),
    circ(120, 17, 13, 0, 0x0e143a, F_NIGHT),
    marks(kStars, 6, 0, 0xffffff, F_NIGHT),
    tri(-10, 104, 44, 36, 98, 104, 0xc8d2e6, 0x3c466e),
    tri(58, 104, 112, 50, 166, 104, 0xb4c3de, 0x323c64),
    tri(32, 52, 44, 36, 56, 52, 0xffffff, 0x96a0c8),
    tri(101, 64, 112, 50, 123, 64, 0xffffff, 0x96a0c8),
    band(104, 149, 0xf4f8ff, 0x6e7caa, F_GROUND | F_MOONLIT),
    tri(128, 104, 146, 104, 137, 72, 0x286e50, 0x102c28),
    tri(133, 80, 141, 80, 137, 72, 0xffffff, 0x96a0c8),
    circ(30, 112, 12, 0xe2eafa, 0x606c98),
    circ(96, 114, 14, 0xe2eafa, 0x606c98),
};

const Layer kDesert[] = {
    band(0, 26, 0x5aaaf0, 0x0e143a),
    band(26, 52, 0x82c3f5, 0x141e50),
    band(52, 78, 0xb4d7f0, 0x1c2a66),
    band(78, 104, 0xf5dcaa, 0x26387c),
    circ(126, 26, 18, 0xffe652, 0xececc8),
    circ(117, 20, 16, 0, 0x0e143a, F_NIGHT),
    marks(kStars, 6, 0, 0xffffff, F_NIGHT),
    circ(40, 196, 104, 0xecbe6e, 0x463846),
    circ(134, 206, 112, 0xe0ac5c, 0x3c3040),
    band(104, 149, 0xf0c878, 0x4e404e, F_GROUND | F_MOONLIT),
    rect(24, 70, 8, 34, 0x328c50, 0x143c32),
    rect(14, 84, 10, 4, 0x328c50, 0x143c32),
    rect(14, 76, 4, 8, 0x328c50, 0x143c32),
    rect(32, 90, 10, 4, 0x328c50, 0x143c32),
    rect(38, 80, 4, 10, 0x328c50, 0x143c32),
};

const Layer kCave[] = {
    band(0, 26, 0x1e1632, 0x080610),
    band(26, 52, 0x261c40, 0x0c0918),
    band(52, 78, 0x2e224e, 0x100c20),
    band(78, 104, 0x382a5c, 0x141028),
    tri(8, 0, 24, 0, 16, 30, 0x140e22, 0x040308),
    tri(40, 0, 56, 0, 48, 18, 0x140e22, 0x040308),
    tri(70, 0, 86, 0, 78, 38, 0x140e22, 0x040308),
    tri(104, 0, 120, 0, 112, 22, 0x140e22, 0x040308),
    tri(132, 0, 148, 0, 140, 32, 0x140e22, 0x040308),
    band(104, 149, 0x483a64, 0x1a142a, F_GROUND | F_MOONLIT),
    tri(12, 104, 26, 104, 19, 66, 0x50e6f0, 0x184656),
    tri(24, 104, 36, 104, 32, 82, 0x96f5fa, 0x225a68),
    tri(122, 104, 138, 104, 130, 60, 0xf064dc, 0x562250),
    tri(136, 104, 148, 104, 143, 84, 0xfaa0eb, 0x683260),
    marks(kGlints, 4, 0xffffff, 0, F_DAY),
};

// The cloud bumps share the floor colour, so the moonlit strip goes after the last
// bump; otherwise the taller bumps would cut dark notches into it.
const Layer kClouds[] = {
    band(0, 26, 0x3c78eb, 0x0e143a),
    band(26, 52, 0x5a96f5, 0x141e50),
    band(52, 78, 0x82b4fa, 0x1c2a66),
    band(78, 104, 0xb4d2ff, 0x26387c),
    circ(128, 22, 14, 0xffe652, 0xececc8),
    circ(120, 17, 13, 0, 0x0e143a, F_NIGHT),
    marks(kStars, 6, 0, 0xffffff, F_NIGHT),
    ring(60, 112, 62, 4, 0xf05a5a, 0, F_DAY),
    ring(60, 112, 58, 4, 0xffdc5a, 0, F_DAY),
    ring(60, 112, 54, 4, 0x5aa0f0, 0, F_DAY),
    band(104, 149, 0xfafaff, 0x5a6496, F_GROUND),
    circ(10, 104, 12, 0xfafaff, 0x5a6496),
    circ(34, 104, 16, 0xfafaff, 0x5a6496),
    circ(62, 104, 12, 0xfafaff, 0x5a6496),
    circ(88, 104, 15, 0xfafaff, 0x5a6496),
    circ(114, 104, 12, 0xfafaff, 0x5a6496),
    circ(140, 104, 16, 0xfafaff, 0x5a6496, F_MOONLIT),
};

const Layer kMoon[] = {
    band(0, 26, 0x000000, 0x000000),
    band(26, 52, 0x04040c, 0x000000),
    band(52, 78, 0x080814, 0x020208),
    band(78, 104, 0x0c0c1c, 0x04040c),
    marks(kMoonStars, 8, 0xffffff, 0x9696aa),
    circ(118, 34, 20, 0x3c82e6, 0x162c5c),
    circ(110, 28, 7, 0x46b45a, 0x1a4032),
    circ(126, 42, 5, 0x46b45a, 0x1a4032),
    circ(78, 330, 232, 0xaaaab4, 0x404050),
    band(104, 149, 0xaaaab4, 0x404050, F_GROUND | F_MOONLIT),
    rrect(16, 116, 28, 8, 4, 0x82828e, 0x2c2c3a),
    rrect(96, 124, 36, 9, 4, 0x82828e, 0x2c2c3a),
    rrect(62, 108, 16, 5, 2, 0x82828e, 0x2c2c3a),
};

struct LocDef {
  const Layer* layers;
  uint8_t count;
};

template <unsigned N>
constexpr LocDef def(const Layer (&l)[N])
{
  return LocDef{l, static_cast<uint8_t>(N)};
}

const LocDef kLocs[PP_LOC_COUNT] = {def(kMeadow), def(kForest), def(kBeach), def(kCamp),   def(kPond),
                                    def(kSnow),   def(kDesert), def(kCave),  def(kClouds), def(kMoon)};

const LocDef& locDef(uint8_t loc)
{
  if (loc >= PP_LOC_COUNT) {
    return kLocs[0];
  }
  return kLocs[loc];
}

// Inclusive drawing limits.
struct Clip {
  int16_t x0;
  int16_t y0;
  int16_t x1;
  int16_t y1;
};

constexpr Clip kScene = {0, 0, PP_LOC_W - 1, PP_LOC_H - 1};

Clip gfxClip(const Adafruit_GFX& gfx)
{
  return Clip{0, 0, static_cast<int16_t>(gfx.width() - 1), static_cast<int16_t>(gfx.height() - 1)};
}

int32_t isqrt(int32_t v)
{
  if (v <= 0) {
    return 0;
  }
  int32_t r = 0;
  int32_t bit = 1L << 30;
  while (bit > v) {
    bit >>= 2;
  }
  while (bit != 0) {
    if (v >= r + bit) {
      v -= r + bit;
      r = (r >> 1) + bit;
    } else {
      r >>= 1;
    }
    bit >>= 2;
  }
  return r;
}

void span(Adafruit_GFX& gfx, const Clip& c, int32_t xa, int32_t xb, int32_t y, uint16_t color)
{
  if (y < c.y0 || y > c.y1) {
    return;
  }
  if (xa < c.x0) {
    xa = c.x0;
  }
  if (xb > c.x1) {
    xb = c.x1;
  }
  if (xb < xa) {
    return;
  }
  gfx.drawFastHLine(static_cast<int16_t>(xa), static_cast<int16_t>(y), static_cast<int16_t>(xb - xa + 1), color);
}

void fillClipped(Adafruit_GFX& gfx, const Clip& c, int32_t x, int32_t y, int32_t w, int32_t h, uint16_t color)
{
  int32_t xa = x < c.x0 ? c.x0 : x;
  int32_t ya = y < c.y0 ? c.y0 : y;
  int32_t xb = x + w - 1 > c.x1 ? c.x1 : x + w - 1;
  int32_t yb = y + h - 1 > c.y1 ? c.y1 : y + h - 1;
  if (xb < xa || yb < ya) {
    return;
  }
  gfx.fillRect(static_cast<int16_t>(xa), static_cast<int16_t>(ya), static_cast<int16_t>(xb - xa + 1),
               static_cast<int16_t>(yb - ya + 1), color);
}

// Half width of a circle of radius r at row offset dy, or -1 when the row misses it.
// Uses r*r + r so small circles get round tops instead of one-pixel nubs.
int32_t halfWidth(int32_t r, int32_t dy)
{
  int32_t rest = r * r + r - dy * dy;
  if (rest < 0) {
    return -1;
  }
  return isqrt(rest);
}

void fillCircleClipped(Adafruit_GFX& gfx, const Clip& c, int32_t cx, int32_t cy, int32_t r, uint16_t color)
{
  int32_t ya = cy - r < c.y0 ? c.y0 : cy - r;
  int32_t yb = cy + r > c.y1 ? c.y1 : cy + r;
  for (int32_t y = ya; y <= yb; y++) {
    int32_t hw = halfWidth(r, y - cy);
    if (hw >= 0) {
      span(gfx, c, cx - hw, cx + hw, y, color);
    }
  }
}

// A ring t pixels thick, from radius r inward (r - t + 1 .. r).
void ringClipped(Adafruit_GFX& gfx, const Clip& c, int32_t cx, int32_t cy, int32_t r, int32_t t, uint16_t color)
{
  int32_t ya = cy - r < c.y0 ? c.y0 : cy - r;
  int32_t yb = cy + r > c.y1 ? c.y1 : cy + r;
  for (int32_t y = ya; y <= yb; y++) {
    int32_t dy = y - cy;
    int32_t ho = halfWidth(r, dy);
    if (ho < 0) {
      continue;
    }
    int32_t hi = halfWidth(r - t, dy);
    if (hi < 0 || r - t < 0) {
      span(gfx, c, cx - ho, cx + ho, y, color);
    } else {
      span(gfx, c, cx - ho, cx - hi - 1, y, color);
      span(gfx, c, cx + hi + 1, cx + ho, y, color);
    }
  }
}

// a / b rounded to nearest, b > 0.
int32_t roundDiv(int32_t a, int32_t b)
{
  if (a >= 0) {
    return (a + b / 2) / b;
  }
  return -((-a + b / 2) / b);
}

void triClipped(Adafruit_GFX& gfx, const Clip& c, const int16_t* v, uint16_t color)
{
  int32_t ymin = v[1];
  int32_t ymax = v[1];
  for (int i = 1; i < 3; i++) {
    if (v[i * 2 + 1] < ymin) {
      ymin = v[i * 2 + 1];
    }
    if (v[i * 2 + 1] > ymax) {
      ymax = v[i * 2 + 1];
    }
  }
  if (ymin < c.y0) {
    ymin = c.y0;
  }
  if (ymax > c.y1) {
    ymax = c.y1;
  }
  for (int32_t y = ymin; y <= ymax; y++) {
    int32_t xa = 0x7FFF;
    int32_t xb = -0x7FFF;
    for (int e = 0; e < 3; e++) {
      int32_t x0 = v[e * 2];
      int32_t y0 = v[e * 2 + 1];
      int32_t x1 = v[((e + 1) % 3) * 2];
      int32_t y1 = v[((e + 1) % 3) * 2 + 1];
      if (y0 > y1) {
        int32_t tx = x0;
        int32_t ty = y0;
        x0 = x1;
        y0 = y1;
        x1 = tx;
        y1 = ty;
      }
      if (y < y0 || y > y1) {
        continue;
      }
      if (y0 == y1) {
        int32_t lo = x0 < x1 ? x0 : x1;
        int32_t hi = x0 < x1 ? x1 : x0;
        if (lo < xa) {
          xa = lo;
        }
        if (hi > xb) {
          xb = hi;
        }
        continue;
      }
      int32_t x = x0 + roundDiv((x1 - x0) * (y - y0), y1 - y0);
      if (x < xa) {
        xa = x;
      }
      if (x > xb) {
        xb = x;
      }
    }
    if (xb >= xa) {
      span(gfx, c, xa, xb, y, color);
    }
  }
}

void rrectClipped(Adafruit_GFX& gfx, const Clip& c, const int16_t* v, uint16_t color)
{
  int16_t x = v[0];
  int16_t y = v[1];
  int16_t w = v[2];
  int16_t h = v[3];
  int16_t r = v[4];
  if (x >= c.x0 && y >= c.y0 && x + w - 1 <= c.x1 && y + h - 1 <= c.y1) {
    gfx.fillRoundRect(x, y, w, h, r, color);
    return;
  }
  // Partly outside: a cross of rects plus four clipped corner circles.
  fillClipped(gfx, c, x + r, y, w - 2 * r, h, color);
  fillClipped(gfx, c, x, y + r, w, h - 2 * r, color);
  fillCircleClipped(gfx, c, x + r, y + r, r, color);
  fillCircleClipped(gfx, c, x + w - 1 - r, y + r, r, color);
  fillCircleClipped(gfx, c, x + r, y + h - 1 - r, r, color);
  fillCircleClipped(gfx, c, x + w - 1 - r, y + h - 1 - r, r, color);
}

void drawLayer(Adafruit_GFX& gfx, const Layer& l, uint16_t color)
{
  const int16_t* v = l.v;
  switch (l.kind) {
    case K_BAND: {
      fillClipped(gfx, kScene, 0, v[0], PP_LOC_W, v[1] - v[0], color);
      break;
    }
    case K_RECT: {
      fillClipped(gfx, kScene, v[0], v[1], v[2], v[3], color);
      break;
    }
    case K_RRECT: {
      rrectClipped(gfx, kScene, v, color);
      break;
    }
    case K_CIRCLE: {
      fillCircleClipped(gfx, kScene, v[0], v[1], v[2], color);
      break;
    }
    case K_RING: {
      ringClipped(gfx, kScene, v[0], v[1], v[2], v[3], color);
      break;
    }
    case K_TRI: {
      triClipped(gfx, kScene, v, color);
      break;
    }
    case K_MARKS: {
      for (int16_t i = 0; i < v[0]; i++) {
        fillClipped(gfx, kScene, l.marks[i].x, l.marks[i].y, 2, 2, color);
      }
      break;
    }
    default: {
      break;
    }
  }
}

uint8_t r8(uint16_t c)
{
  uint8_t v = static_cast<uint8_t>((c >> 11) & 0x1F);
  return static_cast<uint8_t>((v << 3) | (v >> 2));
}

uint8_t g8(uint16_t c)
{
  uint8_t v = static_cast<uint8_t>((c >> 5) & 0x3F);
  return static_cast<uint8_t>((v << 2) | (v >> 4));
}

uint8_t b8(uint16_t c)
{
  uint8_t v = static_cast<uint8_t>(c & 0x1F);
  return static_cast<uint8_t>((v << 3) | (v >> 2));
}

uint8_t mix(uint8_t a, uint8_t b, uint8_t pct)
{
  return static_cast<uint8_t>((a * (100 - pct) + b * pct) / 100);
}

// a moved pct percent toward b.
uint16_t blend(uint16_t a, uint16_t b, uint8_t pct)
{
  return rgb(mix(r8(a), r8(b), pct), mix(g8(a), g8(b), pct), mix(b8(a), b8(b), pct));
}

uint16_t groundColour(const LocDef& d, bool night)
{
  for (uint8_t i = 0; i < d.count; i++) {
    if (d.layers[i].flags & F_GROUND) {
      return night ? d.layers[i].night : d.layers[i].day;
    }
  }
  return kBlack;
}

uint16_t moonlit(const LocDef& d)
{
  return blend(groundColour(d, true), rgb(150, 160, 190), kMoonlitPct);
}

// ---- Toys ----

void disc(Adafruit_GFX& gfx, int16_t cx, int16_t cy, int16_t r, uint16_t color)
{
  fillCircleClipped(gfx, gfxClip(gfx), cx, cy, r, color);
}

void hoop(Adafruit_GFX& gfx, int16_t cx, int16_t cy, int16_t r, int16_t t, uint16_t color)
{
  ringClipped(gfx, gfxClip(gfx), cx, cy, r, t, color);
}

void drawButterfly(Adafruit_GFX& gfx, int16_t cx, int16_t cy, bool beat)
{
  const uint16_t pink = hx(0xff50c8);
  if (!beat) {
    gfx.fillTriangle(cx - 8, cy - 7, cx - 8, cy + 7, cx - 1, cy, pink);
    gfx.fillTriangle(cx + 8, cy - 7, cx + 8, cy + 7, cx + 1, cy, pink);
  } else {
    gfx.fillTriangle(cx - 5, cy - 7, cx - 5, cy + 4, cx - 1, cy - 1, pink);
    gfx.fillTriangle(cx + 5, cy - 7, cx + 5, cy + 4, cx + 1, cy - 1, pink);
  }
  gfx.drawFastVLine(cx, cy - 5, 10, kBlack);
}

void drawLeaf(Adafruit_GFX& gfx, int16_t cx, int16_t cy, bool beat)
{
  const uint16_t leaf = hx(0xd28c28);
  const uint16_t vein = hx(0x784614);
  // Mirrored on the other beat, so it seems to turn as it falls.
  const int16_t s = beat ? -1 : 1;
  const int16_t tipX = static_cast<int16_t>(cx + s * 8);
  const int16_t baseX = static_cast<int16_t>(cx - s * 6);
  const int16_t sideAX = static_cast<int16_t>(cx - s * 3);
  const int16_t sideBX = static_cast<int16_t>(cx + s * 5);
  gfx.fillTriangle(tipX, cy - 7, sideAX, cy - 4, baseX, cy + 5, leaf);
  gfx.fillTriangle(tipX, cy - 7, sideBX, cy + 3, baseX, cy + 5, leaf);
  gfx.drawLine(baseX, cy + 5, tipX, cy - 7, vein);
  gfx.drawLine(baseX, cy + 5, static_cast<int16_t>(cx - s * 8), cy + 7, vein);
}

void drawBall(Adafruit_GFX& gfx, int16_t cx, int16_t cy, bool beat)
{
  const uint16_t orange = rgb(255, 140, 40);
  const uint16_t blue = rgb(40, 120, 220);
  disc(gfx, cx, cy, 8, kBlack);
  disc(gfx, cx, cy, 7, orange);
  // The stripe slides sideways on the other beat, so the ball seems to roll.
  const int16_t sx = static_cast<int16_t>(beat ? cx + 1 : cx - 2);
  const Clip all = gfxClip(gfx);
  for (int16_t dy = -7; dy <= 7; dy++) {
    int32_t hw = halfWidth(7, dy);
    int32_t xa = sx < cx - hw ? cx - hw : sx;
    int32_t xb = sx + 4 > cx + hw ? cx + hw : sx + 4;
    span(gfx, all, xa, xb, cy + dy, blue);
  }
}

void drawFirefly(Adafruit_GFX& gfx, int16_t cx, int16_t cy, bool beat)
{
  hoop(gfx, cx, cy, beat ? 7 : 5, 1, hx(0x78783c));
  gfx.fillRect(cx - 1, cy - 1, 3, 3, hx(0xffe652));
}

void drawDragonfly(Adafruit_GFX& gfx, int16_t cx, int16_t cy, bool beat)
{
  const uint16_t wing = hx(0x78e6f0);
  // Wings up in a V above the body, or down below it on the other beat.
  const int16_t root = static_cast<int16_t>(beat ? cy + 2 : cy - 1);
  const int16_t tip = static_cast<int16_t>(beat ? cy + 7 : cy - 7);
  const int16_t side = static_cast<int16_t>(beat ? cy + 4 : cy - 3);
  gfx.fillTriangle(cx - 1, root, cx - 8, tip, cx - 8, side, wing);
  gfx.fillTriangle(cx - 1, root, cx - 8, tip, cx - 3, tip, wing);
  gfx.fillTriangle(cx + 1, root, cx + 8, tip, cx + 8, side, wing);
  gfx.fillTriangle(cx + 1, root, cx + 8, tip, cx + 3, tip, wing);
  gfx.fillRect(cx - 8, cy, 17, 2, kBlack);
}

void drawSnowflake(Adafruit_GFX& gfx, int16_t cx, int16_t cy, bool beat)
{
  // Dark outer line so the flake still reads on white snow.
  hoop(gfx, cx, cy, 8, 1, rgb(40, 60, 110));
  hoop(gfx, cx, cy, 7, 1, hx(0x78a0dc));
  // Eight spokes, turned by about 22 degrees on the other beat.
  static const int8_t kA[8][2] = {{0, -5}, {0, 5}, {5, 0}, {-5, 0}, {4, -4}, {-4, 4}, {4, 4}, {-4, -4}};
  static const int8_t kB[8][2] = {{2, -5}, {-2, 5}, {5, 2}, {-5, -2}, {5, -2}, {-5, 2}, {-2, -5}, {2, 5}};
  const int8_t(*sp)[2] = beat ? kB : kA;
  for (int i = 0; i < 8; i++) {
    gfx.drawLine(cx, cy, static_cast<int16_t>(cx + sp[i][0]), static_cast<int16_t>(cy + sp[i][1]), kWhite);
  }
}

void drawTumbleweed(Adafruit_GFX& gfx, int16_t cx, int16_t cy, bool beat)
{
  const uint16_t brown = hx(0x8c6032);
  hoop(gfx, cx, cy, 8, 2, brown);
  // Scribbles, mirrored on the other beat so it seems to roll.
  const int16_t s = beat ? -1 : 1;
  static const int8_t kLines[5][4] = {
      {-5, 3, -1, -1}, {-1, -1, 4, -4}, {-3, 5, 2, 1}, {2, 1, 5, -1}, {-5, -2, -2, -5}};
  for (int i = 0; i < 5; i++) {
    gfx.drawLine(static_cast<int16_t>(cx + s * kLines[i][0]), static_cast<int16_t>(cy + kLines[i][1]),
                 static_cast<int16_t>(cx + s * kLines[i][2]), static_cast<int16_t>(cy + kLines[i][3]), brown);
  }
}

void drawWisp(Adafruit_GFX& gfx, int16_t cx, int16_t cy, bool beat)
{
  hoop(gfx, cx, cy, beat ? 7 : 8, 1, kWhite);
  disc(gfx, cx, cy, beat ? 3 : 4, hx(0x78f0fa));
}

void drawShootingStar(Adafruit_GFX& gfx, int16_t cx, int16_t cy, bool beat)
{
  const uint16_t tail = hx(0xfff0a0);
  const uint16_t star = hx(0xffe652);
  const int16_t sx = static_cast<int16_t>(cx + 3);
  const int16_t sy = static_cast<int16_t>(cy - 2);
  const int16_t len = beat ? 9 : 12;
  gfx.drawLine(sx - 3, sy + 2, cx - len, cy + len * 2 / 3, tail);
  gfx.drawLine(sx - 2, sy + 2, cx - len + 1, cy + len * 2 / 3, tail);
  const int16_t arm = beat ? 3 : 4;
  gfx.drawFastHLine(sx - arm, sy, static_cast<int16_t>(arm * 2 + 1), star);
  gfx.drawFastVLine(sx, sy - arm, static_cast<int16_t>(arm * 2 + 1), star);
  gfx.fillRect(sx - 1, sy - 1, 3, 3, star);
}

void drawComet(Adafruit_GFX& gfx, int16_t cx, int16_t cy, bool beat)
{
  const uint16_t tail = hx(0x96c8ff);
  const int16_t tx = static_cast<int16_t>(beat ? cx - 10 : cx - 12);
  const int16_t ty = static_cast<int16_t>(beat ? cy - 5 : cy - 7);
  gfx.fillTriangle(tx, ty, cx + 1, cy - 4, cx - 3, cy + 3, tail);
  disc(gfx, cx + 1, cy, 4, kWhite);
}

}  // namespace

void ppLocationDraw(Adafruit_GFX& gfx, uint8_t loc, bool night)
{
  const LocDef& d = locDef(loc);
  for (uint8_t i = 0; i < d.count; i++) {
    const Layer& l = d.layers[i];
    if (night && (l.flags & F_DAY)) {
      continue;
    }
    if (!night && (l.flags & F_NIGHT)) {
      continue;
    }
    drawLayer(gfx, l, night ? l.night : l.day);
    if (night && (l.flags & F_MOONLIT)) {
      fillClipped(gfx, kScene, 0, kMoonlitTop, PP_LOC_W, PP_LOC_H - kMoonlitTop, moonlit(d));
    }
  }
}

uint16_t ppLocationShadow(uint8_t loc, bool night)
{
  const LocDef& d = locDef(loc);
  if (night) {
    return blend(moonlit(d), kBlack, 30);
  }
  return blend(groundColour(d, false), kBlack, 25);
}

void ppLocationDrawToy(Adafruit_GFX& gfx, uint8_t loc, int16_t cx, int16_t cy, bool beat)
{
  if (loc >= PP_LOC_COUNT) {
    loc = PP_LOC_MEADOW;
  }
  switch (loc) {
    case PP_LOC_MEADOW: {
      drawButterfly(gfx, cx, cy, beat);
      break;
    }
    case PP_LOC_FOREST: {
      drawLeaf(gfx, cx, cy, beat);
      break;
    }
    case PP_LOC_BEACH: {
      drawBall(gfx, cx, cy, beat);
      break;
    }
    case PP_LOC_CAMP: {
      drawFirefly(gfx, cx, cy, beat);
      break;
    }
    case PP_LOC_POND: {
      drawDragonfly(gfx, cx, cy, beat);
      break;
    }
    case PP_LOC_SNOW: {
      drawSnowflake(gfx, cx, cy, beat);
      break;
    }
    case PP_LOC_DESERT: {
      drawTumbleweed(gfx, cx, cy, beat);
      break;
    }
    case PP_LOC_CAVE: {
      drawWisp(gfx, cx, cy, beat);
      break;
    }
    case PP_LOC_CLOUDS: {
      drawShootingStar(gfx, cx, cy, beat);
      break;
    }
    default: {
      drawComet(gfx, cx, cy, beat);
      break;
    }
  }
}

void ppLocationDrawPill(Adafruit_GFX& gfx, uint8_t loc)
{
  const char* name = ppLocationName(loc);
  int16_t letters = 0;
  while (name[letters] != '\0') {
    letters++;
  }
  const int16_t x = 4;
  const int16_t y = 4;
  const int16_t h = 12;
  const int16_t w = static_cast<int16_t>(letters * 6 + 6);
  // Stepped corners: the outer rows inset 2, the next rows inset 1.
  for (int16_t row = 0; row < h; row++) {
    int16_t inset = 0;
    if (row == 0 || row == h - 1) {
      inset = 2;
    } else if (row == 1 || row == h - 2) {
      inset = 1;
    }
    gfx.drawFastHLine(static_cast<int16_t>(x + inset), static_cast<int16_t>(y + row),
                      static_cast<int16_t>(w - 2 * inset), kBlack);
  }
  gfx.setTextWrap(false);
  gfx.setTextSize(1);
  gfx.setTextColor(kWhite);
  gfx.setCursor(7, 6);
  gfx.print(name);
}

#endif  // PP_HAS_DISPLAY
