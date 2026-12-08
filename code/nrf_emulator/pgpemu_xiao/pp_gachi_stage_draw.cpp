#include "pp_gachi_stage_draw.h"

#if PP_HAS_DISPLAY

#include <math.h>
#include <string.h>

#include "pp_gachi_locations.h"
#include "pp_gachi_ui.h"

#include "pp_screen.h"

// The device's push, built here so every compile (the PC preview too) checks it
// against the PpScreen the display code passes.
template bool ppGachiStagePush<PpScreen>(PpScreen& screen, GFXcanvas16& canvas, int16_t x, int16_t y, int16_t sw,
                                         int16_t sh);

namespace {

static constexpr int16_t kStageTop = 14;     // under the small top line
static constexpr int16_t kEdge = 2;          // symbols keep this far from the stage edges
static constexpr uint16_t kBlack = 0x0000;
static constexpr uint16_t kWhite = 0xFFFF;
static constexpr uint16_t kRed = 0xF800;
static constexpr uint16_t kBallDark = 0x4208;

constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b)
{
  return static_cast<uint16_t>(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

int16_t maxI(int16_t a, int16_t b)
{
  return a > b ? a : b;
}

int16_t minI(int16_t a, int16_t b)
{
  return a < b ? a : b;
}

int16_t clampI(int16_t v, int16_t lo, int16_t hi)
{
  if (hi < lo) {
    return lo;
  }
  if (v < lo) {
    return lo;
  }
  if (v > hi) {
    return hi;
  }
  return v;
}

// a toward b; t 0..1000.
uint16_t blend(uint16_t a, uint16_t b, int32_t t)
{
  if (t <= 0) {
    return a;
  }
  if (t >= 1000) {
    return b;
  }
  int32_t ar = (a >> 11) & 0x1F;
  int32_t ag = (a >> 5) & 0x3F;
  int32_t ab = a & 0x1F;
  int32_t br = (b >> 11) & 0x1F;
  int32_t bg = (b >> 5) & 0x3F;
  int32_t bb = b & 0x1F;
  int32_t r = ar + (br - ar) * t / 1000;
  int32_t g = ag + (bg - ag) * t / 1000;
  int32_t bl = ab + (bb - ab) * t / 1000;
  return static_cast<uint16_t>((r << 11) | (g << 5) | bl);
}

// The 1.47's scene (frame v3, 156 x 149) is about as tall as it is wide; the CLUE's
// stage is about twice as wide as tall. Only the tall scene uses frame v3's ground.
bool tallStage(int16_t sw, int16_t sh)
{
  return static_cast<int32_t>(sh) * 4 >= static_cast<int32_t>(sw) * 3;
}

// Where the pet's feet rest: the same fraction of the stage in every scene, or on the
// tall scene the feet line of frame v3, just above the action bar.
int16_t groundOf(int16_t sw, int16_t sh)
{
  if (tallStage(sw, sh)) {
    return static_cast<int16_t>(sh - PP_GACHI_TALL_FEET_INSET);
  }
  return static_cast<int16_t>(sh - sh * 18 / 100);
}

// Top of the ground band; the feet stand a little way into it. On the tall scene the
// band is the lower third, so the pet walks on grass with the horizon behind it.
int16_t groundTopOf(int16_t sw, int16_t sh)
{
  if (tallStage(sw, sh)) {
    return static_cast<int16_t>(sh * 66 / 100);
  }
  return static_cast<int16_t>(groundOf(sw, sh) - sh * 8 / 100);
}

// ------------------------------------------------------------------ scenes

// A filled ellipse cut to the stage (0..sw-1, 0..sh-1), so a hill or a canopy that
// runs off the edge of a narrow stage never draws into the rest of the canvas.
void fillEllipseIn(Adafruit_GFX& gfx, int16_t sw, int16_t sh, int16_t cx, int16_t cy, int16_t rx, int16_t ry, uint16_t color)
{
  if (rx <= 0 || ry <= 0) {
    return;
  }
  for (int16_t dy = static_cast<int16_t>(-ry); dy <= ry; ++dy) {
    int16_t y = static_cast<int16_t>(cy + dy);
    if (y < 0 || y >= sh) {
      continue;
    }
    float f = 1.0f - static_cast<float>(dy) * static_cast<float>(dy) / (static_cast<float>(ry) * static_cast<float>(ry));
    int16_t half = static_cast<int16_t>(static_cast<float>(rx) * sqrtf(f > 0.0f ? f : 0.0f) + 0.5f);
    int16_t x0 = maxI(0, static_cast<int16_t>(cx - half));
    int16_t x1 = minI(static_cast<int16_t>(sw - 1), static_cast<int16_t>(cx + half));
    if (x1 >= x0) {
      gfx.drawFastHLine(x0, y, static_cast<int16_t>(x1 - x0 + 1), color);
    }
  }
}

struct Sky {
  uint16_t band[4];
  int16_t bottom;   // the bands cover 0..bottom
};

uint16_t skyAt(const Sky& sky, int16_t y)
{
  if (sky.bottom <= 0) {
    return sky.band[3];
  }
  int16_t i = static_cast<int16_t>(y * 4 / sky.bottom);
  return sky.band[clampI(i, 0, 3)];
}

void drawSky(Adafruit_GFX& gfx, int16_t sw, const Sky& sky)
{
  for (int16_t i = 0; i < 4; ++i) {
    int16_t y0 = static_cast<int16_t>(sky.bottom * i / 4);
    int16_t y1 = static_cast<int16_t>(sky.bottom * (i + 1) / 4);
    gfx.fillRect(0, y0, sw, y1 - y0, sky.band[i]);
  }
}

// A fixed scatter of stars over the sky, the same every time it is drawn.
void drawStars(Adafruit_GFX& gfx, int16_t sw, int16_t yMax, uint8_t count, uint32_t seed)
{
  uint32_t x = seed;
  for (uint8_t i = 0; i < count; ++i) {
    x = x * 1103515245u + 12345u;
    int16_t px = static_cast<int16_t>((x >> 16) % static_cast<uint32_t>(maxI(sw, 1)));
    x = x * 1103515245u + 12345u;
    int16_t py = static_cast<int16_t>((x >> 16) % static_cast<uint32_t>(maxI(yMax, 1)));
    if (i % 5 == 0) {
      gfx.drawFastHLine(px - 1, py, 3, rgb(255, 255, 220));
      gfx.drawFastVLine(px, py - 1, 3, rgb(255, 255, 220));
    } else {
      gfx.drawPixel(px, py, (i % 2 == 0) ? kWhite : rgb(170, 180, 220));
    }
  }
}

int16_t halfChord(int16_t r, int16_t dy)
{
  int32_t q = static_cast<int32_t>(r) * r - static_cast<int32_t>(dy) * dy;
  if (q < 0) {
    return -1;
  }
  return static_cast<int16_t>(sqrtf(static_cast<float>(q)) + 0.5f);
}

// A crescent: the moon's disc less a second disc offset up and to the right. Drawn row
// by row, so the sky behind it is left as it is.
void drawMoon(Adafruit_GFX& gfx, int16_t x, int16_t y, int16_t r)
{
  const uint16_t moon = rgb(245, 240, 200);
  int16_t ox = static_cast<int16_t>(x + r / 2 + 1);
  int16_t oy = static_cast<int16_t>(y - r / 3);
  for (int16_t dy = static_cast<int16_t>(-r); dy <= r; ++dy) {
    int16_t row = static_cast<int16_t>(y + dy);
    int16_t hw = halfChord(r, dy);
    int16_t a = static_cast<int16_t>(x - hw);
    int16_t b = static_cast<int16_t>(x + hw);
    int16_t ow = halfChord(r, static_cast<int16_t>(row - oy));
    if (ow < 0) {
      gfx.drawFastHLine(a, row, static_cast<int16_t>(b - a + 1), moon);
      continue;
    }
    int16_t cutA = static_cast<int16_t>(ox - ow);
    int16_t cutB = static_cast<int16_t>(ox + ow);
    if (cutA > a) {
      gfx.drawFastHLine(a, row, static_cast<int16_t>(minI(b, static_cast<int16_t>(cutA - 1)) - a + 1), moon);
    }
    if (cutB < b) {
      int16_t s = maxI(a, static_cast<int16_t>(cutB + 1));
      gfx.drawFastHLine(s, row, static_cast<int16_t>(b - s + 1), moon);
    }
  }
}

void drawSun(Adafruit_GFX& gfx, int16_t x, int16_t y, int16_t r)
{
  gfx.fillCircle(x, y, r + maxI(2, r / 4), rgb(255, 240, 160));
  gfx.fillCircle(x, y, r, rgb(255, 215, 50));
}

void drawTufts(Adafruit_GFX& gfx, int16_t sw, int16_t top, int16_t bottom, uint16_t color)
{
  int16_t band = bottom - top - 5;
  if (band < 1) {
    return;
  }
  for (int16_t i = 0; i < 14; ++i) {
    int16_t x = static_cast<int16_t>(((i * 37 + 11) % 97) * sw / 97);
    int16_t y = static_cast<int16_t>(top + 5 + (i * 13) % band);
    gfx.drawLine(x, y, x - 2, y - 3, color);
    gfx.drawLine(x, y, x + 2, y - 3, color);
    gfx.drawFastVLine(x, y - 4, 4, color);
  }
}

struct MeadowColors {
  Sky sky;
  uint16_t farHill, nearHill, ground, groundEdge, tuft;
  bool night;
};

void drawMeadow(Adafruit_GFX& gfx, int16_t sw, int16_t sh, const MeadowColors& c)
{
  int16_t gt = groundTopOf(sw, sh);
  drawSky(gfx, sw, c.sky);
  if (c.night) {
    drawStars(gfx, sw, gt - sh / 8, 26, 7u);
    int16_t mr = maxI(5, sh * 8 / 100);
    int16_t mx = sw * 20 / 100;   // on the left, clear of the Zzz that rise to the right
    int16_t my = sh * 22 / 100;
    drawMoon(gfx, mx, my, mr);
  } else {
    drawSun(gfx, sw * 80 / 100, sh * 22 / 100, maxI(5, sh * 9 / 100));
  }
  fillEllipseIn(gfx, sw, sh, sw * 20 / 100, gt, sw * 34 / 100, sh * 20 / 100, c.farHill);
  fillEllipseIn(gfx, sw, sh, sw * 80 / 100, gt, sw * 38 / 100, sh * 15 / 100, c.farHill);
  fillEllipseIn(gfx, sw, sh, sw * 55 / 100, gt + 2, sw * 30 / 100, sh * 9 / 100, c.nearHill);
  gfx.fillRect(0, gt, sw, sh - gt, c.ground);
  if (c.night && tallStage(sw, sh)) {
    // The moonlit band: a lighter strip of ground where the pet stands, so a dark pet
    // still stands out at night. Two steps, the lighter one at the feet.
    int16_t feet = groundOf(sw, sh);
    int16_t top = static_cast<int16_t>(gt + (feet - gt) * 45 / 100);
    int16_t mid = static_cast<int16_t>(gt + (feet - gt) * 70 / 100);
    gfx.fillRect(0, top, sw, static_cast<int16_t>(mid - top), rgb(36, 74, 62));
    gfx.fillRect(0, mid, sw, static_cast<int16_t>(sh - mid), rgb(52, 96, 80));
  }
  gfx.drawFastHLine(0, gt, sw, c.groundEdge);
  drawTufts(gfx, sw, gt, sh, c.tuft);
  if (!c.night) {
    for (int16_t i = 0; i < 7; ++i) {
      int16_t x = static_cast<int16_t>(((i * 53 + 29) % 101) * sw / 101);
      int16_t band = maxI(1, sh - gt - 6);
      int16_t y = static_cast<int16_t>(gt + 4 + (i * 17) % band);
      gfx.fillCircle(x, y, 1, (i % 2 == 0) ? kWhite : rgb(255, 230, 80));
    }
  }
}

const MeadowColors kDayMeadow = {
  {{rgb(70, 140, 230), rgb(100, 165, 240), rgb(135, 190, 245), rgb(175, 215, 250)}, 0},
  rgb(120, 185, 95), rgb(85, 160, 70), rgb(70, 150, 60), rgb(50, 120, 45), rgb(40, 105, 40), false,
};

const MeadowColors kNightMeadow = {
  {{rgb(10, 15, 45), rgb(15, 25, 65), rgb(25, 35, 85), rgb(35, 50, 100)}, 0},
  rgb(28, 60, 55), rgb(22, 50, 42), rgb(20, 52, 36), rgb(14, 38, 26), rgb(12, 32, 22), true,
};

void drawPalm(Adafruit_GFX& gfx, int16_t baseX, int16_t baseY, int16_t height, int16_t sh)
{
  const uint16_t trunk = rgb(140, 95, 50);
  const uint16_t ring = rgb(110, 70, 35);
  const int16_t n = 7;
  int16_t seg = maxI(2, height / n);
  int16_t topX = baseX;
  int16_t topY = baseY;
  for (int16_t k = 0; k < n; ++k) {
    int16_t tw = maxI(3, sh * 5 / 100 - k / 2);
    int16_t x = static_cast<int16_t>(baseX + (k * k) * sh / 300);
    int16_t y = static_cast<int16_t>(baseY - (k + 1) * seg);
    gfx.fillRect(x - tw / 2, y, tw, seg + 1, trunk);
    gfx.drawFastHLine(x - tw / 2, y, tw, ring);
    topX = x;
    topY = y;
  }
  int16_t L = maxI(8, sh * 22 / 100);
  const uint16_t dark = rgb(30, 120, 45);
  const uint16_t light = rgb(45, 155, 60);
  gfx.fillEllipse(topX - L / 2, topY + L / 6, L / 2, maxI(2, L / 6), dark);
  gfx.fillEllipse(topX + L / 2, topY + L / 6, L / 2, maxI(2, L / 6), dark);
  gfx.fillEllipse(topX - L / 3, topY - L / 12, L / 3, maxI(2, L / 7), light);
  gfx.fillEllipse(topX + L / 3, topY - L / 12, L / 3, maxI(2, L / 7), light);
  gfx.fillEllipse(topX, topY - L / 6, maxI(2, L / 7), L / 4, light);
  int16_t cr = maxI(2, L / 9);
  gfx.fillCircle(topX - cr, topY + cr, cr, rgb(100, 65, 30));
  gfx.fillCircle(topX + cr, topY + cr + 1, cr, rgb(90, 58, 28));
}

void drawBeach(Adafruit_GFX& gfx, int16_t sw, int16_t sh, Sky& sky)
{
  int16_t gt = groundTopOf(sw, sh);
  int16_t horizon = static_cast<int16_t>(gt - sh * 16 / 100);
  sky = {{rgb(90, 170, 240), rgb(120, 190, 245), rgb(155, 210, 250), rgb(190, 230, 252)}, horizon};
  drawSky(gfx, sw, sky);
  drawSun(gfx, sw * 78 / 100, sh * 20 / 100, maxI(5, sh * 8 / 100));
  int16_t mid = static_cast<int16_t>(horizon + (gt - horizon) / 2);
  gfx.fillRect(0, horizon, sw, mid - horizon, rgb(30, 110, 200));
  gfx.fillRect(0, mid, sw, gt - mid, rgb(50, 140, 215));
  const uint16_t wave = rgb(200, 230, 250);
  for (int16_t i = 0; i < 9; ++i) {
    int16_t x = static_cast<int16_t>(((i * 41 + 7) % 89) * sw / 89);
    int16_t y = static_cast<int16_t>(horizon + 2 + (i * 5) % maxI(1, gt - horizon - 3));
    gfx.drawFastHLine(x, y, maxI(4, sw / 24), wave);
  }
  gfx.fillRect(0, gt, sw, sh - gt, rgb(235, 210, 150));
  gfx.drawFastHLine(0, gt, sw, rgb(210, 180, 120));
  gfx.drawFastHLine(0, gt + 1, sw, rgb(220, 192, 132));
  for (int16_t i = 0; i < 10; ++i) {
    int16_t x = static_cast<int16_t>(((i * 61 + 13) % 103) * sw / 103);
    int16_t y = static_cast<int16_t>(gt + 4 + (i * 7) % maxI(1, sh - gt - 5));
    gfx.drawPixel(x, y, rgb(200, 170, 110));
  }
  drawPalm(gfx, sw * 9 / 100, static_cast<int16_t>(gt + sh * 4 / 100), static_cast<int16_t>(sh * 50 / 100), sh);
}

void drawForest(Adafruit_GFX& gfx, int16_t sw, int16_t sh, Sky& sky)
{
  int16_t gt = groundTopOf(sw, sh);
  sky = {{rgb(40, 85, 55), rgb(32, 72, 46), rgb(26, 62, 40), rgb(22, 54, 34)}, gt};
  drawSky(gfx, sw, sky);
  const uint16_t far = rgb(55, 45, 32);
  const uint16_t near = rgb(95, 65, 40);
  const uint16_t nearEdge = rgb(70, 48, 30);
  const int16_t farX[3] = {15, 47, 80};
  for (int16_t i = 0; i < 3; ++i) {
    int16_t tw = maxI(3, sw * 3 / 100);
    gfx.fillRect(sw * farX[i] / 100 - tw / 2, 0, tw, gt, far);
  }
  const int16_t nearX[4] = {4, 31, 64, 94};
  for (int16_t i = 0; i < 4; ++i) {
    int16_t tw = maxI(5, sw * 6 / 100);
    int16_t x = static_cast<int16_t>(sw * nearX[i] / 100 - tw / 2);
    gfx.fillRect(x, 0, tw, gt + 3, near);
    gfx.drawFastVLine(x + tw - 1, 0, gt + 3, nearEdge);
  }
  int16_t r = maxI(6, sh * 20 / 100);
  const uint16_t canopyDark = rgb(25, 90, 40);
  const uint16_t canopy = rgb(35, 112, 50);
  const uint16_t canopyLight = rgb(55, 135, 62);
  for (int16_t i = 0; i <= 6; ++i) {
    int16_t x = static_cast<int16_t>(i * sw / 6);
    fillEllipseIn(gfx, sw, sh, x, static_cast<int16_t>(sh * 6 / 100 + (i % 2) * r / 3), r, r, canopyDark);
  }
  for (int16_t i = 0; i < 6; ++i) {
    int16_t x = static_cast<int16_t>(i * sw / 6 + sw / 12);
    fillEllipseIn(gfx, sw, sh, x, static_cast<int16_t>(sh * 2 / 100), r * 3 / 4, r * 3 / 4, canopy);
    fillEllipseIn(gfx, sw, sh, x - r / 4, static_cast<int16_t>(sh * 2 / 100 - r / 4), r / 3, r / 3, canopyLight);
  }
  gfx.fillRect(0, gt, sw, sh - gt, rgb(70, 85, 40));
  gfx.drawFastHLine(0, gt, sw, rgb(52, 64, 30));
  fillEllipseIn(gfx, sw, sh, sw * 18 / 100, gt, sw * 9 / 100, sh * 7 / 100, rgb(35, 105, 45));
  fillEllipseIn(gfx, sw, sh, sw * 78 / 100, gt, sw * 11 / 100, sh * 8 / 100, rgb(35, 105, 45));
  gfx.fillRect(0, gt + 1, sw, 1, rgb(60, 74, 35));
  drawTufts(gfx, sw, gt, sh, rgb(50, 66, 28));
}

void drawCamp(Adafruit_GFX& gfx, int16_t sw, int16_t sh, Sky& sky)
{
  int16_t gt = groundTopOf(sw, sh);
  sky = {{rgb(8, 10, 35), rgb(12, 16, 48), rgb(18, 24, 62), rgb(26, 32, 75)}, gt};
  drawSky(gfx, sw, sky);
  drawStars(gfx, sw, gt - sh / 8, 30, 21u);
  int16_t mr = maxI(5, sh * 7 / 100);
  int16_t my = sh * 18 / 100;
  drawMoon(gfx, sw * 74 / 100, my, mr);
  gfx.fillRect(0, gt, sw, sh - gt, rgb(38, 42, 30));
  gfx.drawFastHLine(0, gt, sw, rgb(28, 32, 24));
  drawTufts(gfx, sw, gt, sh, rgb(26, 30, 20));

  // Tent on the left.
  int16_t tl = sw * 3 / 100;
  int16_t tr = sw * 29 / 100;
  int16_t tb = static_cast<int16_t>(gt + sh * 3 / 100);
  int16_t tx = (tl + tr) / 2;
  int16_t ty = static_cast<int16_t>(gt - sh * 24 / 100);
  gfx.fillTriangle(tl, tb, tr, tb, tx, ty, rgb(160, 85, 40));
  gfx.fillTriangle(tx, ty, tr, tb, tx + (tr - tx) / 3, tb, rgb(125, 65, 30));
  gfx.fillTriangle(tx - (tr - tl) / 7, tb, tx + (tr - tl) / 7, tb, tx, ty + (tb - ty) * 2 / 5, rgb(45, 25, 12));

  // Small fire on the right.
  int16_t fx = sw * 87 / 100;
  int16_t fy = static_cast<int16_t>(groundOf(sw, sh) - 1);
  if (tallStage(sw, sh)) {
    // The tall scene's feet line is at its bottom edge: the fire sits further back on
    // the ground, behind the pet's walk.
    fy = static_cast<int16_t>(gt + (groundOf(sw, sh) - gt) / 3);
  }
  int16_t fw = maxI(4, sh * 6 / 100);
  int16_t fh = maxI(8, sh * 15 / 100);
  gfx.fillEllipse(fx, fy, fw * 2, maxI(2, fw / 2), rgb(85, 60, 32));
  const uint16_t log = rgb(110, 70, 35);
  for (int16_t k = -1; k <= 1; ++k) {
    gfx.drawLine(fx - fw - 2, fy + k, fx + fw + 2, fy - 3 + k, log);
    gfx.drawLine(fx - fw - 2, fy - 3 + k, fx + fw + 2, fy + k, log);
  }
  gfx.fillTriangle(fx - fw, fy - 2, fx + fw, fy - 2, fx, fy - 2 - fh, rgb(255, 120, 20));
  gfx.fillTriangle(fx - fw, fy - 2, fx - fw / 3, fy - 2, fx - fw + 1, fy - 2 - fh / 2, rgb(255, 120, 20));
  gfx.fillTriangle(fx + fw / 3, fy - 2, fx + fw, fy - 2, fx + fw - 1, fy - 2 - fh * 3 / 5, rgb(255, 120, 20));
  gfx.fillTriangle(fx - fw / 2, fy - 2, fx + fw / 2, fy - 2, fx, fy - 2 - fh * 3 / 5, rgb(255, 220, 60));
}

struct SceneLook {
  Sky sky;
  uint16_t shadow;
};

SceneLook drawScene(Adafruit_GFX& gfx, int16_t sw, int16_t sh, PpStageScene scene)
{
  SceneLook look;
  int16_t gt = groundTopOf(sw, sh);
  switch (scene) {
    case PP_SCENE_BEACH:
      drawBeach(gfx, sw, sh, look.sky);
      look.shadow = rgb(200, 172, 115);
      break;
    case PP_SCENE_FOREST:
      drawForest(gfx, sw, sh, look.sky);
      look.shadow = rgb(48, 60, 28);
      break;
    case PP_SCENE_CAMP_NIGHT:
      drawCamp(gfx, sw, sh, look.sky);
      look.shadow = rgb(22, 25, 18);
      break;
    case PP_SCENE_MEADOW_NIGHT: {
      MeadowColors c = kNightMeadow;
      c.sky.bottom = gt;
      drawMeadow(gfx, sw, sh, c);
      look.sky = c.sky;
      look.shadow = rgb(10, 30, 20);
      break;
    }
    case PP_SCENE_MEADOW:
    default: {
      MeadowColors c = kDayMeadow;
      c.sky.bottom = gt;
      drawMeadow(gfx, sw, sh, c);
      look.sky = c.sky;
      look.shadow = rgb(48, 112, 42);
      break;
    }
  }
  return look;
}

// ------------------------------------------------------------------ sprite helpers

uint8_t pixelAt(const PpGachiAnim& a, uint8_t frame, int16_t col, int16_t row)
{
  int16_t rowBytes = static_cast<int16_t>((a.w + 1) / 2);
  const uint8_t* base = a.pixels + static_cast<uint32_t>(frame) * a.h * rowBytes;
  uint8_t byte = base[row * rowBytes + col / 2];
  return (col % 2 == 0) ? static_cast<uint8_t>(byte >> 4) : static_cast<uint8_t>(byte & 0x0F);
}

bool rowEmpty(const PpGachiAnim& a, uint8_t frame, int16_t row)
{
  int16_t rowBytes = static_cast<int16_t>((a.w + 1) / 2);
  const uint8_t* line = a.pixels + static_cast<uint32_t>(frame) * a.h * rowBytes + row * rowBytes;
  for (int16_t i = 0; i < rowBytes; ++i) {
    if (line[i] != 0) {
      return false;
    }
  }
  return true;
}

// First drawn row, and one past the last drawn row, of a frame. Both 0 for an empty frame.
void frameRows(const PpGachiAnim& a, uint8_t frame, int16_t& top, int16_t& bottom)
{
  top = 0;
  bottom = 0;
  int16_t t = 0;
  while (t < a.h && rowEmpty(a, frame, t)) {
    ++t;
  }
  if (t >= a.h) {
    return;
  }
  int16_t b = a.h;
  while (b > t && rowEmpty(a, frame, static_cast<int16_t>(b - 1))) {
    --b;
  }
  top = t;
  bottom = b;
}

// How far down to move a frame so the tallest frame of its animation (a high hop) stays
// inside the stage, under a top margin of a tenth of the stage. Frames on the ground are
// not moved; airborne frames are lowered in proportion to their height, so the motion is
// kept, only flattened.
int16_t keepInsideShift(const PpGachiAnim& a, uint8_t frame, uint8_t scale, int16_t groundY, int16_t sw, int16_t sh)
{
  int32_t extent = static_cast<int32_t>(a.baseline) * scale;
  // The tall scene has no top margin: its pack scale fits the tallest frame to within
  // one art pixel, and that pixel is taken out here.
  int32_t limit = groundY - (tallStage(sw, sh) ? 0 : maxI(kEdge, static_cast<int16_t>(sh / 10)));
  if (extent <= limit || a.frames == 0) {
    return 0;
  }
  int32_t excess = extent - limit;
  int32_t liftMax = 0;
  int32_t lift = 0;
  for (uint8_t f = 0; f < a.frames; ++f) {
    int16_t top = 0;
    int16_t bottom = 0;
    frameRows(a, f, top, bottom);
    int32_t l = bottom > 0 ? static_cast<int32_t>(a.baseline) - bottom : 0;
    if (l > liftMax) {
      liftMax = l;
    }
    if (f == frame) {
      lift = l;
    }
  }
  if (liftMax <= 0 || lift <= 0) {
    return 0;
  }
  int32_t shift = lift * excess / liftMax;
  int32_t most = lift * scale;
  return static_cast<int16_t>(shift < most ? shift : most);
}

// One scale per species for every animation: the pack's fixed scale when it sets one (so a later
// form drawn bigger looks bigger), else the Idle frame at about 60% of the stage height. Either way
// made smaller only when the pet would not fit across the stage (walking to the ends of its span)
// or its Idle frame would not fit above the ground line.
// The tall scene's scale: the largest at which every creature of the active pack fits
// the scene from its top to the feet line (ppGachiPackFitScale). Worked out once per pack
// and scene size.
uint8_t tallPackScale(int16_t sw, int16_t groundY)
{
  static char forPack[PP_PACK_ID_MAX + 1] = "";
  static int16_t forW = -1;
  static int16_t forGround = -1;
  static uint8_t scale = 0;
  const PpPack& pack = ppGachiActivePack();
  if (strcmp(forPack, pack.id) != 0 || forW != sw || forGround != groundY) {
    scale = ppGachiPackFitScale(pack, sw, groundY);
    strncpy(forPack, pack.id, sizeof(forPack) - 1);
    forPack[sizeof(forPack) - 1] = '\0';
    forW = sw;
    forGround = groundY;
  }
  return scale;
}

uint8_t petScale(const PpGachiSprite* sprite, int16_t sw, int16_t sh, int16_t groundY, uint8_t fixed)
{
  const PpGachiAnim* idle = ppGachiSpriteAnim(sprite, PP_SANIM_IDLE);
  if (idle == nullptr) {
    return 0;
  }
  if (tallStage(sw, sh)) {
    // One scale for the whole pack; the walk fits whatever room is left (walkRoom).
    uint8_t packScale = tallPackScale(sw, groundY);
    if (packScale != 0) {
      return packScale;
    }
  }
  uint8_t s = fixed != 0 ? fixed : ppGachiSpriteScale(sprite, sw, static_cast<int16_t>(sh * 60 / 100));
  if (s == 0) {
    s = 1;
  }
  int16_t span = static_cast<int16_t>(PP_STAGE_WALK_SPAN * sw / 240);
  for (uint8_t i = 0; i < PP_SANIM_COUNT; ++i) {
    const PpGachiAnim* a = ppGachiSpriteAnim(sprite, static_cast<PpStageAnim>(i));
    if (a == nullptr) {
      continue;
    }
    int16_t half = maxI(a->originX, static_cast<int16_t>(a->w - a->originX));
    int16_t room = static_cast<int16_t>(sw / 2 - (i == PP_SANIM_WALK ? span : 0));
    while (s > 1 && half * s > room) {
      --s;
    }
  }
  while (s > 1 && idle->baseline * s > groundY - kEdge) {
    --s;
  }
  return s;
}

// How far the pet's centre may move from the middle of the stage before any of its
// animations would leave it: half the stage less the widest reach, never below 0.
int16_t walkRoom(const PpGachiSprite* sprite, uint8_t scale, int16_t sw)
{
  int16_t reach = 0;
  for (uint8_t i = 0; i < PP_SANIM_COUNT; ++i) {
    const PpGachiAnim* a = ppGachiSpriteAnim(sprite, static_cast<PpStageAnim>(i));
    if (a == nullptr) {
      continue;
    }
    int16_t half = maxI(a->originX, static_cast<int16_t>(a->w - a->originX));
    reach = maxI(reach, static_cast<int16_t>(half * scale));
  }
  return maxI(0, static_cast<int16_t>(sw / 2 - reach));
}

// ------------------------------------------------------------------ symbols

void drawHeart(Adafruit_GFX& gfx, int16_t cx, int16_t cy, int16_t r, uint16_t color)
{
  gfx.fillCircle(cx - r, cy, r, color);
  gfx.fillCircle(cx + r, cy, r, color);
  gfx.fillTriangle(cx - 2 * r, cy + 1, cx + 2 * r, cy + 1, cx, cy + 2 * r + r / 2, color);
}

void drawSparkle(Adafruit_GFX& gfx, int16_t x, int16_t y, int16_t r, uint16_t color)
{
  int16_t t = maxI(1, r / 3);
  gfx.fillTriangle(x - t, y, x + t, y, x, y - r, color);
  gfx.fillTriangle(x - t, y, x + t, y, x, y + r, color);
  gfx.fillTriangle(x, y - t, x, y + t, x - r, y, color);
  gfx.fillTriangle(x, y - t, x, y + t, x + r, y, color);
  gfx.drawPixel(x, y, kWhite);
}

// Text with a one-pixel dark shadow, so it reads on light and dark scenes.
void shadowText(Adafruit_GFX& gfx, int16_t x, int16_t y, const char* s, uint8_t size, uint16_t color)
{
  gfx.setTextWrap(false);
  gfx.setTextSize(size);
  gfx.setTextColor(kBlack);
  gfx.setCursor(x + 1, y + 1);
  gfx.print(s);
  gfx.setTextColor(color);
  gfx.setCursor(x, y);
  gfx.print(s);
}

void drawExclamation(Adafruit_GFX& gfx, int16_t x, int16_t top, int16_t height)
{
  int16_t wd = maxI(4, height / 4);
  int16_t bar = height * 65 / 100;
  int16_t dotR = wd / 2;
  int16_t dotY = static_cast<int16_t>(top + height - dotR);
  gfx.fillRoundRect(x - wd / 2 - 1, top - 1, wd + 2, bar + 2, wd / 2 + 1, kWhite);
  gfx.fillCircle(x, dotY, dotR + 1, kWhite);
  gfx.fillRoundRect(x - wd / 2, top, wd, bar, wd / 2, kRed);
  gfx.fillCircle(x, dotY, dotR, kRed);
}

struct PetSpot {
  int16_t cx;        // centre of the pet, after dx
  int16_t groundY;   // the ground line, after dy
  int16_t headY;     // top of the standing pet (Idle frame 0)
  int16_t halfW;     // half the pet's width
  int16_t frameTop;  // top of what is drawn this frame
  int16_t tippedH;   // height of the pet lying on its side
  int16_t tippedW;   // width of the pet lying on its side
};

// ------------------------------------------------------------------ tall symbols (80 ms steps)

static constexpr uint16_t kMarkInk = 0x0000;
static constexpr int16_t kMarkFrameMs = 80;

void heartOutline(Adafruit_GFX& gfx, int16_t cx, int16_t cy, int16_t r, uint16_t color)
{
  gfx.drawCircle(cx - r, cy, r, color);
  gfx.drawCircle(cx + r, cy, r, color);
  gfx.drawLine(cx - 2 * r, cy + 1, cx, cy + 2 * r + 1, color);
  gfx.drawLine(cx + 2 * r, cy + 1, cx, cy + 2 * r + 1, color);
}

// HAPPY on the tall stage: up to three 13 x 12 hearts, 160 ms apart, each rising 4 px a
// step for five steps, then an outline, all gone at 1.2 s.
void drawTallHearts(Adafruit_GFX& gfx, int16_t sw, int16_t sh, int32_t p, const PetSpot& pet)
{
  int32_t ms = p * 1200 / 1000;
  int16_t ax = static_cast<int16_t>(pet.cx + pet.halfW / 4);
  int16_t by = static_cast<int16_t>(pet.headY - 6);
  static const int8_t kOff[3][2] = {{0, 0}, {16, 4}, {-6, 10}};
  for (int16_t i = 0; i < 3; ++i) {
    int32_t local = ms - i * 160;
    if (local < 0 || ms >= 1200) {
      continue;
    }
    int32_t f = local / kMarkFrameMs;
    int16_t rise = static_cast<int16_t>(4 * (f < 4 ? f : 4));
    int16_t x = clampI(static_cast<int16_t>(ax + kOff[i][0]), 7, static_cast<int16_t>(sw - 8));
    int16_t y = clampI(static_cast<int16_t>(by + kOff[i][1] - rise), 4, static_cast<int16_t>(sh - 12));
    if (f <= 4) {
      drawHeart(gfx, x, y, 3, rgb(250, 80, 120));
    } else {
      heartOutline(gfx, x, y, 3, rgb(250, 80, 120));
    }
  }
}

// ALERT on the tall stage: a white 18 x 22 bubble with a tail and a black "!" over the
// head. 80 ms in, holds 1.5 s, 80 ms out.
void drawTallBubble(Adafruit_GFX& gfx, int16_t sw, int32_t p, const PetSpot& pet)
{
  int32_t ms = p * 1660 / 1000;
  int16_t bx = clampI(static_cast<int16_t>(pet.cx + pet.halfW / 4), 11, static_cast<int16_t>(sw - 12));
  int16_t top = maxI(2, static_cast<int16_t>(pet.headY - 3 - 5 - 22));
  gfx.fillRoundRect(bx - 10, top - 1, 20, 24, 5, kMarkInk);
  gfx.fillTriangle(bx - 4, top + 21, bx + 4, top + 21, bx, top + 27, kMarkInk);
  gfx.fillRoundRect(bx - 9, top, 18, 22, 4, kWhite);
  gfx.fillTriangle(bx - 3, top + 20, bx + 3, top + 20, bx, top + 25, kWhite);
  if (ms >= 80 && ms < 1580) {
    gfx.setTextSize(2);
    gfx.setTextColor(kMarkInk);
    gfx.setCursor(bx - 5, top + 4);
    gfx.print('!');
  }
}

// Asleep on the tall stage: three Z glyphs (size 1, 2, 1); one changes every 0.6 s.
void drawTallZ(Adafruit_GFX& gfx, int16_t sw, int32_t p, const PetSpot& pet)
{
  int32_t step = (p * 3 / 600) % 4;
  int16_t zx = static_cast<int16_t>(pet.cx + pet.halfW / 3);
  int16_t zy = static_cast<int16_t>(pet.frameTop - 2);
  struct Z { int16_t x, y; uint8_t size; };
  const Z small1 = {zx, static_cast<int16_t>(zy - 8), 1};
  const Z big = {static_cast<int16_t>(zx + 8), static_cast<int16_t>(zy - 8 - 18), 2};
  const Z small2 = {static_cast<int16_t>(zx + 22), static_cast<int16_t>(zy - 8 - 26), 1};
  Z shown[3];
  uint8_t n = 0;
  if (step < 3) {
    shown[n++] = small1;
  }
  if (step >= 1) {
    shown[n++] = big;
  }
  if (step == 2) {
    shown[n++] = small2;
  }
  for (uint8_t i = 0; i < n; ++i) {
    int16_t x = clampI(shown[i].x, kEdge, static_cast<int16_t>(sw - 6 * shown[i].size - kEdge));
    int16_t y = maxI(kEdge, shown[i].y);
    shadowText(gfx, x, y, "Z", shown[i].size, kWhite);
  }
}

// A 9 x 9 four-point star from its top-left corner: a line each way through the
// middle and a 3 x 3 plus at the centre.
void drawStar9(Adafruit_GFX& gfx, int16_t x, int16_t y, uint16_t color)
{
  gfx.drawFastVLine(static_cast<int16_t>(x + 4), y, 9, color);
  gfx.drawFastHLine(x, static_cast<int16_t>(y + 4), 9, color);
  gfx.fillRect(static_cast<int16_t>(x + 3), static_cast<int16_t>(y + 4), 3, 1, color);
  gfx.fillRect(static_cast<int16_t>(x + 4), static_cast<int16_t>(y + 3), 1, 3, color);
  gfx.fillRect(static_cast<int16_t>(x + 3), static_cast<int16_t>(y + 3), 3, 3, color);
}

// The evolve charge: seven 3 x 3 white dots rising 6 px a step through a box around
// the pet, each on its own column and phase, wrapping back to the bottom.
void drawChargeDots(Adafruit_GFX& gfx, uint8_t step)
{
  static const uint8_t kCol[7] = {22, 38, 52, 78, 104, 118, 132};
  static const int8_t kPhase[7] = {0, 47, 23, 70, 12, 58, 35};
  const int16_t top = 38;
  const int16_t span = 90;
  for (uint8_t i = 0; i < 7; ++i) {
    int16_t rise = static_cast<int16_t>((step * 6 + kPhase[i]) % span);
    gfx.fillRect(kCol[i], static_cast<int16_t>(top + span - rise), 3, 3, kWhite);
  }
}

void drawSymbol(Adafruit_GFX& gfx, int16_t sw, int16_t sh, const PpStagePose& pose, const PetSpot& pet, const Sky& sky)
{
  int32_t p = pose.symbolProgress > 1000 ? 1000 : pose.symbolProgress;
  int16_t groundY = groundOf(sw, sh);
  switch (pose.symbol) {
    case PP_SYM_HEARTS: {
      if (tallStage(sw, sh)) {
        drawTallHearts(gfx, sw, sh, p, pet);
        break;
      }
      // Three hearts, left, right, left, rising past the sides of the head so a hopping
      // pet never covers them.
      int16_t r = maxI(3, sh / 30);
      for (int16_t i = 0; i < 3; ++i) {
        int32_t t = (p - i * 200) * 1000 / 600;
        if (t <= 0 || t >= 1000) {
          continue;
        }
        int16_t side = (i % 2 == 0) ? -1 : 1;
        int16_t off = static_cast<int16_t>(side * (pet.halfW + 3 * r));
        int16_t startY = static_cast<int16_t>(pet.headY + pet.halfW / 3);
        int16_t topY = static_cast<int16_t>(r + kEdge);
        int16_t rise = maxI(0, startY - topY);
        int16_t y = static_cast<int16_t>(startY - rise * t / 1000);
        int16_t x = static_cast<int16_t>(pet.cx + off + static_cast<int16_t>(sinf(t * 0.0126f) * r / 2));
        x = clampI(x, 2 * r + kEdge, sw - 2 * r - kEdge - 1);
        y = clampI(y, r + kEdge, sh - 3 * r - kEdge);
        uint16_t color = blend(rgb(250, 60, 110), skyAt(sky, y), t > 500 ? (t - 500) * 2 : 0);
        drawHeart(gfx, x, y, r, color);
      }
      break;
    }
    case PP_SYM_STARS: {
      int16_t hx = pet.cx;
      int16_t hy = static_cast<int16_t>(pet.headY - 3);
      int16_t rx = maxI(10, pet.halfW * 7 / 10);
      if (pose.tipped) {
        int16_t side = pose.mirror ? -1 : 1;
        hx = static_cast<int16_t>(pet.cx + side * pet.tippedW / 4);
        hy = static_cast<int16_t>(pet.groundY - pet.tippedH - 3);
        rx = maxI(10, pet.tippedW * 4 / 10);
      }
      int16_t ry = maxI(3, rx / 3);
      int16_t sr = maxI(3, sh / 30);
      hx = clampI(hx, rx + sr + kEdge, sw - rx - sr - kEdge - 1);
      hy = clampI(hy, ry + sr + kEdge, sh - ry - sr - kEdge - 1);
      for (int16_t i = 0; i < 3; ++i) {
        float a = static_cast<float>(p) * 0.012566f + static_cast<float>(i) * 2.0944f;
        int16_t x = static_cast<int16_t>(hx + cosf(a) * rx);
        int16_t y = static_cast<int16_t>(hy + sinf(a) * ry);
        drawSparkle(gfx, x, y, sr, rgb(255, 230, 40));
      }
      break;
    }
    case PP_SYM_BERRY:
    case PP_SYM_BERRY_BOUNCE: {
      int16_t r = maxI(4, sh / 18);
      int16_t restY = static_cast<int16_t>(groundY - r);
      int16_t startY = static_cast<int16_t>(r + kEdge);
      int16_t bx = clampI(static_cast<int16_t>(pet.cx + pet.halfW + r + 4), r + kEdge, sw - r - kEdge - 1);
      bool bounce = (pose.symbol == PP_SYM_BERRY_BOUNCE);
      int32_t fallEnd = bounce ? 300 : 350;
      int16_t x = bx;
      int16_t y = restY;
      int16_t rr = r;
      if (p < fallEnd) {
        int32_t t = p * 1000 / fallEnd;
        y = static_cast<int16_t>(startY + (restY - startY) * t * t / 1000000);
      } else if (bounce) {
        int16_t edgeX = static_cast<int16_t>(sw - r - kEdge - 1);
        if (p < 800) {
          int32_t u = (p - fallEnd) * 1000 / (800 - fallEnd);
          x = static_cast<int16_t>(bx + (edgeX - bx) * u / 1000);
          int32_t local = u < 600 ? u * 1000 / 600 : (u - 600) * 1000 / 400;
          int16_t hgt = static_cast<int16_t>(u < 600 ? sh * 28 / 100 : sh * 12 / 100);
          y = static_cast<int16_t>(restY - hgt * sinf(static_cast<float>(local) * 0.0031416f));
        } else {
          x = edgeX;
          rr = static_cast<int16_t>(r * (1000 - p) / 200);
        }
        y = clampI(y, r + kEdge, restY);
      }
      if (rr > 0) {
        ppGachiDrawBerry(gfx, x, y, rr);
      }
      if (bounce && p >= fallEnd) {
        const char* word = "full";
        int16_t tw = 4 * 12;
        int16_t ty = clampI(static_cast<int16_t>(pet.headY - 22), kEdge, sh - 16 - kEdge);
        int16_t tx = clampI(static_cast<int16_t>(pet.cx - tw / 2), kEdge, sw - tw - kEdge);
        shadowText(gfx, tx, ty, word, 2, rgb(255, 165, 0));
      }
      break;
    }
    case PP_SYM_ALERT: {
      int16_t height = maxI(14, sh * 18 / 100);
      if (p < 100) {
        height = static_cast<int16_t>(maxI(4, height * (p + 30) / 130));
      }
      int16_t top = static_cast<int16_t>(pet.headY - 6 - height);
      top = clampI(top, kEdge + 1, sh - height - kEdge - 1);
      drawExclamation(gfx, clampI(pet.cx, 6, sw - 7), top, height);
      break;
    }
    case PP_SYM_BUBBLE: {
      drawTallBubble(gfx, sw, p, pet);
      break;
    }
    case PP_SYM_ZZZ: {
      if (tallStage(sw, sh)) {
        drawTallZ(gfx, sw, p, pet);
        break;
      }
      int16_t x0 = static_cast<int16_t>(pet.cx + pet.halfW / 3);
      int16_t y0 = static_cast<int16_t>(pet.frameTop - 10);
      int16_t rangeX = maxI(8, pet.halfW);
      for (int16_t i = 0; i < 3; ++i) {
        int32_t t = (p + i * 333) % 1000;
        uint8_t size = static_cast<uint8_t>(1 + t * 3 / 1000);
        int16_t top = static_cast<int16_t>(kEdge);
        int16_t rise = maxI(0, y0 - top);
        int16_t y = static_cast<int16_t>(y0 - rise * t / 1000);
        int16_t x = static_cast<int16_t>(x0 + rangeX * t / 1000);
        x = clampI(x, kEdge, sw - 6 * size - kEdge);
        y = clampI(y, kEdge, sh - 8 * size - kEdge);
        shadowText(gfx, x, y, "Z", size, kWhite);
      }
      break;
    }
    case PP_SYM_BERRY_HELD: {
      // At the mouth, on the pet's right: the spin mark's berry, 15 x 20 with its leaf.
      int16_t x = clampI(static_cast<int16_t>(pet.cx + 48), 8, static_cast<int16_t>(sw - 9));
      int16_t cy = static_cast<int16_t>(groundY - 21);
      gfx.fillCircle(x, cy, 8, kBlack);
      ppGachiDrawBerry(gfx, x, cy, 7);
      break;
    }
    case PP_SYM_SPARKLES: {
      // Three still sparkles around the new form: upper left, right of the head, left low.
      static const uint8_t kAt[3][2] = {{12, 34}, {128, 70}, {24, 94}};
      for (uint8_t i = 0; i < 3; ++i) {
        drawStar9(gfx, kAt[i][0], kAt[i][1], rgb(255, 230, 82));
      }
      break;
    }
    case PP_SYM_NONE:
    default:
      break;
  }
}

// What the pet chases during play. Drawn with shapes; the position comes from the pose.
void drawProp(Adafruit_GFX& gfx, int16_t sw, int16_t groundY, const PpStagePose& pose)
{
  int16_t u = maxI(1, static_cast<int16_t>(sw / 120));   // 2 on a 240 wide stage
  int16_t x = static_cast<int16_t>(sw / 2 + pose.propX * sw / 240);
  int16_t y = static_cast<int16_t>(groundY + pose.propY * sw / 240);
  bool beat = ((pose.propY + 64) % 4) < 2;                // flips as the prop bobs
  switch (pose.propKind) {
    case PP_PROP_BALL: {
      int16_t r = static_cast<int16_t>(4 * u);
      gfx.fillCircle(x, y, r, 0xFFFF);
      gfx.fillRect(static_cast<int16_t>(x - r + 1), static_cast<int16_t>(y - u), static_cast<int16_t>(2 * r - 1),
                   static_cast<int16_t>(2 * u), 0xF800);
      gfx.fillCircle(x, y, u, 0x001F);
      gfx.drawCircle(x, y, r, 0x4208);
      break;
    }
    case PP_PROP_LEAF: {
      int16_t a = static_cast<int16_t>(4 * u);
      int16_t tilt = beat ? u : static_cast<int16_t>(-u);
      gfx.fillTriangle(static_cast<int16_t>(x - a), static_cast<int16_t>(y + tilt), x, static_cast<int16_t>(y - 2 * u),
                       static_cast<int16_t>(x + a), static_cast<int16_t>(y - tilt), 0xFC00);
      gfx.fillTriangle(static_cast<int16_t>(x - a), static_cast<int16_t>(y + tilt), x, static_cast<int16_t>(y + 2 * u),
                       static_cast<int16_t>(x + a), static_cast<int16_t>(y - tilt), 0xC2A0);
      gfx.drawLine(static_cast<int16_t>(x - a), static_cast<int16_t>(y + tilt), static_cast<int16_t>(x + a),
                   static_cast<int16_t>(y - tilt), 0x7180);
      break;
    }
    case PP_PROP_FIREFLY: {
      gfx.drawCircle(x, y, static_cast<int16_t>(beat ? 3 * u : 2 * u), 0x8C00);
      gfx.fillCircle(x, y, u, beat ? 0xFFE0 : 0xFFF4);
      break;
    }
    case PP_PROP_BUTTERFLY:
    default: {
      int16_t wing = static_cast<int16_t>(beat ? 4 * u : 2 * u);
      int16_t tall = static_cast<int16_t>(3 * u);
      gfx.fillTriangle(x, y, static_cast<int16_t>(x - wing), static_cast<int16_t>(y - tall),
                       static_cast<int16_t>(x - wing), static_cast<int16_t>(y + tall), 0xF81F);
      gfx.fillTriangle(x, y, static_cast<int16_t>(x + wing), static_cast<int16_t>(y - tall),
                       static_cast<int16_t>(x + wing), static_cast<int16_t>(y + tall), 0xFD5F);
      gfx.fillRect(x, static_cast<int16_t>(y - tall), maxI(1, static_cast<int16_t>(u / 2)), static_cast<int16_t>(2 * tall),
                   0x2104);
      break;
    }
  }
}

void putDex(char* buf, uint8_t v)
{
  char tmp[4];
  int16_t n = 0;
  do {
    tmp[n++] = static_cast<char>('0' + (v % 10));
    v = static_cast<uint8_t>(v / 10);
  } while (v != 0 && n < 3);
  int16_t pos = 0;
  while (n > 0) {
    buf[pos++] = tmp[--n];
  }
  buf[pos] = '\0';
}

}  // namespace

uint8_t ppGachiTallScale(const PpGachiSprite* sprite)
{
  return petScale(sprite, PP_LOC_W, PP_LOC_H, groundOf(PP_LOC_W, PP_LOC_H), ppGachiActivePack().stageScale);
}

void ppGachiStageRect(int16_t w, int16_t h, int16_t& x, int16_t& y, int16_t& sw, int16_t& sh)
{
  PpGachiTallLayout tall;
  if (ppGachiTallHome(w, h, tall)) {
    x = tall.scene.x;
    y = tall.scene.y;
    sw = tall.scene.w;
    sh = tall.scene.h;
    return;
  }
  x = 0;
  y = kStageTop;
  sw = w;
  sh = static_cast<int16_t>(ppGachiHomeLinesTop(w, h) - kStageTop);
  if (sh < 0) {
    sh = 0;
  }
}

uint8_t ppGachiSpriteScale(const PpGachiSprite* sprite, int16_t boxW, int16_t boxH)
{
  const PpGachiAnim* idle = ppGachiSpriteAnim(sprite, PP_SANIM_IDLE);
  if (idle == nullptr || boxW <= 0 || boxH <= 0) {
    return 0;
  }
  int16_t s = minI(static_cast<int16_t>(boxW / idle->w), static_cast<int16_t>(boxH / idle->h));
  if (s < 1) {
    return 0;
  }
  return static_cast<uint8_t>(s > 255 ? 255 : s);
}

void ppGachiDrawFrame(Adafruit_GFX& gfx, int16_t cx, int16_t groundY, uint8_t scale,
                      const PpGachiSprite* sprite, const PpGachiAnim* anim, uint8_t frame, bool mirror, bool tipped,
                      const uint16_t* solid)
{
  if (sprite == nullptr || sprite->palette == nullptr || anim == nullptr || anim->frames == 0 ||
      anim->pixels == nullptr || anim->w == 0 || anim->h == 0 || scale == 0) {
    return;
  }
  const PpGachiAnim& a = *anim;
  uint8_t f = static_cast<uint8_t>(frame % a.frames);
  int16_t s = scale;
  int16_t rows = minI(a.h, a.baseline > 0 ? a.baseline : a.h);
  for (int16_t row = 0; row < rows; ++row) {
    int16_t col = 0;
    while (col < a.w) {
      uint8_t idx = pixelAt(a, f, col, row);
      if (idx == 0) {
        ++col;
        continue;
      }
      int16_t start = col;
      ++col;
      while (col < a.w && pixelAt(a, f, col, row) == idx) {
        ++col;
      }
      uint16_t color = solid != nullptr ? *solid : sprite->palette[idx];
      int16_t run = static_cast<int16_t>(col - start);
      if (!tipped) {
        // Upright: row `row` sits (baseline - row) rows above the ground; columns about originX.
        int16_t y = static_cast<int16_t>(groundY - (a.baseline - row) * s);
        int16_t x = mirror ? static_cast<int16_t>(cx + (a.originX - col) * s)
                           : static_cast<int16_t>(cx + (start - a.originX) * s);
        gfx.fillRect(x, y, run * s, s, color);
      } else {
        // On its side: a quarter turn, head toward the facing side, the frame's left
        // edge resting on the ground. Source rows become columns about the body's middle.
        int16_t colOut = mirror ? static_cast<int16_t>(row - rows / 2) : static_cast<int16_t>(rows - 1 - row - rows / 2);
        int16_t x = static_cast<int16_t>(cx + colOut * s);
        int16_t y = static_cast<int16_t>(groundY - (a.w - start) * s);
        gfx.fillRect(x, y, s, run * s, color);
      }
    }
  }
}

void ppGachiDrawEmptyBall(Adafruit_GFX& gfx, int16_t cx0, int16_t groundY, int16_t r)
{
  if (r < 6) {
    r = 6;
  }
  int16_t cx = static_cast<int16_t>(cx0 - r / 6);
  int16_t ey = static_cast<int16_t>(groundY - r);   // equator of the lower half
  int16_t band = static_cast<int16_t>(r / 6 + 1);

  // Lower half, a filled half disc.
  for (int16_t dy = 0; dy <= r; ++dy) {
    int16_t half = static_cast<int16_t>(sqrtf(static_cast<float>(r * r - dy * dy)) + 0.5f);
    gfx.drawFastHLine(cx - half, ey + dy, 2 * half + 1, kWhite);
  }
  gfx.fillRect(cx - r, ey, 2 * r + 1, band, kBallDark);
  int16_t br = static_cast<int16_t>(r / 5 + 1);
  gfx.fillCircle(cx, ey + r / 2, br + 2, kBallDark);
  gfx.fillCircle(cx, ey + r / 2, br, kWhite);

  // Upper half, tilted open about the right end of the equator.
  const float th = 0.6f;
  const float c = cosf(th);
  const float s = sinf(th);
  const float hx = static_cast<float>(cx + r);
  const float hy = static_cast<float>(ey);
  auto rot = [&](float px, float py, int16_t& ox, int16_t& oy) {
    float dx = px - hx;
    float dy = py - hy;
    ox = static_cast<int16_t>(hx + dx * c - dy * s + 0.5f);
    oy = static_cast<int16_t>(hy + dx * s + dy * c + 0.5f);
  };
  static constexpr int16_t kSteps = 14;
  int16_t bx = 0;
  int16_t by = 0;
  rot(static_cast<float>(cx), hy, bx, by);
  int16_t px = 0;
  int16_t py = 0;
  rot(static_cast<float>(cx + r), hy, px, py);
  for (int16_t i = 1; i <= kSteps; ++i) {
    float phi = 3.14159265f * static_cast<float>(i) / static_cast<float>(kSteps);
    int16_t nx = 0;
    int16_t ny = 0;
    rot(static_cast<float>(cx) + static_cast<float>(r) * cosf(phi), hy - static_cast<float>(r) * sinf(phi), nx, ny);
    gfx.fillTriangle(bx, by, px, py, nx, ny, kRed);
    gfx.drawLine(px, py, nx, ny, kBallDark);
    px = nx;
    py = ny;
  }
  // Lid rim: a dark band along the lid's base.
  int16_t ax = 0;
  int16_t ay = 0;
  int16_t bx2 = 0;
  int16_t by2 = 0;
  int16_t cx2 = 0;
  int16_t cy2 = 0;
  int16_t dx2 = 0;
  int16_t dy2 = 0;
  rot(static_cast<float>(cx - r), hy, ax, ay);
  rot(static_cast<float>(cx + r), hy, bx2, by2);
  rot(static_cast<float>(cx + r), hy - static_cast<float>(band), cx2, cy2);
  rot(static_cast<float>(cx - r), hy - static_cast<float>(band), dx2, dy2);
  gfx.fillTriangle(ax, ay, bx2, by2, cx2, cy2, kBallDark);
  gfx.fillTriangle(ax, ay, cx2, cy2, dx2, dy2, kBallDark);
}

void ppGachiDrawPlaceholder(Adafruit_GFX& gfx, int16_t x, int16_t y, int16_t boxW, int16_t boxH, uint8_t dex,
                            bool fill, const PpMenuColors& colors)
{
  int16_t side = static_cast<int16_t>(minI(boxW, boxH) - 4);
  if (side < 8) {
    return;
  }
  int16_t bx = static_cast<int16_t>(x + (boxW - side) / 2);
  int16_t by = static_cast<int16_t>(y + (boxH - side) / 2);
  if (fill) {
    gfx.fillRoundRect(bx, by, side, side, 8, colors.bg);
  }
  gfx.drawRoundRect(bx, by, side, side, 8, colors.dim);
  char num[4];
  putDex(num, dex);
  uint8_t size = side >= 80 ? 3 : 2;
  int16_t n = 0;
  while (num[n] != '\0') {
    ++n;
  }
  int16_t cw = static_cast<int16_t>(6 * size);
  if (n * cw > side - 4) {
    return;
  }
  gfx.setTextWrap(false);
  gfx.setTextSize(size);
  gfx.setTextColor(colors.dim);
  gfx.setCursor(static_cast<int16_t>(bx + (side - n * cw) / 2), static_cast<int16_t>(by + (side - 8 * size) / 2));
  gfx.print(num);
}

void ppGachiDrawDisk(Adafruit_GFX& gfx, int16_t cx, int16_t cy, int16_t r, uint8_t step)
{
  // A blue disk with a pale ring and a hub; one spoke turns a quarter each step.
  gfx.fillCircle(cx, cy, r + 1, rgb(20, 30, 70));
  gfx.fillCircle(cx, cy, r, rgb(60, 150, 230));
  if (r >= 6) {
    gfx.drawCircle(cx, cy, r - 2, rgb(200, 235, 255));
  }
  static const int8_t kDx[4] = {1, 0, -1, 0};
  static const int8_t kDy[4] = {0, 1, 0, -1};
  const uint8_t q = step & 3;
  const int16_t reach = static_cast<int16_t>(r - 2);
  gfx.drawLine(cx - kDx[q] * reach, cy - kDy[q] * reach, cx + kDx[q] * reach, cy + kDy[q] * reach, rgb(255, 255, 255));
  gfx.fillCircle(cx, cy, r >= 6 ? 2 : 1, rgb(255, 255, 255));
}

void ppGachiDrawBerry(Adafruit_GFX& gfx, int16_t cx, int16_t cy, int16_t r)
{
  if (r < 1) {
    return;
  }
  gfx.fillCircle(cx, cy, r, rgb(70, 60, 200));
  if (r >= 3) {
    gfx.fillCircle(cx - r / 3, cy - r / 3, maxI(1, r / 3), rgb(150, 150, 255));
  }
  int16_t lw = maxI(2, r * 2 / 3);
  int16_t lh = maxI(1, r / 3);
  gfx.fillEllipse(cx + lw / 2, cy - r - lh / 2, lw / 2 + 1, lh, rgb(60, 170, 60));
  gfx.drawFastVLine(cx, cy - r - lh, lh + 1, rgb(90, 70, 40));
}

namespace {

// No pet yet on the tall scene (board 1): a clump of tall grass in the middle of the
// meadow and a "?" above it, where the first pet will turn up. Eight dark green blades
// (triangles) in a 62 x 46 box, the "?" at size 3. Positions are the design's on the
// 156 x 149 scene, kept centred on other widths.
void drawTallGrass(Adafruit_GFX& gfx, int16_t sw, int16_t sh)
{
  static const int8_t kBlades[8][3] = {
      // x of the base centre, half base width, height; in the 62 x 46 box
      {6, 4, 26}, {15, 5, 38}, {24, 5, 46}, {31, 4, 30}, {38, 5, 40}, {46, 4, 24}, {52, 5, 34}, {58, 3, 20},
  };
  const uint16_t dark = rgb(40, 110, 45);
  const uint16_t light = rgb(55, 135, 55);
  int16_t boxX = static_cast<int16_t>(sw / 2 - 31);
  int16_t baseY = static_cast<int16_t>(sh * 128 / 149);
  for (uint8_t i = 0; i < 8; ++i) {
    int16_t bx = static_cast<int16_t>(boxX + kBlades[i][0]);
    int16_t hw = kBlades[i][1];
    int16_t top = static_cast<int16_t>(baseY - kBlades[i][2]);
    gfx.fillTriangle(static_cast<int16_t>(bx - hw), baseY, static_cast<int16_t>(bx + hw), baseY, bx, top,
                     (i % 2 == 0) ? dark : light);
  }
  // The "?": size 3 text, 18 x 24, white with a dark outline so it reads on the sky.
  int16_t qx = static_cast<int16_t>(sw / 2 - 9);
  int16_t qy = static_cast<int16_t>(sh * 44 / 149);
  gfx.setTextSize(3);
  gfx.setTextColor(rgb(30, 40, 60));
  for (int16_t oy = -1; oy <= 1; ++oy) {
    for (int16_t ox = -1; ox <= 1; ++ox) {
      if (ox == 0 && oy == 0) {
        continue;
      }
      gfx.setCursor(static_cast<int16_t>(qx + ox), static_cast<int16_t>(qy + oy));
      gfx.write('?');
    }
  }
  gfx.setTextColor(0xFFFF);
  gfx.setCursor(qx, qy);
  gfx.write('?');
}

}  // namespace

namespace {

// The signpost of the SIGN base, at the right of the scene with its post on the feet
// line: a 38 x 36 board on a 4 px post on the 156 x 149 scene, scaled with the scene.
struct SignSpot {
  int16_t x, y, w, h;   // the board
  int16_t postX, postW, postBottom;
};

SignSpot signSpot(int16_t sw, int16_t sh)
{
  SignSpot s;
  s.w = static_cast<int16_t>(sw * 38 / 156);
  s.h = static_cast<int16_t>(sh * 36 / 149);
  s.x = static_cast<int16_t>(sw - sw * 4 / 156 - s.w);
  s.y = static_cast<int16_t>(sh * 78 / 149);
  s.postW = maxI(2, static_cast<int16_t>(sw * 4 / 156));
  s.postX = static_cast<int16_t>(s.x + (s.w - s.postW) / 2);
  s.postBottom = groundOf(sw, sh);
  return s;
}

// Three taped boxes, two below and one on top: the Pokemon storage is full.
void drawBoxesIcon(Adafruit_GFX& gfx, int16_t cx, int16_t cy, int16_t u)
{
  const uint16_t box = rgb(176, 112, 56);
  const uint16_t edge = rgb(92, 52, 24);
  const uint16_t tape = rgb(232, 200, 140);
  int16_t bw = static_cast<int16_t>(u * 6);
  int16_t bh = static_cast<int16_t>(u * 5);
  int16_t spots[3][2] = {{static_cast<int16_t>(cx - bw), cy},
                         {cx, cy},
                         {static_cast<int16_t>(cx - bw / 2), static_cast<int16_t>(cy - bh)}};
  for (uint8_t i = 0; i < 3; ++i) {
    int16_t x = spots[i][0];
    int16_t y = spots[i][1];
    gfx.fillRect(x, y, bw, bh, box);
    gfx.drawRect(x, y, bw, bh, edge);
    gfx.drawFastVLine(static_cast<int16_t>(x + bw / 2), static_cast<int16_t>(y + 1), static_cast<int16_t>(bh / 2), tape);
  }
}

// A ball crossed out: no balls left.
void drawNoBallsIcon(Adafruit_GFX& gfx, int16_t cx, int16_t cy, int16_t r)
{
  const uint16_t ring = rgb(92, 52, 24);
  const uint16_t slash = rgb(230, 40, 40);
  gfx.drawCircle(cx, cy, r, ring);
  gfx.drawCircle(cx, cy, static_cast<int16_t>(r - 1), ring);
  int16_t d = static_cast<int16_t>(r * 7 / 10);
  for (int16_t k = -1; k <= 1; ++k) {
    gfx.drawLine(static_cast<int16_t>(cx - d + k), static_cast<int16_t>(cy + d), static_cast<int16_t>(cx + d + k),
                 static_cast<int16_t>(cy - d), slash);
  }
}

// A bag stuffed past its flap, with a question mark: the bag is likely full.
void drawBagIcon(Adafruit_GFX& gfx, int16_t cx, int16_t cy, int16_t u)
{
  const uint16_t bag = rgb(200, 60, 50);
  const uint16_t flap = rgb(150, 36, 30);
  const uint16_t edge = rgb(92, 52, 24);
  const uint16_t stuff = rgb(250, 250, 250);
  int16_t bw = static_cast<int16_t>(u * 9);
  int16_t bh = static_cast<int16_t>(u * 7);
  int16_t x = static_cast<int16_t>(cx - bw / 2 - u * 2);
  int16_t y = static_cast<int16_t>(cy - bh / 2 + u);
  // The strap, then things poking out of the top.
  gfx.drawRoundRect(static_cast<int16_t>(x + u * 2), static_cast<int16_t>(y - u * 3), static_cast<int16_t>(bw - u * 4),
                    static_cast<int16_t>(u * 4), u, edge);
  gfx.fillCircle(static_cast<int16_t>(x + u * 3), static_cast<int16_t>(y - u / 2), u, stuff);
  gfx.fillCircle(static_cast<int16_t>(x + bw - u * 3), static_cast<int16_t>(y - u / 2), u, stuff);
  gfx.fillRoundRect(x, y, bw, bh, u, bag);
  gfx.drawRoundRect(x, y, bw, bh, u, edge);
  gfx.fillRect(static_cast<int16_t>(x + 1), static_cast<int16_t>(y + 1), static_cast<int16_t>(bw - 2),
               static_cast<int16_t>(u * 2), flap);
  gfx.fillRect(static_cast<int16_t>(cx - u / 2 - u * 2), static_cast<int16_t>(y + u * 2), u, u, edge);
  // The question mark beside it.
  int16_t qx = static_cast<int16_t>(x + bw + u);
  int16_t qy = static_cast<int16_t>(cy - u * 3);
  gfx.fillRect(qx, qy, static_cast<int16_t>(u * 3), u, edge);
  gfx.fillRect(static_cast<int16_t>(qx + u * 2), qy, u, static_cast<int16_t>(u * 3), edge);
  gfx.fillRect(static_cast<int16_t>(qx + u), static_cast<int16_t>(qy + u * 2), u, static_cast<int16_t>(u * 2), edge);
  gfx.fillRect(static_cast<int16_t>(qx + u), static_cast<int16_t>(qy + u * 5), u, u, edge);
}

void drawSign(Adafruit_GFX& gfx, int16_t sw, int16_t sh, uint8_t sign)
{
  const SignSpot s = signSpot(sw, sh);
  const uint16_t wood = rgb(120, 78, 40);
  const uint16_t board = rgb(228, 188, 122);
  const uint16_t edge = rgb(92, 52, 24);
  gfx.fillRect(s.postX, static_cast<int16_t>(s.y + s.h), s.postW, static_cast<int16_t>(s.postBottom - s.y - s.h), wood);
  gfx.fillRoundRect(s.x, s.y, s.w, s.h, 3, board);
  gfx.drawRoundRect(s.x, s.y, s.w, s.h, 3, edge);
  gfx.drawRoundRect(static_cast<int16_t>(s.x + 1), static_cast<int16_t>(s.y + 1), static_cast<int16_t>(s.w - 2),
                    static_cast<int16_t>(s.h - 2), 2, edge);
  int16_t cx = static_cast<int16_t>(s.x + s.w / 2);
  int16_t cy = static_cast<int16_t>(s.y + s.h / 2);
  if (sign == PP_SIGN_BOX_FULL) {
    int16_t u = maxI(1, static_cast<int16_t>(s.w / 16));
    drawBoxesIcon(gfx, cx, static_cast<int16_t>(cy + u / 2), u);
  } else if (sign == PP_SIGN_BAG_FULL) {
    drawBagIcon(gfx, cx, cy, maxI(1, static_cast<int16_t>(s.w / 16)));
  } else {
    drawNoBallsIcon(gfx, cx, cy, maxI(4, static_cast<int16_t>(s.h * 3 / 10)));
  }
}

// ------------------------------------------------------------------ event marks

struct MarkGeo {
  int16_t halfW;    // half the standing pet's width
  int16_t headH;    // the standing pet's height above the ground line
  int16_t groundY;  // the feet line
  int16_t right;    // the right edge of the room beside the pet (the sign's left edge, or the scene's)
};

// The pet's centre for a stage dx, as ppGachiStageDraw places it.
int16_t petCxFor(int16_t dx, int16_t sw, int16_t sh, const PpGachiSprite* sprite, bool sized, uint8_t scale,
                 uint8_t sign)
{
  int16_t cx = static_cast<int16_t>(sw / 2 + dx * sw / 240);
  if (tallStage(sw, sh) && sized) {
    int16_t room = walkRoom(sprite, scale, sw);
    int16_t d = static_cast<int16_t>(static_cast<int32_t>(dx) * room / PP_STAGE_WALK_SPAN);
    cx = static_cast<int16_t>(sw / 2 + clampI(d, static_cast<int16_t>(-room), room));
  }
  if (sign != PP_SIGN_NONE && sized) {
    int16_t reach = static_cast<int16_t>(sw / 2 - walkRoom(sprite, scale, sw));
    cx = maxI(static_cast<int16_t>(signSpot(sw, sh).x - 2 - reach), reach);
  }
  return cx;
}

void drawPill(Adafruit_GFX& gfx, int16_t sw, int16_t sh, int16_t x, int16_t y, uint8_t count)
{
  x = clampI(x, 1, static_cast<int16_t>(sw - 19));
  y = clampI(y, 1, static_cast<int16_t>(sh - 13));
  if (count > 99) {
    count = 99;
  }
  const int16_t w = count > 9 ? 24 : 18;
  x = clampI(x, 1, static_cast<int16_t>(sw - w - 1));
  gfx.fillRoundRect(x, y, w, 12, 3, kMarkInk);
  char text[4] = {'x', 0, 0, 0};
  if (count > 9) {
    text[1] = static_cast<char>('0' + count / 10);
    text[2] = static_cast<char>('0' + count % 10);
  } else {
    text[1] = static_cast<char>('0' + count);
  }
  gfx.setTextSize(1);
  gfx.setTextColor(kWhite);
  gfx.setCursor(x + 3, y + 2);
  gfx.print(text);
}

void ringAt(Adafruit_GFX& gfx, int16_t x, int16_t y, int16_t r)
{
  gfx.drawCircle(x, y, r + 1, rgb(40, 40, 40));
  gfx.drawCircle(x, y, r, kWhite);
}

// A ball, red over white with a black band and a button, in a black outline; radius 4, 7,
// 10, rising 4 px a step.
void drawCatchMark(Adafruit_GFX& gfx, int16_t sw, int16_t sh, int16_t mx, int16_t headY, const PpMarkView& v,
                   bool pillOnly)
{
  static const int8_t kR[4] = {4, 7, 10, 10};
  int16_t r = kR[v.frame > 3 ? 3 : v.frame];
  int16_t x = clampI(mx, static_cast<int16_t>(12), static_cast<int16_t>(sw - 13));
  int16_t cy = static_cast<int16_t>(maxI(13, static_cast<int16_t>(headY + 10)) + (3 - minI(v.frame, 3)) * 4);
  if (pillOnly) {
    if (v.count >= 2) {
      drawPill(gfx, sw, sh, static_cast<int16_t>(x - 10 + 2), static_cast<int16_t>(cy + 11 + 3), v.count);
    }
    return;
  }
  gfx.fillCircle(x, cy, r + 1, kMarkInk);
  gfx.fillCircle(x, cy, r, rgb(250, 250, 250));
  for (int16_t dy = static_cast<int16_t>(-r); dy < 0; ++dy) {
    int16_t half = halfChord(r, dy);
    gfx.drawFastHLine(static_cast<int16_t>(x - half), static_cast<int16_t>(cy + dy), static_cast<int16_t>(2 * half + 1),
                      rgb(225, 40, 40));
  }
  const int16_t band = r >= 7 ? 2 : 1;
  for (int16_t dy = static_cast<int16_t>(-band / 2); dy < band - band / 2; ++dy) {
    int16_t half = halfChord(r, dy);
    gfx.drawFastHLine(static_cast<int16_t>(x - half), static_cast<int16_t>(cy + dy), static_cast<int16_t>(2 * half + 1),
                      kMarkInk);
  }
  if (r >= 7) {
    gfx.fillCircle(x, cy, static_cast<int16_t>(r >= 10 ? 3 : 2), kMarkInk);
    gfx.fillCircle(x, cy, static_cast<int16_t>(r >= 10 ? 2 : 1), rgb(250, 250, 250));
  } else {
    gfx.drawPixel(x, cy, rgb(250, 250, 250));
  }
}

// A puff above the head: one circle, then three that hold a moment, spread to outlines,
// then break into dots, drifting up 2 px a step. Twice the board's size, so it reads at a
// glance; drawn over the pet.
void drawFleeMark(Adafruit_GFX& gfx, int16_t sw, int16_t cx, int16_t headY, const PpMarkView& v)
{
  int16_t x = clampI(cx, static_cast<int16_t>(32), static_cast<int16_t>(sw - 33));
  int16_t b = static_cast<int16_t>(maxI(56, static_cast<int16_t>(headY + 6)) - 2 * v.frame);
  uint16_t edge = rgb(130, 130, 130);
  switch (v.frame) {
    case 0: {
      gfx.fillCircle(x, b - 10, 10, edge);
      gfx.fillCircle(x, b - 10, 9, kWhite);
      break;
    }
    case 1: {
      gfx.fillCircle(x - 16, b - 12, 12, edge);
      gfx.fillCircle(x + 16, b - 10, 10, edge);
      gfx.fillCircle(x, b - 22, 14, edge);
      gfx.fillCircle(x - 16, b - 12, 11, kWhite);
      gfx.fillCircle(x + 16, b - 10, 9, kWhite);
      gfx.fillCircle(x, b - 22, 13, kWhite);
      break;
    }
    case 2: {
      gfx.drawCircle(x - 24, b - 16, 12, kWhite);
      gfx.drawCircle(x - 24, b - 16, 11, kWhite);
      gfx.drawCircle(x + 22, b - 14, 10, kWhite);
      gfx.drawCircle(x + 22, b - 14, 9, kWhite);
      gfx.drawCircle(x, b - 30, 14, kWhite);
      gfx.drawCircle(x, b - 30, 13, kWhite);
      break;
    }
    default: {
      gfx.fillRect(x - 31, b - 27, 4, 4, kWhite);
      gfx.fillRect(x + 27, b - 25, 4, 4, kWhite);
      gfx.fillRect(x - 2, b - 47, 4, 4, kWhite);
      break;
    }
  }
}

const int16_t kDiskR = 9;

// Where a spin's disk sits: an upper corner, on the roomier side of where the pet stood.
void diskSpot(int16_t sw, int16_t side, int16_t& x, int16_t& y)
{
  x = side > 0 ? static_cast<int16_t>(sw - kDiskR - 6) : static_cast<int16_t>(kDiskR + 6);
  y = static_cast<int16_t>(kDiskR + 6);
}

// The disk pops in over two steps, spins, and shrinks away over the last two.
void drawDiskMark(Adafruit_GFX& gfx, int16_t sw, int16_t side, const PpMarkView& v)
{
  int16_t x = 0, y = 0;
  diskSpot(sw, side, x, y);
  int16_t r = kDiskR;
  if (v.frame == 0 || v.frame == PP_MARK_DISK_STEPS - 1) {
    r = 4;
  } else if (v.frame == 1 || v.frame == PP_MARK_DISK_STEPS - 2) {
    r = 7;
  }
  ppGachiDrawDisk(gfx, x, y, r, v.frame);
}

// A blue berry falls 40 px to the feet line, squashes for a step, then rests. With a disk
// up it comes from the disk (fromX, fromY) instead.
void drawSpinMark(Adafruit_GFX& gfx, int16_t sw, int16_t sh, int16_t mx, int16_t groundY, const PpMarkView& v,
                  bool pillOnly, bool fromDisk = false, int16_t fromX = 0, int16_t fromY = 0)
{
  const int16_t r = 7;
  int16_t x = clampI(mx, static_cast<int16_t>(r + 3), static_cast<int16_t>(sw - r - 4));
  int16_t rest = static_cast<int16_t>(groundY - r - 1);
  if (pillOnly) {
    if (v.count >= 2 && v.frame >= 3) {
      drawPill(gfx, sw, sh, static_cast<int16_t>(x - 9), static_cast<int16_t>(rest - r - 6 - 12), v.count);
    }
    return;
  }
  if (v.frame == 2) {
    gfx.fillEllipse(x, groundY - 5, r + 3, 6, kMarkInk);
    gfx.fillEllipse(x, groundY - 5, r + 2, 5, rgb(70, 60, 200));
    gfx.fillCircle(x, groundY - 12, 2, rgb(60, 170, 60));
  } else {
    int16_t cy = v.frame == 0 ? static_cast<int16_t>(rest - 40) : (v.frame == 1 ? static_cast<int16_t>(rest - 20) : rest);
    int16_t bx = x;
    if (fromDisk && v.frame == 0) {
      bx = fromX;
      cy = static_cast<int16_t>(fromY + kDiskR);
    } else if (fromDisk && v.frame == 1) {
      bx = static_cast<int16_t>((fromX + x) / 2);
      cy = static_cast<int16_t>((fromY + kDiskR + rest) / 2);
    }
    gfx.fillCircle(bx, cy, r + 1, kMarkInk);
    ppGachiDrawBerry(gfx, bx, cy, r);
  }
}

// A turned-down spin: a hollow ring on the grass, radius 3 then 5, then four pixels.
void drawSpinDownMark(Adafruit_GFX& gfx, int16_t sw, int16_t mx, int16_t groundY, const PpMarkView& v)
{
  int16_t x = clampI(mx, static_cast<int16_t>(8), static_cast<int16_t>(sw - 9));
  int16_t y = static_cast<int16_t>(groundY - 6);
  if (v.frame == 0) {
    ringAt(gfx, x, y, 3);
  } else if (v.frame == 1) {
    ringAt(gfx, x, y, 5);
  } else {
    gfx.drawPixel(x - 5, y, kWhite);
    gfx.drawPixel(x + 5, y, kWhite);
    gfx.drawPixel(x, y - 5, kWhite);
    gfx.drawPixel(x, y + 5, kWhite);
  }
}

// A spin with the pantry full: the berry's outline only, on the ground. Hollow means
// nothing was gained.
void drawHollowMark(Adafruit_GFX& gfx, int16_t sw, int16_t mx, int16_t groundY, const PpMarkView& v)
{
  int16_t r = v.frame == 0 ? 4 : 7;
  int16_t x = clampI(mx, static_cast<int16_t>(10), static_cast<int16_t>(sw - 11));
  int16_t cy = static_cast<int16_t>(groundY - r - 1);
  ringAt(gfx, x, cy, r);
  ringAt(gfx, x, static_cast<int16_t>(cy - r - 3), v.frame == 0 ? 1 : 2);
}

// The marks sit where they spawned, on the roomier side of the pet (the puff above it).
// Drawn before the pet, so a pet that walks over one covers it; then the over pass
// (pillsOnly) after the pet: the count pills and the puff, which must never be hidden.
void drawMarks(Adafruit_GFX& gfx, int16_t sw, int16_t sh, const PpStagePose& pose, const MarkGeo& g,
               const PpGachiSprite* sprite, bool sized, uint8_t scale, bool pillsOnly)
{
  for (uint8_t i = 0; i < PP_MARK_KINDS; ++i) {
    const PpMarkView& v = pose.marks[i];
    if (v.frame == PP_MARK_GONE) {
      continue;
    }
    int16_t cx = petCxFor(v.dx, sw, sh, sprite, sized, scale, pose.sign);
    int16_t roomLeft = static_cast<int16_t>(cx - g.halfW);
    int16_t roomRight = static_cast<int16_t>(g.right - (cx + g.halfW));
    int16_t side = roomRight >= roomLeft ? 1 : -1;
    int16_t headY = static_cast<int16_t>(g.groundY - g.headH);
    switch (static_cast<PpMarkKind>(i)) {
      case PP_MARK_CATCH: {
        drawCatchMark(gfx, sw, sh, static_cast<int16_t>(cx + side * (g.halfW + 12)), headY, v, pillsOnly);
        break;
      }
      case PP_MARK_SPIN: {
        // With the disk up, the berry leaves the disk.
        const PpMarkView& disk = pose.marks[PP_MARK_DISK];
        int16_t fromX = 0, fromY = 0;
        const bool fromDisk = disk.frame != PP_MARK_GONE;
        if (fromDisk) {
          int16_t dcx = petCxFor(disk.dx, sw, sh, sprite, sized, scale, pose.sign);
          int16_t dside = static_cast<int16_t>(g.right - (dcx + g.halfW)) >= static_cast<int16_t>(dcx - g.halfW) ? 1 : -1;
          diskSpot(sw, dside, fromX, fromY);
        }
        drawSpinMark(gfx, sw, sh, static_cast<int16_t>(cx + side * (g.halfW + 14)), g.groundY, v, pillsOnly, fromDisk,
                     fromX, fromY);
        break;
      }
      case PP_MARK_DISK: {
        if (!pillsOnly) {
          drawDiskMark(gfx, sw, side, v);
        }
        break;
      }
      case PP_MARK_FLEE: {
        // The puff goes over the pet with the pills: a big pet would hide it.
        if (pillsOnly) {
          drawFleeMark(gfx, sw, cx, headY, v);
        }
        break;
      }
      case PP_MARK_SPIN_DOWN: {
        if (pillsOnly) {
          break;
        }
        drawSpinDownMark(gfx, sw, static_cast<int16_t>(cx + side * (g.halfW + 14)), g.groundY, v);
        break;
      }
      case PP_MARK_SPIN_HOLLOW: {
        if (pillsOnly) {
          break;
        }
        drawHollowMark(gfx, sw, static_cast<int16_t>(cx + side * (g.halfW + 14)), g.groundY, v);
        break;
      }
      default: {
        break;
      }
    }
  }
}

}  // namespace

static const PpStageRichArt* gRichArt = nullptr;

void ppGachiStageSetRichArt(const PpStageRichArt* art)
{
  gRichArt = art;
}

void ppGachiStageDraw(Adafruit_GFX& canvas, int16_t sw, int16_t sh, const PpStagePose& pose,
                      uint8_t dex, bool shiny, uint8_t oldDex, const PpMenuColors& colors)
{
  if (sw <= 0 || sh <= 0) {
    return;
  }
  canvas.setTextWrap(false);
  // The tall screen draws its places; the CLUE its four scenes.
  const bool place = pose.location != PP_STAGE_NO_LOCATION && tallStage(sw, sh);
  SceneLook look;
  if (place) {
    ppLocationDraw(canvas, pose.location, pose.night);
    look.sky = kDayMeadow.sky;
    look.sky.bottom = groundTopOf(sw, sh);
    look.shadow = ppLocationShadow(pose.location, pose.night);
  } else {
    look = drawScene(canvas, sw, sh, pose.scene);
  }
  int16_t groundY = groundOf(sw, sh);

  if (pose.emptyBall && tallStage(sw, sh)) {
    drawTallGrass(canvas, sw, sh);
    return;
  }
  if (pose.emptyBall) {
    int16_t r = minI(static_cast<int16_t>(sh * 28 / 100), static_cast<int16_t>(sw * 28 / 100));
    fillEllipseIn(canvas, sw, sh, sw / 2, groundY, r, maxI(2, r / 6), look.shadow);
    ppGachiDrawEmptyBall(canvas, sw / 2, groundY, r);
    return;
  }

  uint8_t drawDex = (pose.oldForm && oldDex != 0) ? oldDex : dex;
  const PpGachiSprite* sprite = ppGachiSpriteFor(pose.oldForm && oldDex != 0 ? PP_ART_GUEST : PP_ART_PET, drawDex, shiny);
  const PpGachiAnim* idle = ppGachiSpriteAnim(sprite, PP_SANIM_IDLE);
  const PpGachiAnim* anim = ppGachiSpriteAnim(sprite, pose.anim);
  uint8_t scale = petScale(sprite, sw, sh, groundY, ppGachiActivePack().stageScale);
  // The pose names a role when the pet has rich art: draw that role's animation. The
  // pack's sprite still gives the pet its size and the room it walks in.
  const PpGachiSprite* frameSprite = sprite;
  bool frameMirror = pose.mirror;
  const uint8_t* frameLift = nullptr;
  if (gRichArt != nullptr && !pose.oldForm && pose.role != PP_ROLE_NONE && anim != nullptr) {
    bool mirror = pose.mirror;
    const PpGachiAnim* richAnim = gRichArt->anim(dex, shiny, pose.role, pose.facing, mirror);
    const PpGachiSprite* richSprite = richAnim != nullptr ? gRichArt->sprite() : nullptr;
    if (richAnim != nullptr && richSprite != nullptr && richAnim->frames != 0) {
      anim = richAnim;
      frameSprite = richSprite;
      frameMirror = mirror;
      frameLift = gRichArt->lift != nullptr ? gRichArt->lift() : nullptr;
    }
  }

  PetSpot pet;
  pet.cx = static_cast<int16_t>(sw / 2 + pose.dx * sw / 240);
  if (tallStage(sw, sh) && idle != nullptr && scale != 0) {
    // A big pet on the 156 px scene: the wander's span shrinks to the room left, so the
    // pet never walks out of the frame.
    int16_t room = walkRoom(sprite, scale, sw);
    int16_t dx = static_cast<int16_t>(static_cast<int32_t>(pose.dx) * room / PP_STAGE_WALK_SPAN);
    pet.cx = static_cast<int16_t>(sw / 2 + clampI(dx, static_cast<int16_t>(-room), room));
  }
  if (pose.sign != PP_SIGN_NONE) {
    // The pet has walked to the sign and stopped just left of it.
    drawSign(canvas, sw, sh, pose.sign);
    if (idle != nullptr && scale != 0) {
      int16_t reach = static_cast<int16_t>(sw / 2 - walkRoom(sprite, scale, sw));
      int16_t cx = static_cast<int16_t>(signSpot(sw, sh).x - 2 - reach);
      pet.cx = maxI(cx, reach);
    }
  }
  pet.groundY = static_cast<int16_t>(groundY + pose.dy * sw / 240);

  bool sized = idle != nullptr && scale != 0;
  MarkGeo g;
  {
    g.groundY = groundY;
    g.right = pose.sign != PP_SIGN_NONE ? static_cast<int16_t>(signSpot(sw, sh).x - 1) : sw;
    if (sized) {
      int16_t top = 0;
      int16_t bottom = 0;
      frameRows(*idle, 0, top, bottom);
      g.halfW = static_cast<int16_t>(idle->w * scale / 2);
      g.headH = static_cast<int16_t>((idle->baseline - top) * scale);
    } else {
      int16_t side = static_cast<int16_t>(sh * 60 / 100);
      g.halfW = static_cast<int16_t>(side / 2);
      g.headH = side;
    }
    drawMarks(canvas, sw, sh, pose, g, sprite, sized, scale, false);
  }

  if (idle == nullptr || anim == nullptr || scale == 0) {
    int16_t side = static_cast<int16_t>(sh * 60 / 100);
    ppGachiDrawPlaceholder(canvas, static_cast<int16_t>(pet.cx - side / 2), static_cast<int16_t>(pet.groundY - side),
                           side, side, drawDex, true, colors);
    pet.headY = static_cast<int16_t>(pet.groundY - side);
    pet.halfW = static_cast<int16_t>(side / 2);
    pet.frameTop = pet.headY;
    pet.tippedH = pet.halfW;
    pet.tippedW = side;
  } else {
    int16_t s = scale;
    int16_t top = 0;
    int16_t bottom = 0;
    frameRows(*idle, 0, top, bottom);
    pet.headY = static_cast<int16_t>(pet.groundY - (idle->baseline - top) * s);
    pet.halfW = static_cast<int16_t>(idle->w * s / 2);
    pet.tippedH = static_cast<int16_t>(idle->w * s);
    pet.tippedW = static_cast<int16_t>(minI(idle->h, idle->baseline) * s);

    uint8_t frame = static_cast<uint8_t>(pose.frame % anim->frames);
    int16_t frameGround = pet.groundY;
    if (frameLift != nullptr && !pose.tipped) {
      // The art is drawn from above, where a change of pose moves the feet in the frame:
      // on this side view each frame of a standing animation is set down on the ground.
      frameGround = static_cast<int16_t>(frameGround + frameLift[frame] * s);
    }
    if (!pose.tipped) {
      frameGround = static_cast<int16_t>(frameGround + keepInsideShift(*anim, frame, scale, groundY, sw, sh));
    }
    frameRows(*anim, frame, top, bottom);
    pet.frameTop = pose.tipped ? static_cast<int16_t>(pet.groundY - pet.tippedH)
                               : static_cast<int16_t>(frameGround - (anim->baseline - top) * s);

    int16_t shadowW = pose.tipped ? static_cast<int16_t>(pet.tippedW / 2) : static_cast<int16_t>(pet.halfW * 8 / 10);
    fillEllipseIn(canvas, sw, sh, pet.cx, groundY, maxI(2, shadowW), maxI(1, s + s / 2), look.shadow);
    const uint16_t white = kWhite;
    int16_t frameCx = pet.cx;
    if (frameSprite != sprite && !pose.tipped) {
      // A rich animation can be wider than the pack's sprite, which set the room the pet
      // walks in: slide a frame that would cross the scene's edge back inside.
      int16_t left = static_cast<int16_t>((frameMirror ? anim->w - anim->originX : anim->originX) * s);
      int16_t right = static_cast<int16_t>((frameMirror ? anim->originX : anim->w - anim->originX) * s);
      frameCx = minI(frameCx, static_cast<int16_t>(sw - right));
      frameCx = maxI(frameCx, left);
    }
    ppGachiDrawFrame(canvas, frameCx, frameGround, scale, frameSprite, anim, frame, frameMirror, pose.tipped,
                     pose.silhouette ? &white : nullptr);
  }
  if (pose.dots != PP_STAGE_NO_DOTS && place) {
    drawChargeDots(canvas, pose.dots);
  }
  drawMarks(canvas, sw, sh, pose, g, sprite, sized, scale, true);
  if (pose.prop && place) {
    int16_t x = static_cast<int16_t>(sw / 2 + pose.propX * sw / 240);
    int16_t y = static_cast<int16_t>(groundY + pose.propY * sw / 240);
    ppLocationDrawToy(canvas, pose.location, x, y, ((pose.propY + 64) % 4) < 2);
  } else if (pose.prop) {
    drawProp(canvas, sw, groundY, pose);
  }
  drawSymbol(canvas, sw, sh, pose, pet, look.sky);
  if (pose.pill && place) {
    ppLocationDrawPill(canvas, pose.location);
  }
}

#endif  // PP_HAS_DISPLAY
