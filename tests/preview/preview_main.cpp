// PC preview of the PokeGachi drawing code. Renders the real pp_gachi_ui and
// pp_gachi_stage_draw code into an in-memory RGB565 canvas and writes one PPM file
// per still, plus a folder of frames per animated preview (gif_<name>/ with a
// frames.txt listing each frame and how long it shows). The animated previews are
// driven by the real stage state machine at 50 ms steps, and a frame is redrawn
// only when ppStagePose reports a change, as on the device.
// Built and run by render.sh; see there for the usage.

#include <sys/stat.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include "Arduino.h"
#include "Adafruit_GFX.h"
#include "pp_gachi_battle.h"
#include "pp_gachi_flow.h"
#include "pp_gachi_locations.h"
#include "pp_gachi_layout.h"
#include "pp_gachi_logic.h"
#include "pack_file.h"
#include "pp_gachi_pack.h"
#include "pp_gachi_sprites.h"
#include "pp_gachi_stage.h"
#include "pp_gachi_stage_draw.h"
#include "pp_gachi_text.h"
#include "pp_gachi_ui.h"
#include "pp_gfx_offset.h"
#include "pp_menu_draw.h"
#include "pp_menu_items.h"
#include "pp_menu_logic.h"
#include "pp_status_draw.h"
#include "menu_stubs.h"

namespace {

class Canvas : public Adafruit_GFX {
 public:
  Canvas(int16_t w, int16_t h) : Adafruit_GFX(w, h), px_(static_cast<size_t>(w) * h, 0) {}
  void drawPixel(int16_t x, int16_t y, uint16_t color) override {
    if (x < 0 || y < 0 || x >= width() || y >= height()) {
      return;
    }
    px_[static_cast<size_t>(y) * width() + x] = color;
  }
  uint16_t at(int16_t x, int16_t y) const { return px_[static_cast<size_t>(y) * width() + x]; }
  void fillAll(uint16_t color) { std::fill(px_.begin(), px_.end(), color); }
  bool writePpm(const std::string& path) const {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (f == nullptr) {
      return false;
    }
    std::fprintf(f, "P6\n%d %d\n255\n", width(), height());
    for (uint16_t c : px_) {
      unsigned char rgb[3];
      rgb[0] = static_cast<unsigned char>(((c >> 11) & 0x1F) * 255 / 31);
      rgb[1] = static_cast<unsigned char>(((c >> 5) & 0x3F) * 255 / 63);
      rgb[2] = static_cast<unsigned char>((c & 0x1F) * 255 / 31);
      std::fwrite(rgb, 1, 3, f);
    }
    std::fclose(f);
    return true;
  }

 private:
  std::vector<uint16_t> px_;
};

const PpMenuColors kColors = {0x0000, 0xFFFF, 0x7BEF, 0xFD20};
const uint16_t kGood = 0x07E0;
const uint16_t kBad = 0xF800;

std::string gOut;
int gFailed = 0;

#define CHECK(cond) \
  do { \
    if (!(cond)) { \
      std::printf("FAIL line %d: %s\n", __LINE__, #cond); \
      gFailed = 1; \
    } \
  } while (0)

// The safe area of a tall screen: a 1-px outline in a colour no screen uses, on the
// pixels just outside the area (margin - 1 from each edge), so nothing drawn inside
// is covered and anything that crosses the line shows. Draw it after the screen.
constexpr uint16_t kSafeOutline = 0xF81F;   // magenta

void drawSafeMargin(Canvas& c, int16_t margin = PP_GACHI_TALL_MARGIN) {
  c.drawRect(static_cast<int16_t>(margin - 1), static_cast<int16_t>(margin - 1),
             static_cast<int16_t>(c.width() - 2 * margin + 2), static_cast<int16_t>(c.height() - 2 * margin + 2),
             kSafeOutline);
}

// Pixels outside the safe area that are not the background.
int outsideSafe(const Canvas& c, uint16_t bg, int16_t margin = PP_GACHI_TALL_MARGIN) {
  int n = 0;
  for (int16_t y = 0; y < c.height(); ++y) {
    for (int16_t x = 0; x < c.width(); ++x) {
      bool inside = x >= margin && y >= margin && x < c.width() - margin && y < c.height() - margin;
      if (!inside && c.at(x, y) != bg) {
        ++n;
      }
    }
  }
  return n;
}

void save(const Canvas& c, const char* name) {
  std::string path = gOut + "/" + name + ".ppm";
  if (!c.writePpm(path)) {
    std::printf("cannot write %s\n", path.c_str());
    gFailed = 1;
  }
}

// A tall screen's still: nothing drawn outside the safe area (CHECK), then the outline, then saved.
void saveTall(Canvas& c, const std::string& name) {
  int off = outsideSafe(c, kColors.bg);
  if (off != 0) {
    std::printf("%s: %d pixel(s) outside the safe area\n", name.c_str(), off);
  }
  CHECK(off == 0);
  drawSafeMargin(c);
  save(c, name.c_str());
}

PpGachiState basePet(PpCreatureId dex, bool shiny) {
  PpGachiState st;
  ppGachiInit(st, 1234);
  st.hasPet = true;
  st.petDex = dex;
  st.petShiny = shiny;
  st.berries = 3;
  st.opponentCount = 1;
  ppGachiDexMark(st, dex, shiny);
  return st;
}

PpGachiHomeLines normalLines() {
  PpGachiHomeLines l;
  l.topLeft = "TRAVIS 1/3";
  l.topRight = "CONNECTED";
  l.topRightColor = kGood;
  l.pantryOverride = nullptr;
  l.bottom = "caught 12  fled 3  spun 8";
  l.bottomColor = kColors.dim;
  return l;
}

PpGachiHomeLines asleepLines() {
  PpGachiHomeLines l = normalLines();
  l.topRight = "DISCONNECTED";
  l.topRightColor = kBad;
  l.bottom = "DISCONNECTED";
  l.bottomColor = kBad;
  return l;
}

// ---------------------------------------------------------------- the stage

// The device's shared off-screen canvas is 240x200; the stage is drawn into one of
// the same size and its sw x sh corner is copied to the stage rectangle, as the
// device pushes it. Everything outside that corner is filled with a marker first
// and checked afterwards, so a scene or symbol drawn off the stage is caught.
constexpr uint16_t kMarker = 0x1234;
int gOffStage = 0;

void drawStage(Canvas& screen, int16_t w, int16_t h, const PpStagePose& pose, PpCreatureId dex, bool shiny, PpCreatureId oldDex) {
  int16_t x = 0;
  int16_t y = 0;
  int16_t sw = 0;
  int16_t sh = 0;
  ppGachiStageRect(w, h, x, y, sw, sh);
  CHECK(sw <= 240 && sh <= 200);
  Canvas stage(240, 200);
  stage.fillAll(kMarker);
  ppGachiStageDraw(stage, sw, sh, pose, dex, shiny, oldDex, kColors);
  int before = gOffStage;
  int16_t minX = 999;
  int16_t minY = 999;
  int16_t maxX = -1;
  int16_t maxY = -1;
  for (int16_t yy = 0; yy < 200; ++yy) {
    for (int16_t xx = 0; xx < 240; ++xx) {
      if (xx < sw && yy < sh) {
        screen.drawPixel(static_cast<int16_t>(x + xx), static_cast<int16_t>(y + yy), stage.at(xx, yy));
      } else if (stage.at(xx, yy) != kMarker) {
        ++gOffStage;
        minX = std::min(minX, xx);
        minY = std::min(minY, yy);
        maxX = std::max(maxX, xx);
        maxY = std::max(maxY, yy);
      }
    }
  }
  if (gOffStage != before) {
    std::printf("off stage %dx%d scene %d symbol %d: x %d..%d y %d..%d\n", sw, sh, pose.scene, pose.symbol, minX, maxX, minY,
                maxY);
  }
}

PpStageTimings timingsFor(PpCreatureId dex, bool shiny) {
  PpStageTimings t;
  ppGachiSpriteTimings(ppGachiSpriteFor(PP_ART_PET, dex, shiny), t);
  return t;
}

// The pose a freshly drawn home screen shows for a base state.
PpStagePose stillPose(PpStageBase base, PpCreatureId dex, bool shiny) {
  PpStage st;
  ppStageInit(st, 1000);
  ppStageSetBase(st, base, 1000);
  PpStagePose p;
  ppStagePose(st, timingsFor(dex, shiny), 1000, p);
  return p;
}

void homeWithStage(Canvas& c, int16_t w, int16_t h, const PpGachiState& st, const PpGachiHomeLines& lines, PpStageBase base) {
  ppGachiDrawHome(c, w, h, st, lines, kColors);
  drawStage(c, w, h, stillPose(base, st.petDex, st.petShiny), st.petDex, st.petShiny, 0);
}

// ---------------------------------------------------------------- animated previews

constexpr uint32_t kStepMs = 50;
constexpr uint32_t kStart = 600000;   // ten minutes after boot

// Frames of one animated preview: gif_<name>/fNNNN.ppm and frames.txt ("file ms" per line).
class Sequence {
 public:
  explicit Sequence(const std::string& name) : name_(name), dir_(gOut + "/gif_" + name) {
    mkdir(dir_.c_str(), 0755);
  }
  void frame(const Canvas& c) {
    char file[16];
    std::snprintf(file, sizeof(file), "f%04d.ppm", static_cast<int>(files_.size()));
    if (!c.writePpm(dir_ + "/" + file)) {
      std::printf("cannot write %s/%s\n", dir_.c_str(), file);
      gFailed = 1;
    }
    files_.push_back(file);
    ms_.push_back(kStepMs);
  }
  void hold() {
    if (!ms_.empty()) {
      ms_.back() += kStepMs;
    }
  }
  size_t frames() const { return files_.size(); }
  void finish() {
    FILE* f = std::fopen((dir_ + "/frames.txt").c_str(), "w");
    if (f == nullptr) {
      gFailed = 1;
      return;
    }
    for (size_t i = 0; i < files_.size(); ++i) {
      std::fprintf(f, "%s %u\n", files_[i].c_str(), static_cast<unsigned>(ms_[i]));
    }
    std::fclose(f);
    std::printf("%-28s %3u frame(s)\n", name_.c_str(), static_cast<unsigned>(files_.size()));
  }

 private:
  std::string name_;
  std::string dir_;
  std::vector<std::string> files_;
  std::vector<uint32_t> ms_;
};

struct StageRun {
  int16_t w = 240;
  int16_t h = 240;
  PpGachiState game;
  PpGachiHomeLines lines;
  PpCreatureId oldDex = 0;
  uint32_t lengthMs = 3000;
  std::function<void(PpStage&, uint32_t)> setup;   // called once at kStart
  std::function<void(PpStage&, uint32_t)> event;   // called every step before the pose
  bool safe = false;   // a tall screen's frames: nothing outside the safe area, the outline drawn
};

// Draws the home face once, then asks the real stage for a pose every 50 ms and
// redraws the stage only when the pose changed. Returns the frame count.
size_t recordStage(const std::string& name, const StageRun& run) {
  Sequence seq(name);
  Canvas screen(run.w, run.h);
  ppGachiDrawHome(screen, run.w, run.h, run.game, run.lines, kColors);
  PpStage st;
  ppStageInit(st, kStart);
  if (run.setup) {
    run.setup(st, kStart);
  }
  PpStageTimings timings = timingsFor(run.game.petDex, run.game.petShiny);
  for (uint32_t t = kStart; t < kStart + run.lengthMs; t += kStepMs) {
    if (run.event) {
      run.event(st, t);
    }
    PpStagePose pose;
    bool changed = ppStagePose(st, timings, t, pose);
    if (changed) {
      drawStage(screen, run.w, run.h, pose, run.game.petDex, run.game.petShiny, run.oldDex);
      if (run.safe) {
        Canvas shown = screen;
        int off = outsideSafe(shown, kColors.bg);
        if (off != 0) {
          std::printf("%s frame %u: %d pixel(s) outside the safe area\n", name.c_str(),
                      static_cast<unsigned>(seq.frames()), off);
        }
        CHECK(off == 0);
        drawSafeMargin(shown);
        seq.frame(shown);
      } else {
        seq.frame(screen);
      }
    } else {
      seq.hold();
    }
  }
  seq.finish();
  return seq.frames();
}

StageRun petRun(PpStageBase base) {
  StageRun r;
  r.game = basePet(4, false);
  r.game.nutrition = 4;
  r.game.happiness = 2;
  r.game.experience = 3;
  r.lines = base == PP_STAGE_ASLEEP ? asleepLines() : normalLines();
  r.setup = [base](PpStage& st, uint32_t now) { ppStageSetBase(st, base, now); };
  return r;
}

StageRun reactionRun(PpPetReaction reaction, PpStageBase base) {
  StageRun r = petRun(base);
  const uint32_t at = kStart + 300;
  r.lengthMs = 300 + ppStageReactionMs(reaction) + 500;
  r.event = [reaction, at](PpStage& st, uint32_t now) {
    if (now == at) {
      ppStageReact(st, reaction, now);
    }
  };
  return r;
}

// The same reaction for a pet whose art is Idle only (creature 6 of the stand-in pack): it must still hop.
StageRun idleOnlyReactionRun(PpPetReaction reaction, PpStageBase base) {
  StageRun r = reactionRun(reaction, base);
  r.game = basePet(6, false);
  r.game.nutrition = 4;
  r.game.happiness = 2;
  r.game.experience = 3;
  if (base == PP_STAGE_ASLEEP) {
    r.lines = normalLines();
  }
  return r;
}

void renderStageGifs() {
  // Home idle, at both screen sizes.
  {
    // Twelve seconds of the idle wander, starting the way a wake does.
    StageRun r = petRun(PP_STAGE_IDLE);
    r.lengthMs = 12000;
    r.setup = [](PpStage& st, uint32_t now) {
      ppStageSetBase(st, PP_STAGE_IDLE, now);
      st.rng = 2024;
      ppStageNudge(st, now);
    };
    recordStage("home_idle", r);
  }
  {
    StageRun r = petRun(PP_STAGE_IDLE);
    r.w = 172;
    r.h = 320;
    recordStage("home_idle_172x320", r);
  }
  {
    StageRun r = petRun(PP_STAGE_ASLEEP);
    r.lengthMs = 4000;
    recordStage("home_asleep", r);
  }
  recordStage("react_happy", reactionRun(PP_REACT_HAPPY, PP_STAGE_IDLE));
  recordStage("react_flop", reactionRun(PP_REACT_FLOP, PP_STAGE_IDLE));
  recordStage("react_berry", reactionRun(PP_REACT_BERRY, PP_STAGE_IDLE));
  recordStage("react_berry_full", reactionRun(PP_REACT_BERRY_FULL, PP_STAGE_IDLE));
  recordStage("react_alert", reactionRun(PP_REACT_ALERT, PP_STAGE_IDLE));
  {
    StageRun r = reactionRun(PP_REACT_WAKE, PP_STAGE_ASLEEP);
    r.lines = normalLines();
    recordStage("react_wake", r);
  }
  {
    StageRun r = reactionRun(PP_REACT_HAPPY, PP_STAGE_IDLE);
    r.w = 172;
    r.h = 320;
    recordStage("react_happy_172x320", r);
  }
  recordStage("react_happy_idleonly", idleOnlyReactionRun(PP_REACT_HAPPY, PP_STAGE_IDLE));
  recordStage("react_wake_idleonly", idleOnlyReactionRun(PP_REACT_WAKE, PP_STAGE_ASLEEP));
  recordStage("react_berry_idleonly", idleOnlyReactionRun(PP_REACT_BERRY, PP_STAGE_IDLE));

  const PpStageScene scenes[PP_SCENE_PLAY_COUNT] = {PP_SCENE_MEADOW, PP_SCENE_BEACH, PP_SCENE_FOREST, PP_SCENE_CAMP_NIGHT};
  const char* sceneNames[PP_SCENE_PLAY_COUNT] = {"meadow", "beach", "forest", "camp"};
  for (uint8_t i = 0; i < PP_SCENE_PLAY_COUNT; ++i) {
    StageRun r = petRun(PP_STAGE_IDLE);
    PpStageScene scene = scenes[i];
    r.lengthMs = PP_STAGE_PLAY_MS + 300;
    r.setup = [scene](PpStage& st, uint32_t now) {
      ppStageSetBase(st, PP_STAGE_IDLE, now);
      ppStageStartPlay(st, scene, now);
    };
    recordStage(std::string("play_") + sceneNames[i], r);
    if (i == 0) {
      r.w = 172;
      r.h = 320;
      recordStage("play_meadow_172x320", r);
    }
  }
  {
    StageRun r = petRun(PP_STAGE_IDLE);
    r.game = basePet(2, false);   // evolving from dex 1 into dex 2
    r.oldDex = 1;
    r.lengthMs = PP_STAGE_EVOLVE_MS + 300;
    r.setup = [](PpStage& st, uint32_t now) {
      ppStageSetBase(st, PP_STAGE_IDLE, now);
      ppStageStartEvolve(st, now);
    };
    recordStage("evolve", r);
  }
  {
    StageRun r;
    ppGachiInit(r.game, 99);
    r.lines = normalLines();
    r.lengthMs = 1000;
    recordStage("home_nopet", r);
  }
  {
    StageRun r = petRun(PP_STAGE_IDLE);
    r.setup = [](PpStage& st, uint32_t now) {
      ppStageSetBase(st, PP_STAGE_IDLE, now);
      ppStageSetAnimations(st, false);
    };
    // Reactions arrive too; with Animations OFF they must change nothing.
    r.event = [](PpStage& st, uint32_t now) {
      if (now == kStart + 500) {
        ppStageReact(st, PP_REACT_HAPPY, now);
      }
    };
    size_t frames = recordStage("home_anim_off", r);
    CHECK(frames == 1);
  }
}

// ppGachiDrawFrame on a tiny lopsided sprite (the dummy art is round, so it cannot show
// mirroring or tipping). Frame, 3 wide and 2 tall, ground under row 1:
//   row 0:  A . .     (the "head", at the left)
//   row 1:  B B B     (the "feet")
void checkFrameDrawing() {
  static const uint8_t kPix[] = {0x10, 0x00, 0x22, 0x20};
  static const uint16_t kMs[] = {100};
  static uint16_t pal[16] = {0};
  pal[1] = 0xAAAA;
  pal[2] = 0xBBBB;
  PpGachiSprite spr = {};
  spr.palette = pal;
  spr.anim[PP_SANIM_IDLE] = {3, 2, 1, 1, 2, kMs, kPix};
  const PpGachiAnim* a = &spr.anim[PP_SANIM_IDLE];
  const uint16_t A = 0xAAAA;
  const uint16_t B = 0xBBBB;
  {
    Canvas c(20, 30);
    ppGachiDrawFrame(c, 10, 20, 1, &spr, a, 0, false, false);
    CHECK(c.at(9, 18) == A && c.at(10, 18) == 0 && c.at(11, 18) == 0);
    CHECK(c.at(9, 19) == B && c.at(10, 19) == B && c.at(11, 19) == B);
    CHECK(c.at(10, 20) == 0);   // nothing under the ground line
  }
  {
    Canvas c(20, 30);
    ppGachiDrawFrame(c, 10, 20, 1, &spr, a, 0, true, false);
    // Mirrored about the line originX columns in from the crop's left edge (x = 10 here).
    CHECK(c.at(10, 18) == A && c.at(9, 18) == 0 && c.at(11, 18) == 0);
    CHECK(c.at(8, 19) == B && c.at(9, 19) == B && c.at(10, 19) == B && c.at(11, 19) == 0);
  }
  {
    // On its side, a quarter turn clockwise: head to the right, feet to the left,
    // the frame's right edge resting on the ground line.
    Canvas c(20, 30);
    ppGachiDrawFrame(c, 10, 20, 1, &spr, a, 0, false, true);
    CHECK(c.at(10, 17) == A && c.at(10, 18) == 0 && c.at(10, 19) == 0);
    CHECK(c.at(9, 17) == B && c.at(9, 18) == B && c.at(9, 19) == B);
    CHECK(c.at(9, 20) == 0 && c.at(10, 20) == 0);
  }
  {
    Canvas c(20, 30);
    ppGachiDrawFrame(c, 10, 20, 1, &spr, a, 0, true, true);
    CHECK(c.at(9, 17) == A && c.at(10, 17) == B && c.at(10, 19) == B);
  }
  {
    // Scale 2: each pixel a 2x2 block, still standing on the ground line.
    Canvas c(30, 30);
    ppGachiDrawFrame(c, 10, 20, 2, &spr, a, 0, false, false);
    CHECK(c.at(8, 16) == A && c.at(9, 17) == A && c.at(10, 16) == 0);
    CHECK(c.at(8, 19) == B && c.at(13, 19) == B && c.at(8, 20) == 0);
  }
  CHECK(ppGachiSpriteScale(&spr, 9, 6) == 3);
  CHECK(ppGachiSpriteScale(&spr, 2, 6) == 0);
  CHECK(ppGachiSpriteScale(nullptr, 100, 100) == 0);
}

// A screen that counts drawRGBBitmap calls and keeps what they draw.
struct PushScreen {
  Canvas pixels{320, 320};
  int calls = 0;
  void drawRGBBitmap(int16_t x, int16_t y, uint16_t* buf, int16_t w, int16_t h) {
    ++calls;
    pixels.drawRGBBitmap(x, y, buf, w, h);
  }
};

// ppGachiStagePush from a 240x200 canvas, as on the device: a full-width stage goes in
// one call, a 172-wide one row by row with the 240 stride, and every pixel lands right.
void checkStagePush() {
  GFXcanvas16 canvas(240, 200);
  CHECK(canvas.getBuffer() != nullptr);
  for (int16_t y = 0; y < 200; ++y) {
    for (int16_t x = 0; x < 240; ++x) {
      canvas.drawPixel(x, y, static_cast<uint16_t>(y * 240 + x + 1));
    }
  }
  const int16_t sizes[2][2] = {{240, 120}, {172, 164}};
  for (uint8_t s = 0; s < 2; ++s) {
    int16_t sw = sizes[s][0];
    int16_t sh = sizes[s][1];
    PushScreen screen;
    CHECK(ppGachiStagePush(screen, canvas, 3, 14, sw, sh));
    CHECK(screen.calls == (sw == 240 ? 1 : sh));
    int bad = 0;
    for (int16_t y = 0; y < sh; ++y) {
      for (int16_t x = 0; x < sw; ++x) {
        if (screen.pixels.at(static_cast<int16_t>(3 + x), static_cast<int16_t>(14 + y)) != static_cast<uint16_t>(y * 240 + x + 1)) {
          ++bad;
        }
      }
    }
    CHECK(bad == 0);
    CHECK(screen.pixels.at(static_cast<int16_t>(3 + sw), 14) == 0);    // nothing right of the area
    CHECK(screen.pixels.at(3, static_cast<int16_t>(14 + sh)) == 0);    // nothing under it
  }
  PushScreen screen;
  CHECK(!ppGachiStagePush(screen, canvas, 0, 0, 241, 10));
  CHECK(!ppGachiStagePush(screen, canvas, 0, 0, 100, 201));
  CHECK(!ppGachiStagePush(screen, canvas, 0, 0, 0, 10));
  CHECK(screen.calls == 0);
}

// How many pixels of `c` hold `color`, and whether every non-zero pixel lies in the
// rectangle [x0, x0 + w) x [y0, y0 + h).
int countColor(const Canvas& c, uint16_t color) {
  int n = 0;
  for (int16_t y = 0; y < c.height(); ++y) {
    for (int16_t x = 0; x < c.width(); ++x) {
      if (c.at(x, y) == color) {
        ++n;
      }
    }
  }
  return n;
}

bool onlyInside(const Canvas& c, int16_t x0, int16_t y0, int16_t w, int16_t h) {
  for (int16_t y = 0; y < c.height(); ++y) {
    for (int16_t x = 0; x < c.width(); ++x) {
      bool inside = x >= x0 && y >= y0 && x < x0 + w && y < y0 + h;
      if (!inside && c.at(x, y) != 0) {
        return false;
      }
    }
  }
  return true;
}

// PpOffsetGfx, the window the pet stage draws through on a buffered screen: pixels land
// at the offset, and nothing outside the w x h window reaches the base.
void checkOffsetGfx() {
  const uint16_t A = 0x1111;
  {
    // Window 30x16 at (10, 20) of a 64x64 base.
    Canvas base(64, 64);
    PpOffsetGfx g(base, 10, 20, 30, 16);
    CHECK(g.width() == 30 && g.height() == 16);
    g.drawPixel(0, 0, A);
    g.drawPixel(29, 15, A);
    CHECK(base.at(10, 20) == A && base.at(39, 35) == A);
    g.drawPixel(30, 0, A);
    g.drawPixel(0, 16, A);
    g.drawPixel(-1, 0, A);
    g.drawPixel(0, -1, A);
    CHECK(countColor(base, A) == 2);
  }
  {
    // fillRect over the top-left and the bottom-right corners: only the inside lands.
    Canvas base(64, 64);
    PpOffsetGfx g(base, 10, 20, 30, 16);
    g.fillRect(-5, -5, 10, 10, A);
    CHECK(countColor(base, A) == 25);
    CHECK(base.at(10, 20) == A && base.at(14, 24) == A && base.at(15, 20) == 0 && base.at(10, 25) == 0);
    g.fillRect(25, 10, 10, 10, A);
    CHECK(countColor(base, A) == 25 + 5 * 6);
    CHECK(base.at(39, 35) == A);
    CHECK(onlyInside(base, 10, 20, 30, 16));
  }
  {
    // Lines and text crossing the edges.
    Canvas base(64, 64);
    PpOffsetGfx g(base, 10, 20, 30, 16);
    g.drawFastHLine(-3, 2, 40, A);
    CHECK(countColor(base, A) == 30);
    CHECK(base.at(10, 22) == A && base.at(39, 22) == A);
    g.drawFastVLine(4, -3, 40, A);
    CHECK(countColor(base, A) == 30 + 16 - 1);
    g.drawLine(-10, -10, 50, 50, A);
    g.fillCircle(28, 14, 6, A);
    g.setTextSize(2);
    g.setTextColor(A);
    g.setCursor(24, 8);
    g.print("W");
    CHECK(onlyInside(base, 10, 20, 30, 16));
  }
  {
    // drawRGBBitmap partly outside, on the right and bottom edges and on the top-left
    // corner, called on the window and through an Adafruit_GFX reference to it.
    uint16_t bmp[16];
    for (uint16_t i = 0; i < 16; ++i) {
      bmp[i] = static_cast<uint16_t>(i + 1);
    }
    Canvas base(64, 64);
    PpOffsetGfx g(base, 10, 20, 30, 16);
    g.drawRGBBitmap(28, 14, static_cast<const uint16_t*>(bmp), 4, 4);
    CHECK(base.at(38, 34) == 1 && base.at(39, 34) == 2 && base.at(38, 35) == 5 && base.at(39, 35) == 6);
    g.drawRGBBitmap(-2, -2, bmp, 4, 4);
    CHECK(base.at(10, 20) == 11 && base.at(11, 20) == 12 && base.at(10, 21) == 15 && base.at(11, 21) == 16);
    CHECK(onlyInside(base, 10, 20, 30, 16));
    int lit = 0;
    for (uint16_t v = 1; v <= 16; ++v) {
      lit += countColor(base, v);
    }
    CHECK(lit == 8);
    Canvas base2(64, 64);
    PpOffsetGfx g2(base2, 10, 20, 30, 16);
    Adafruit_GFX& ref = g2;
    ref.drawRGBBitmap(28, 14, bmp, 4, 4);
    CHECK(base2.at(38, 34) == 1 && base2.at(39, 35) == 6);
    CHECK(onlyInside(base2, 38, 34, 2, 2));
  }
  {
    // A negative offset: the window starts left of and above the base.
    Canvas base(64, 64);
    PpOffsetGfx g(base, -10, -10, 30, 30);
    g.fillRect(0, 0, 30, 30, A);
    CHECK(countColor(base, A) == 20 * 20);
    CHECK(base.at(0, 0) == A && base.at(19, 19) == A && base.at(20, 0) == 0 && base.at(0, 20) == 0);
    g.drawPixel(15, 12, 0x2222);
    CHECK(base.at(5, 2) == 0x2222);
  }
}

// Every scene behind the idle pet, and the placeholder for a species with no sprite.
void renderStageStills() {
  const PpStageScene scenes[PP_SCENE_COUNT] = {PP_SCENE_MEADOW, PP_SCENE_BEACH, PP_SCENE_FOREST, PP_SCENE_CAMP_NIGHT,
                                               PP_SCENE_MEADOW_NIGHT};
  const char* names[PP_SCENE_COUNT] = {"scene_meadow", "scene_beach", "scene_forest", "scene_camp", "scene_meadow_night"};
  const int16_t sizes[2][2] = {{240, 240}, {172, 320}};
  for (uint8_t s = 0; s < 2; ++s) {
    int16_t w = sizes[s][0];
    int16_t h = sizes[s][1];
    for (uint8_t i = 0; i < PP_SCENE_COUNT; ++i) {
      Canvas c(w, h);
      PpGachiState st = basePet(4, false);
      ppGachiDrawHome(c, w, h, st, normalLines(), kColors);
      PpStagePose pose = stillPose(PP_STAGE_IDLE, 4, false);
      pose.scene = scenes[i];
      drawStage(c, w, h, pose, 4, false, 0);
      save(c, (std::string(names[i]) + (s == 0 ? "" : "_172x320")).c_str());
    }
  }
  Canvas c(240, 240);
  PpGachiState st = basePet(99, false);   // no such species: no sprite
  ppGachiDrawHome(c, 240, 240, st, normalLines(), kColors);
  drawStage(c, 240, 240, stillPose(PP_STAGE_IDLE, 99, false), 99, false, 0);
  save(c, "home_placeholder");
}

// A feed card whose sprite plays its animation. The card's frame clock is the real
// stage: a stage whose Idle timing is the card animation's timing loops it exactly as
// the home screen loops Idle, so the frame shown at each time comes from ppStagePose.
size_t recordCard(const std::string& name, const PpGachiCard& card, int16_t w, int16_t h) {
  Sequence seq(name);
  Canvas c(w, h);
  ppGachiDrawCard(c, w, h, card, kColors);
  const PpGachiSprite* spr = ppGachiSpriteFor(PP_ART_PET, card.dex, card.shiny);
  const PpGachiAnim* anim = ppGachiSpriteAnim(spr, static_cast<PpStageAnim>(card.spriteAnim));
  PpStageTimings timings = {};
  if (anim != nullptr) {
    timings.anim[PP_SANIM_IDLE].frames = anim->frames;
    timings.anim[PP_SANIM_IDLE].ms = anim->ms;
  }
  PpStage st;
  ppStageInit(st, kStart);
  ppStageSetBase(st, PP_STAGE_IDLE, kStart);
  int lastFrame = -1;
  for (uint32_t t = kStart; t < kStart + PP_GACHI_CARD_MS; t += kStepMs) {
    PpStagePose pose;
    ppStagePose(st, timings, t, pose);
    if (pose.frame != lastFrame) {
      ppGachiDrawCardSprite(c, w, h, card, pose.frame, kColors);
      seq.frame(c);
      lastFrame = pose.frame;
    } else {
      seq.hold();
    }
  }
  seq.finish();
  return seq.frames();
}

void renderCardGifs() {
  PpGachiCard card = {};
  ppGachiResultText(PP_GACHI_ACT_FEED, PP_GACHI_OK, card.line1, card.line2);
  card.spriteAnim = PP_SANIM_EAT;
  card.berry = true;
  card.dex = 4;
  recordCard("card_feed_eat", card, 240, 240);
  // Creature 6 of the stand-in pack has Idle only, so the card idles.
  card.dex = 6;
  CHECK(ppGachiSpriteAnim(ppGachiSpriteFor(PP_ART_PET, 6, false), PP_SANIM_EAT) ==
        ppGachiSpriteAnim(ppGachiSpriteFor(PP_ART_PET, 6, false), PP_SANIM_IDLE));
  recordCard("card_feed_noeat", card, 240, 240);
}

void renderHomes(int16_t w, int16_t h, const char* suffix) {
  auto name = [&](const char* base) { return std::string(base) + suffix; };
  {
    Canvas c(w, h);
    PpGachiState st = basePet(4, false);
    st.nutrition = 4;
    st.happiness = 2;
    st.experience = 3;
    homeWithStage(c, w, h, st, normalLines(), PP_STAGE_IDLE);
    save(c, name("home_pet").c_str());
  }
  {
    Canvas c(w, h);
    PpGachiState st = basePet(2, false);
    st.nutrition = 10;
    st.happiness = 10;
    st.experience = 10;
    homeWithStage(c, w, h, st, normalLines(), PP_STAGE_IDLE);
    save(c, name("home_ready").c_str());
  }
  {
    Canvas c(w, h);
    PpGachiState st = basePet(2, true);
    st.nutrition = 10;
    st.happiness = 7;
    st.experience = 9;
    st.berries = 10;
    st.opponentCount = 5;
    homeWithStage(c, w, h, st, normalLines(), PP_STAGE_IDLE);
    save(c, name("home_shiny_10").c_str());
  }
  {
    Canvas c(w, h);
    PpGachiState st;
    ppGachiInit(st, 99);
    homeWithStage(c, w, h, st, normalLines(), PP_STAGE_EMPTY);
    save(c, name("home_nopet_first").c_str());
  }
  {
    Canvas c(w, h);
    PpGachiState st;
    ppGachiInit(st, 99);
    ppGachiDexMark(st, 1, false);
    ppGachiDexMark(st, 2, false);
    ppGachiDexMark(st, 3, false);
    st.sanctuaryCount = 1;
    st.sanctuary[0].dex = 3;
    PpGachiHomeLines l = normalLines();
    l.bottom = "POKEMON FULL";
    l.bottomColor = kBad;
    homeWithStage(c, w, h, st, l, PP_STAGE_EMPTY);
    save(c, name("home_nopet_retired").c_str());
  }
  {
    Canvas c(w, h);
    PpGachiState st = basePet(4, false);
    st.nutrition = 5;
    st.happiness = 1;
    st.experience = 0;
    PpGachiHomeLines l = normalLines();
    l.topRight = "DISCONNECTED";
    l.topRightColor = kBad;
    l.pantryOverride = "sleep in 04:32";
    l.bottom = "BAG FULL";
    l.bottomColor = kBad;
    homeWithStage(c, w, h, st, l, PP_STAGE_ASLEEP);
    save(c, name("home_countdown").c_str());
  }
}

void renderCards(int16_t w, int16_t h, const char* suffix) {
  auto name = [&](const char* base) { return std::string(base) + suffix; };
  {
    Canvas c(w, h);
    PpGachiCard card = {};
    card.dex = 4;
    card.spriteAnim = PP_SANIM_EAT;
    card.berry = true;
    ppGachiResultText(PP_GACHI_ACT_FEED, PP_GACHI_OK, card.line1, card.line2);
    ppGachiDrawCard(c, w, h, card, kColors);
    save(c, name("card_feed").c_str());
  }
  {
    Canvas c(w, h);
    PpGachiCard card = {};
    card.dex = 2;
    card.shiny = true;
    card.line1 = "A new pet! *";
    card.line2 = "BLOB";
    ppGachiDrawCard(c, w, h, card, kColors);
    save(c, name("card_arrival").c_str());
  }
  {
    Canvas c(w, h);
    PpGachiCard card = {};
    card.dex = 0;
    card.emptyBall = true;
    ppGachiResultText(PP_GACHI_ACT_BATTLE, PP_GACHI_NO_PET, card.line1, card.line2);
    ppGachiDrawCard(c, w, h, card, kColors);
    save(c, name("card_nopet").c_str());
  }
  {
    Canvas c(w, h);
    PpGachiCard card = {};
    card.dex = 5;
    ppGachiResultText(PP_GACHI_ACT_PLAY, PP_GACHI_PLAY_FULL, card.line1, card.line2);
    ppGachiDrawCard(c, w, h, card, kColors);
    save(c, name("card_long").c_str());
  }
  // The card a pack switch shows: the new game's pet, or the empty ball.
  {
    Canvas c(w, h);
    PpGachiCard card = {};
    card.dex = 2;
    card.line1 = "Now playing";
    card.line2 = ppGachiActivePack().name;
    ppGachiDrawCard(c, w, h, card, kColors);
    save(c, name("card_now_playing").c_str());
  }
  {
    Canvas c(w, h);
    PpGachiCard card = {};
    card.emptyBall = true;
    card.line1 = "Now playing";
    card.line2 = ppGachiActivePack().name;
    ppGachiDrawCard(c, w, h, card, kColors);
    save(c, name("card_now_playing_empty").c_str());
  }
}

void renderBattles(int16_t w, int16_t h, const char* suffix) {
  auto name = [&](const char* base) { return std::string(base) + suffix; };
  {
    Canvas c(w, h);
    PpGachiBattle b;
    ppGachiBattleBegin(b, 2);
    b.myWins = 1;
    b.cursor = 1;
    ppGachiDrawBattle(c, w, h, b, false, 4, false, kColors);
    save(c, name("battle_pick").c_str());
  }
  {
    Canvas c(w, h);
    PpGachiBattle b;
    ppGachiBattleBegin(b, 5);
    ppGachiBattleNext(b);
    ppGachiBattleThrow(b, PP_PICK_FIRE);   // WATER beats FIRE
    ppGachiDrawBattle(c, w, h, b, true, 4, true, kColors);
    save(c, name("battle_round").c_str());
  }
}

// Null-safe, so the standin checks fail cleanly (not crash) when a smaller pack is previewed.
bool same(const char* a, const char* b) { return a != nullptr && b != nullptr && std::strcmp(a, b) == 0; }

void drawMenuScene(int16_t w, int16_t h, const PpMenuState& st, const char* name, const PpMenu& m = ppSettingsMenu(),
                   bool safe = false);

void drawMenuScene(int16_t w, int16_t h, const PpMenuState& st, const char* name, const PpMenu& m, bool safe) {
  PpMenuView view;
  ppMenuBuildView(st, m, ppMenuRowsThatFit(h), view);
  Canvas c(w, h);
  ppMenuDraw(c, w, h, view, kColors);
  if (safe) {
    saveTall(c, name);
  } else {
    save(c, name);
  }
}

// The tap geometry matches the drawing (no files written): every pixel of a menu row's
// highlight maps back to that row through ppMenuRowAt, and the battle's highlighted pick
// lies inside that pick's tap zone, on the CLUE's screen and the 1.47's.
void checkTapGeometry() {
  struct Size { int16_t w, h; };
  const Size sizes[] = {{240, 240}, {172, 320}};
  for (const Size& sz : sizes) {
    PpMenuState st;
    ppMenuOpen(st, ppSettingsMenu(), 1000);
    uint8_t rows = ppMenuRowCount(st, ppSettingsMenu());
    for (uint8_t r = 0; r < rows; ++r) {
      st.cursor[st.depth] = r;
      PpMenuView view;
      ppMenuBuildView(st, ppSettingsMenu(), ppMenuRowsThatFit(sz.h), view);
      Canvas c(sz.w, sz.h);
      ppMenuDraw(c, sz.w, sz.h, view, kColors);
      int16_t want = static_cast<int16_t>(r - view.firstRow);
      int lit = 0;
      for (int16_t y = 0; y < sz.h; ++y) {
        // Left of the text, inside the highlight.
        if (c.at(7, y) == kColors.accent) {
          ++lit;
          CHECK(ppMenuRowAt(sz.h, y) == want);
        }
      }
      CHECK(lit > 0);
    }
    PpGachiBattleLayout bl;
    ppGachiBattleLayout(sz.w, sz.h, bl);
    PpTouchZone zones[PP_GACHI_BATTLE_PICKS];
    CHECK(ppGachiBattleZones(bl, zones) == PP_GACHI_BATTLE_PICKS);
    for (uint8_t pick = 0; pick < PP_PICK_COUNT; ++pick) {
      PpGachiBattle b;
      ppGachiBattleBegin(b, 5);
      for (uint8_t k = 0; k < pick; ++k) {
        ppGachiBattleNext(b);
      }
      Canvas c(sz.w, sz.h);
      if (ppGachiLayoutIsTall(sz.w, sz.h)) {
        // The tall triangle: every button has an orange edge; only the pick's is filled,
        // and its middle lies in its own zone.
        ppGachiDrawTallBattle(c, sz.w, sz.h, b, false, 4, false, normalLines(), kColors);
        for (uint8_t i = 0; i < PP_PICK_COUNT; ++i) {
          int16_t mx = static_cast<int16_t>(bl.picks[i].x + 4);
          int16_t my = static_cast<int16_t>(bl.picks[i].y + bl.picks[i].h / 2);
          CHECK((c.at(mx, my) == kColors.accent) == (i == pick));
          const PpTouchZone& z = zones[i];
          CHECK(z.id == i + 1 && mx >= z.x && my >= z.y && mx < z.x + z.w && my < z.y + z.h);
        }
        continue;
      }
      ppGachiDrawBattle(c, sz.w, sz.h, b, false, 4, false, kColors);
      int lit = 0;
      // From just above the tap zones down: the sprites above may hold the accent colour.
      // The highlight is the drawn cell, and the cell lies in that pick's zone.
      for (int16_t y = static_cast<int16_t>(bl.zones[0].y - 4); y < sz.h; ++y) {
        for (int16_t x = 0; x < sz.w; ++x) {
          if (c.at(x, y) == kColors.accent) {
            ++lit;
            const PpRect& cell = bl.picks[pick];
            const PpTouchZone& z = zones[pick];
            CHECK(x >= cell.x && y >= cell.y && x < cell.x + cell.w && y < cell.y + cell.h);
            CHECK(z.id == pick + 1 && x >= z.x && y >= z.y && x < z.x + z.w && y < z.y + z.h);
          }
        }
      }
      CHECK(lit > 0);
    }
  }
}

PpMenuState openGachi() {
  PpMenuState st;
  ppMenuOpenAt(st, ppSettingsMenu(), ppMenuPagePokegachi(), 1000);
  return st;
}

void nextTo(PpMenuState& st, uint8_t row) {
  for (int i = 0; i < 40 && st.cursor[st.depth] != row; ++i) {
    ppMenuInput(st, ppSettingsMenu(), PP_MENU_IN_NEXT, 1000);
  }
}

// Finds the row with this label on the current page and puts the cursor on it.
bool toRow(PpMenuState& st, const char* label, const PpMenu& m = ppSettingsMenu()) {
  uint8_t rows = ppMenuRowCount(st, m);
  for (uint8_t i = 0; i < rows; ++i) {
    PpMenuView v{};   // zeroed: rows past rowCount read as null, which same() refuses
    ppMenuBuildView(st, m, PP_MENU_MAX_VISIBLE, v);
    for (uint8_t k = 0; k < v.rowCount; ++k) {
      if (v.rows[k].selected && same(v.rows[k].label, label)) {
        return true;
      }
    }
    ppMenuInput(st, m, PP_MENU_IN_NEXT, 1000);
  }
  return false;
}

bool enter(PpMenuState& st, const char* label, const PpMenu& m = ppSettingsMenu()) {
  if (!toRow(st, label, m)) {
    return false;
  }
  return ppMenuInput(st, m, PP_MENU_IN_SELECT, 1000).outcome == PP_MENU_OUT_REDRAW;
}

// The rows of the PokeGachi page and the top page, read through a view.
void checkGachiValues() {
  const PpMenu& m = ppSettingsMenu();
  PpMenuView v{};   // zeroed: rows past rowCount read as null, which same() refuses

  // Top page: one PokeGachi row, a switch while off and a way in while on.
  gStubGachiEnabled = false;
  PpMenuState top;
  ppMenuOpen(top, m, 1000);
  ppMenuBuildView(top, m, PP_MENU_MAX_VISIBLE, v);
  // The rows above it (Backlight, Update) depend on the board: find it by its label.
  int gachiRow = -1;
  for (uint8_t i = 0; i < v.rowCount; ++i) {
    if (same(v.rows[i].label, "PokeGachi")) {
      gachiRow = i;
    }
  }
  CHECK(gachiRow >= 0);
  const uint8_t totalTop = v.totalRows;
  CHECK(gachiRow >= 0 && same(v.rows[gachiRow].value, "OFF"));
  CHECK(toRow(top, "PokeGachi"));
  PpMenuResult r = ppMenuInput(top, m, PP_MENU_IN_SELECT, 1000);
  CHECK(r.outcome == PP_MENU_OUT_ACTION && r.id == PP_MENU_ACTION_GACHI_ENABLE);
  gStubGachiEnabled = true;   // what the display does for that action
  ppMenuBuildView(top, m, PP_MENU_MAX_VISIBLE, v);
  CHECK(v.totalRows == totalTop);   // one row, whichever it shows
  CHECK(gachiRow >= 0 && same(v.rows[gachiRow].label, "PokeGachi") && same(v.rows[gachiRow].value, ">"));
  r = ppMenuInput(top, m, PP_MENU_IN_SELECT, 1000);
  CHECK(r.outcome == PP_MENU_OUT_REDRAW && top.depth == 1);
  ppMenuBuildView(top, m, PP_MENU_MAX_VISIBLE, v);
  CHECK(same(v.title, "POKEGACHI"));

  // PokeGachi page with no pet: Play, Battle, Feed, Pokedex, Settings.
  ppGachiInit(gStubGachi, 7);
  PpMenuState st = openGachi();
  ppMenuBuildView(st, m, PP_MENU_MAX_VISIBLE, v);
  CHECK(v.totalRows == 6);
  CHECK(same(v.rows[1].label, "Play") && same(v.rows[1].value, "no pet"));
  CHECK(same(v.rows[2].label, "Battle") && same(v.rows[2].value, "no pet"));
  CHECK(same(v.rows[3].label, "Feed") && same(v.rows[3].value, "no pet"));
  CHECK(same(v.rows[4].label, "Pokedex") && same(v.rows[5].label, "Settings"));
  CHECK(v.rows[1].selected);

  gStubGachi.hasPet = true;
  gStubGachi.petDex = 1;  // a first form, not ready
  gStubGachi.berries = 3;
  gStubGachi.opponentCount = 2;
  ppMenuBuildView(st, m, PP_MENU_MAX_VISIBLE, v);
  CHECK(v.totalRows == 6);
  CHECK(same(v.rows[2].value, "2 waiting") && same(v.rows[3].value, "3 berries"));

  // Ready: Evolve appears as the first row, and a newly opened page starts on it.
  gStubGachi.nutrition = gStubGachi.happiness = gStubGachi.experience = 5;
  st = openGachi();
  ppMenuBuildView(st, m, PP_MENU_MAX_VISIBLE, v);
  CHECK(v.totalRows == 7);
  CHECK(same(v.rows[1].label, "Evolve") && same(v.rows[1].value, "READY") && v.rows[1].selected);
  CHECK(same(v.rows[2].label, "Play"));
  gStubGachi.petDex = 3;  // a final form
  gStubGachi.nutrition = gStubGachi.happiness = gStubGachi.experience = 10;
  ppMenuBuildView(st, m, PP_MENU_MAX_VISIBLE, v);
  CHECK(same(v.rows[1].label, "Retire") && same(v.rows[1].value, "READY"));
}

void checkReset() {
  const PpMenu& m = ppSettingsMenu();
  gStubGachiEnabled = true;
  PpMenuState st = openGachi();
  CHECK(enter(st, "Settings"));
  PpMenuView v{};   // zeroed: rows past rowCount read as null, which same() refuses
  ppMenuBuildView(st, m, PP_MENU_MAX_VISIBLE, v);
  CHECK(same(v.title, "SETTINGS") && v.totalRows == 3);
  CHECK(same(v.rows[1].label, "Enabled") && same(v.rows[1].value, "ON"));
  CHECK(enter(st, "Reset game"));
  ppMenuBuildView(st, m, PP_MENU_MAX_VISIBLE, v);
  CHECK(same(v.title, "RESET GAME?"));
  CHECK(v.rowCount == 3 && same(v.rows[1].label, "No, keep it") && v.rows[1].selected);
  PpMenuResult r = ppMenuInput(st, m, PP_MENU_IN_SELECT, 1000);
  CHECK(r.outcome == PP_MENU_OUT_ACTION && r.id == PP_MENU_ACTION_GACHI_RESET_NO);
}

// Packs the pack stills need besides the stand-in, opened by main.
PpPack gLongNamePack;   // the stand-in with 10 character creature names
PpPack gLimitPack;      // 255 creatures
PpPack* gStandinPack = nullptr;

// Loads `path` into slot 2, renames every creature to a 10 character name and fixes the checksum,
// so the preview can draw the longest names without a committed fixture for it.
bool openLongNamePack(const char* path, PpPack& out) {
  PpPackSource src = testPackSource(2, path);
  uint8_t* b = testPackBytes(2);
  uint32_t len = src.length;
  if (b == nullptr || len < 48) {
    return false;
  }
  uint16_t sections = static_cast<uint16_t>(b[36] | (b[37] << 8));
  uint32_t crtr = 0;
  for (uint16_t i = 0; i < sections; ++i) {
    uint32_t e = 40u + 12u * i;
    if (std::memcmp(b + e, "CRTR", 4) == 0) {
      crtr = static_cast<uint32_t>(b[e + 4] | (b[e + 5] << 8) | (b[e + 6] << 16) | (static_cast<uint32_t>(b[e + 7]) << 24));
    }
  }
  if (crtr == 0) {
    return false;
  }
  uint16_t count = static_cast<uint16_t>(b[crtr] | (b[crtr + 1] << 8));
  uint16_t stride = static_cast<uint16_t>(b[crtr + 2] | (b[crtr + 3] << 8));
  for (uint16_t c = 0; c < count; ++c) {
    uint8_t* rec = b + crtr + 8u + static_cast<uint32_t>(c) * stride;
    std::memset(rec + 10, 0, 12);
    std::snprintf(reinterpret_cast<char*>(rec + 10), 12, "ABCDEFGHI%c", static_cast<char>('1' + (c % 9)));
  }
  b[12] = b[13] = b[14] = b[15] = 0;
  uint32_t crc = ppPackCrc32(b, len, 0);
  b[12] = static_cast<uint8_t>(crc);
  b[13] = static_cast<uint8_t>(crc >> 8);
  b[14] = static_cast<uint8_t>(crc >> 16);
  b[15] = static_cast<uint8_t>(crc >> 24);
  return ppPackOpen(src, out) == PP_PACK_OK;
}

// Menus that depend on which packs the build has, and the longest texts.
void renderPackMenus(int16_t w, int16_t h, const char* suffix) {
  auto name = [&](const char* base) { return std::string(base) + suffix; };
  const PpMenu& m = ppSettingsMenu();
  PpMenuView v{};   // zeroed: rows past rowCount read as null, which same() refuses
  ppGachiSetActivePack(gStandinPack);
  gStubGachiEnabled = true;
  gStubGachiAvailable = true;
  ppGachiInit(gStubGachi, 5);
  gStubGachi.hasPet = true;
  gStubGachi.petDex = 1;

  // One pack: no Pack row.
  gStubPackCount = 1;
  stubSetPack(0, "SHAPES", 2, 6);
  PpMenuState st = openGachi();
  CHECK(enter(st, "Settings"));
  ppMenuBuildView(st, m, PP_MENU_MAX_VISIBLE, v);
  CHECK(v.totalRows == 3 && same(v.rows[1].label, "Enabled") && same(v.rows[2].label, "Reset game"));
  drawMenuScene(w, h, st, name("menu_gachi_settings_one_pack").c_str());

  // Two packs: the Pack row shows the active pack's name.
  gStubPackCount = 2;
  stubSetPack(1, "TRIO", 0, 3);
  st = openGachi();
  CHECK(enter(st, "Settings"));
  ppMenuBuildView(st, m, PP_MENU_MAX_VISIBLE, v);
  CHECK(v.totalRows == 4);
  CHECK(same(v.rows[2].label, "Pack") && same(v.rows[2].value, "SHAPES"));
  CHECK(same(v.rows[3].label, "Reset game"));
  drawMenuScene(w, h, st, name("menu_gachi_settings_two_packs").c_str());

  // The pack list: the active pack is the active row; the others report their index.
  CHECK(enter(st, "Pack"));
  ppMenuBuildView(st, m, PP_MENU_MAX_VISIBLE, v);
  CHECK(same(v.title, "PACK") && v.totalRows == 3);
  CHECK(same(v.rows[1].label, "SHAPES 2/6") && v.rows[1].active && v.rows[1].selected);
  CHECK(same(v.rows[2].label, "TRIO 0/3") && !v.rows[2].active);
  drawMenuScene(w, h, st, name("menu_pack_list").c_str());
  PpMenuState other = st;
  ppMenuInput(other, m, PP_MENU_IN_NEXT, 1000);
  PpMenuResult r = ppMenuInput(other, m, PP_MENU_IN_SELECT, 1000);
  CHECK(r.outcome == PP_MENU_OUT_ACTION && r.id == PP_MENU_LIST_PACKS && r.arg == 1);
  // The active pack's row is the same as Back.
  r = ppMenuInput(st, m, PP_MENU_IN_SELECT, 1000);
  CHECK(r.outcome == PP_MENU_OUT_REDRAW && st.depth == 2);

  // The reset confirm names the pack.
  st = openGachi();
  CHECK(enter(st, "Settings"));
  CHECK(enter(st, "Reset game"));
  ppMenuBuildView(st, m, PP_MENU_MAX_VISIBLE, v);
  CHECK(same(v.rows[2].label, "Yes, wipe") && same(v.rows[2].value, "SHAPES"));
  drawMenuScene(w, h, st, name("menu_reset_names_pack").c_str());

  // A build with no pack: the PokeGachi row says so.
  gStubGachiAvailable = false;
  gStubGachiEnabled = false;
  PpMenuState top;
  ppMenuOpen(top, m, 1000);
  CHECK(toRow(top, "PokeGachi"));
  ppMenuBuildView(top, m, PP_MENU_MAX_VISIBLE, v);
  CHECK(same(v.rows[4].label, "PokeGachi") && same(v.rows[4].value, "no pack"));
  drawMenuScene(w, h, top, name("menu_top_no_pack").c_str());
  gStubGachiAvailable = true;
  gStubGachiEnabled = true;

  // The longest pack row: a 10 character name at 255/255.
  gStubPackCount = 2;
  stubSetPack(0, "ABCDEFGHIJ", 255, 255);
  stubSetPack(1, "WWWWWWWWWW", 255, 255);
  st = openGachi();
  CHECK(enter(st, "Settings"));
  CHECK(enter(st, "Pack"));
  ppMenuBuildView(st, m, PP_MENU_MAX_VISIBLE, v);
  CHECK(same(v.rows[1].label, "ABCDEFGHIJ 255/255") && same(v.rows[2].label, "WWWWWWWWWW 255/255"));
  drawMenuScene(w, h, st, name("menu_pack_list_long").c_str());
  gStubPackCount = 1;
  stubSetPack(0, "SHAPES", 2, 6);

  // The longest creature row: a 10 character name with the shiny mark.
  ppGachiSetActivePack(&gLongNamePack);
  ppGachiInit(gStubGachi, 5);
  for (uint8_t id = 1; id <= gLongNamePack.creatureCount; ++id) {
    ppGachiDexMark(gStubGachi, id, true);
  }
  st = openGachi();
  CHECK(enter(st, "Pokedex"));
  CHECK(enter(st, "Species"));
  ppMenuBuildView(st, m, PP_MENU_MAX_VISIBLE, v);
  CHECK(same(v.rows[1].label, "ABCDEFGHI1 *"));
  drawMenuScene(w, h, st, name("menu_species_long").c_str());

  // The limit pack: Back plus 255 rows, the cursor on the last row, which was never raised.
  ppGachiSetActivePack(&gLimitPack);
  ppGachiInit(gStubGachi, 5);
  st = openGachi();
  CHECK(enter(st, "Pokedex"));
  CHECK(enter(st, "Species"));
  for (int i = 0; i < 254; ++i) {
    ppMenuInput(st, m, PP_MENU_IN_NEXT, 1000);
  }
  ppMenuBuildView(st, m, PP_MENU_MAX_VISIBLE, v);
  CHECK(v.totalRows == 256 && st.cursor[st.depth] == 255);
  CHECK(v.firstRow + v.rowCount == 256);
  CHECK(v.rows[v.rowCount - 1].selected && same(v.rows[v.rowCount - 1].label, "???"));
  drawMenuScene(w, h, st, name("menu_species_limit_end").c_str());
  ppGachiSetActivePack(gStandinPack);
}

void renderMenus(int16_t w, int16_t h, const char* suffix) {
  auto name = [&](const char* base) { return std::string(base) + suffix; };
  const PpMenu& m = ppSettingsMenu();
  PpMenuView v{};   // zeroed: rows past rowCount read as null, which same() refuses

  // The settings menu with the game off, then on.
  gStubGachiEnabled = false;
  PpMenuState top;
  ppMenuOpen(top, m, 1000);
  toRow(top, "PokeGachi");
  drawMenuScene(w, h, top, name("menu_top_off").c_str());
  gStubGachiEnabled = true;
  drawMenuScene(w, h, top, name("menu_top_on").c_str());

  ppGachiInit(gStubGachi, 5);
  gStubGachi.hasPet = true;
  gStubGachi.petDex = 4;
  gStubGachi.berries = 3;
  gStubGachi.opponentCount = 1;
  ppGachiDexMark(gStubGachi, 1, false);
  ppGachiDexMark(gStubGachi, 2, true);
  ppGachiDexMark(gStubGachi, 4, false);
  gStubGachi.sanctuaryCount = 3;
  gStubGachi.sanctuary[0] = {1, false, 3};     // oldest
  gStubGachi.sanctuary[1] = {4, true, 12};
  gStubGachi.sanctuary[2] = {5, false, 40};    // newest

  PpMenuState st = openGachi();
  drawMenuScene(w, h, st, name("menu_gachi").c_str());
  gStubGachi.nutrition = gStubGachi.happiness = gStubGachi.experience = 5;
  st = openGachi();
  drawMenuScene(w, h, st, name("menu_gachi_ready").c_str());
  gStubGachi.nutrition = gStubGachi.happiness = gStubGachi.experience = 2;

  // Pokedex: Species and Sanctuary.
  st = openGachi();
  CHECK(enter(st, "Pokedex"));
  ppMenuBuildView(st, m, PP_MENU_MAX_VISIBLE, v);
  CHECK(same(v.title, "POKEDEX") && v.totalRows == 3);
  CHECK(same(v.rows[1].label, "Species") && same(v.rows[1].value, "3/6"));
  CHECK(same(v.rows[2].label, "Sanctuary") && same(v.rows[2].value, "3"));
  drawMenuScene(w, h, st, name("menu_pokedex").c_str());

  // Species: every visible row has its own text.
  CHECK(enter(st, "Species"));
  ppMenuBuildView(st, m, PP_MENU_MAX_VISIBLE, v);
  CHECK(same(v.title, "SPECIES"));
  CHECK(v.totalRows == 1 + ppGachiActivePack().creatureCount);
  CHECK(same(v.rows[1].label, "DOT"));
  CHECK(same(v.rows[2].label, "BLOB *"));
  CHECK(same(v.rows[3].label, "???"));
  CHECK(same(v.rows[4].label, "PIP"));
  for (uint8_t i = 1; i < v.rowCount; ++i) {
    for (uint8_t j = static_cast<uint8_t>(i + 1); j < v.rowCount; ++j) {
      if (!same(v.rows[i].label, "???") || !same(v.rows[j].label, "???")) {
        CHECK(!same(v.rows[i].label, v.rows[j].label));
        CHECK(v.rows[i].label != v.rows[j].label);  // never the same storage
      }
    }
  }
  drawMenuScene(w, h, st, name("menu_species").c_str());
  nextTo(st, 6);
  ppGachiDexMark(gStubGachi, 4, false);   // the scrolled end shows text too
  ppGachiDexMark(gStubGachi, 5, false);
  ppGachiDexMark(gStubGachi, 6, true);
  drawMenuScene(w, h, st, name("menu_species_end").c_str());

  // Sanctuary, newest first.
  st = openGachi();
  CHECK(enter(st, "Pokedex"));
  CHECK(enter(st, "Sanctuary"));
  ppMenuBuildView(st, m, PP_MENU_MAX_VISIBLE, v);
  CHECK(v.rowCount == 4);
  CHECK(std::string(v.rows[1].label).find(" 40W") != std::string::npos);
  CHECK(std::string(v.rows[2].label).find(" 12W *") != std::string::npos);
  CHECK(std::string(v.rows[3].label).find(" 3W") != std::string::npos);
  drawMenuScene(w, h, st, name("menu_sanctuary").c_str());

  // PokeGachi settings and the reset confirm.
  st = openGachi();
  CHECK(enter(st, "Settings"));
  drawMenuScene(w, h, st, name("menu_gachi_settings").c_str());
  CHECK(enter(st, "Reset game"));
  drawMenuScene(w, h, st, name("menu_reset").c_str());

  // On with no pet.
  ppGachiInit(gStubGachi, 5);
  st = openGachi();
  drawMenuScene(w, h, st, name("menu_gachi_nopet").c_str());

  renderPackMenus(w, h, suffix);
}

// The tall home layout with the battery icon and the safe margin drawn: a pet, no pet
// (disabled buttons), a full pantry with the longest top bar texts, the countdown with a
// low battery, and READY. Nothing may be drawn outside the safe area.
void renderTallHomes() {
  const int16_t w = 172;
  const int16_t h = 320;
  PpGachiTallLayout tall;
  CHECK(ppGachiTallHome(w, h, tall));
  struct Still {
    const char* name;
    PpGachiState st;
    PpGachiHomeLines lines;
    PpStageBase base;
  };
  std::vector<Still> stills;
  {
    Still s{"tall_home_pet_172x320", basePet(4, false), normalLines(), PP_STAGE_IDLE};
    s.st.nutrition = 4;
    s.st.happiness = 2;
    s.st.experience = 3;
    s.lines.battery = {true, 72, false};
    stills.push_back(s);
  }
  {
    Still s{"tall_home_nopet_172x320", PpGachiState(), normalLines(), PP_STAGE_EMPTY};
    ppGachiInit(s.st, 99);
    s.lines.topRight = "WAITING";
    s.lines.topRightColor = kColors.dim;
    s.lines.battery = {true, 45, true};
    stills.push_back(s);
  }
  {
    Still s{"tall_home_full_172x320", basePet(2, true), normalLines(), PP_STAGE_IDLE};
    s.st.nutrition = 10;
    s.st.happiness = 7;
    s.st.experience = 9;
    s.st.berries = PP_GACHI_BERRY_CAP;
    s.st.opponentCount = PP_GACHI_OPPONENT_CAP;
    s.lines.topLeft = "ABCDEFGHIJ 1/3";
    s.lines.topRight = "DISCONNECTED";
    s.lines.topRightColor = kBad;
    static char counts[40];
    ppGachiCountersText(counts, sizeof(counts), 999, 999, 999,
                        static_cast<int16_t>(tall.counterRow.w / ppGachiCharW(PP_GACHI_TALL_COUNTER_SIZE)));
    s.lines.bottom = counts;
    s.lines.battery = {true, 100, true};
    stills.push_back(s);
  }
  {
    Still s{"tall_home_countdown_172x320", basePet(4, false), normalLines(), PP_STAGE_ASLEEP};
    s.st.nutrition = 5;
    s.st.happiness = 1;
    s.st.experience = 0;
    s.lines.topRight = "DISCONNECTED";
    s.lines.topRightColor = kBad;
    s.lines.pantryOverride = "sleep in 59:59";
    s.lines.bottom = "BAG FULL";
    s.lines.bottomColor = kBad;
    s.lines.battery = {true, 5, false};
    stills.push_back(s);
  }
  {
    Still s{"tall_home_ready_172x320", basePet(2, false), normalLines(), PP_STAGE_IDLE};
    s.st.nutrition = 10;
    s.st.happiness = 10;
    s.st.experience = 10;
    s.lines.battery = {true, 30, false};
    stills.push_back(s);
  }
  for (const Still& s : stills) {
    Canvas c(w, h);
    homeWithStage(c, w, h, s.st, s.lines, s.base);
    int off = outsideSafe(c, kColors.bg);
    if (off != 0) {
      std::printf("%s: %d pixel(s) outside the safe area\n", s.name, off);
    }
    CHECK(off == 0);
    drawSafeMargin(c);
    save(c, s.name);
  }
}

// The care 99 pack: the track bars of a creature that needs 99 points per track must stay on the
// screen and still tell empty, part and full apart.
void renderCare99(int16_t w, int16_t h, const char* suffix) {
  PpGachiState empty = basePet(1, false);
  Canvas a(w, h);
  homeWithStage(a, w, h, empty, normalLines(), PP_STAGE_IDLE);
  save(a, (std::string("home_care99_empty") + suffix).c_str());
  PpGachiState part = basePet(1, false);
  part.nutrition = 50;
  part.happiness = 98;
  part.experience = 99;
  Canvas b(w, h);
  homeWithStage(b, w, h, part, normalLines(), PP_STAGE_IDLE);
  save(b, (std::string("home_care99_part") + suffix).c_str());
}

// The plain text home screen (PokeGachi off), the reset bar and the switching screen.
void renderStatus() {
  const int16_t w = 240;
  const int16_t h = 240;
  const char* names[] = {"ABCD", "ABCDEFG", "ABCDEFGHIJ"};
  for (const char* n : names) {
    Canvas c(w, h);
    ppStatusDrawFrame(c, w, h, "PGP+ CLONE  1/3", n, kColors);
    save(c, ("status_frame_" + std::to_string(std::strlen(n))).c_str());
  }
  const char* linkNames[] = {"waiting", "connected", "disconnected"};
  for (int link = 0; link < 3; ++link) {
    for (int cd = 0; cd < 2; ++cd) {
      Canvas c(w, h);
      ppStatusDrawFrame(c, w, h, "PGP+ CLONE  1/3", "ABCDEFG", kColors);
      const char* ev = link == 1 ? "CAUGHT" : (link == 2 ? "POKEMON FULL" : "");
      uint16_t evColor = link == 1 ? kGood : (link == 2 ? kBad : kColors.dim);
      ppStatusDrawLines(c, w, h, link, cd == 1, 125, 12, 3, 457, ev, evColor, kColors);
      save(c, (std::string("status_lines_") + linkNames[link] + (cd == 1 ? "_countdown" : "")).c_str());
    }
  }
  const uint32_t helds[] = {0, 2500, 5000};
  for (uint32_t held : helds) {
    Canvas c(w, h);
    ppStatusDrawFrame(c, w, h, "PGP+ CLONE  1/3", "ABCDEFG", kColors);
    ppStatusDrawLines(c, w, h, 1, false, 0, 12, 3, 457, "", kColors.dim, kColors);
    ppStatusDrawResetHold(c, w, h, ppStatusLinesTop(w, h), ppStatusLinesHeight(w, h), held, 5000, true, kColors);
    save(c, ("status_reset_" + std::to_string(held)).c_str());
  }
  for (const char* n : {"ABCD", "ABCDEFGHIJ"}) {
    Canvas c(w, h);
    ppStatusDrawSwitching(c, w, h, n, kColors);
    save(c, ("status_switching_" + std::to_string(std::strlen(n))).c_str());
  }
}

// ---------------------------------------------------------------- the 1.47 set

// Every 1.47 screen at 172x320 through the real drawing code, with the safe margin
// drawn and checked: t147_*.ppm and gif_t147_*/. Drawn with the pack main was given
// for it (render.sh's fourth argument, else the preview's pack), so the critters
// pack can be looked at while the rest of the preview keeps the stand-in.
constexpr int16_t kTw = 172;
constexpr int16_t kTh = 320;

PpGachiHomeLines tallLines(const char* link, uint16_t linkColor, const PpBatteryView& battery) {
  PpGachiHomeLines l = normalLines();
  l.topRight = link;
  l.topRightColor = linkColor;
  l.battery = battery;
  return l;
}

const PpBatteryView kBattery = {true, 80, false};

// A pet whose three tracks show these pip counts (0..5) for its stage's need.
PpGachiState petWithPips(PpCreatureId dex, uint8_t food, uint8_t joy, uint8_t xp) {
  PpGachiState st = basePet(dex, false);
  uint8_t need = ppGachiNeed(st, ppGachiActivePack());
  auto valueFor = [need](uint8_t pips) {
    for (uint16_t v = 0; v <= need; ++v) {
      if (ppGachiTrackPips(static_cast<uint8_t>(v), need) == pips) {
        return static_cast<uint8_t>(v);
      }
    }
    return static_cast<uint8_t>(0);
  };
  st.nutrition = valueFor(food);
  st.happiness = valueFor(joy);
  st.experience = valueFor(xp);
  CHECK(ppGachiTrackPips(st.nutrition, need) == food);
  CHECK(ppGachiTrackPips(st.happiness, need) == joy);
  CHECK(ppGachiTrackPips(st.experience, need) == xp);
  return st;
}

void tallHome(const char* name, const PpGachiState& st, const PpGachiHomeLines& lines, PpStageBase base) {
  Canvas c(kTw, kTh);
  homeWithStage(c, kTw, kTh, st, lines, base);
  saveTall(c, name);
}

// The tall home with the pet waiting by a signpost (a lasting condition).
void tallHomeSign(const char* name, const PpGachiState& st, const PpGachiHomeLines& lines, PpStageSign sign) {
  Canvas c(kTw, kTh);
  ppGachiDrawHome(c, kTw, kTh, st, lines, kColors);
  PpStage sg;
  ppStageInit(sg, 1000);
  ppStageSetSign(sg, sign);
  ppStageSetBase(sg, PP_STAGE_SIGN, 1000);
  PpStagePose pose;
  ppStagePose(sg, timingsFor(st.petDex, st.petShiny), 1000, pose);
  CHECK(pose.sign == sign);
  drawStage(c, kTw, kTh, pose, st.petDex, st.petShiny, 0);
  saveTall(c, name);
}

// Slice 2: the lasting states. Each is a state, drawn as it stays on screen.
void renderT147States(PpCreatureId dexA, PpCreatureId dexDark) {
  for (uint8_t i = 0; i < 2; ++i) {
    PpCreatureId dex = i == 0 ? dexA : dexDark;
    const char* tag = i == 0 ? "" : "_dark";
    char name[64];
    PpGachiState st = petWithPips(dex, 4, 2, 3);
    st.berries = 3;
    st.opponentCount = 1;
    // 8: no phone. Night, asleep, the countdown as the red row.
    PpGachiHomeLines l = tallLines("NO PHONE", kBad, kBattery);
    l.bottom = "OFF IN 4:59";
    l.bottomColor = kBad;
    l.bottomIsCondition = true;
    std::snprintf(name, sizeof(name), "t147_s2_no_phone%s", tag);
    tallHome(name, st, l, PP_STAGE_ASLEEP);
    // 9b and 9c: waiting by the sign, the condition as the red row.
    l = tallLines("CONNECTED", kGood, kBattery);
    l.bottom = "BOX FULL";
    l.bottomColor = kBad;
    l.bottomIsCondition = true;
    std::snprintf(name, sizeof(name), "t147_s2_box_full%s", tag);
    tallHomeSign(name, st, l, PP_SIGN_BOX_FULL);
    l.bottom = "NO BALLS";
    std::snprintf(name, sizeof(name), "t147_s2_no_balls%s", tag);
    tallHomeSign(name, st, l, PP_SIGN_NO_BALLS);
    l.bottom = "BAG FULL?";
    std::snprintf(name, sizeof(name), "t147_s2_bag_full%s", tag);
    tallHomeSign(name, st, l, PP_SIGN_BAG_FULL);
  }
  // 10a and 10b: low battery, charging.
  PpGachiState st = petWithPips(dexA, 4, 2, 3);
  st.berries = 3;
  st.opponentCount = 1;
  tallHome("t147_s2_low_battery", st, tallLines("CONNECTED", kGood, {true, 20, false}), PP_STAGE_IDLE);
  tallHome("t147_s2_empty_battery", st, tallLines("CONNECTED", kGood, {true, 4, false}), PP_STAGE_IDLE);
  tallHome("t147_s2_charging", st, tallLines("CONNECTED", kGood, {true, 70, true}), PP_STAGE_IDLE);
}

// The tall home with a stage the caller has set up, posed at `now`.
void tallHomeStage(const char* name, const PpGachiState& st, const PpGachiHomeLines& lines, PpStage& sg, uint32_t now) {
  Canvas c(kTw, kTh);
  ppGachiDrawHome(c, kTw, kTh, st, lines, kColors);
  PpStagePose pose;
  ppStagePose(sg, timingsFor(st.petDex, st.petShiny), now, pose);
  drawStage(c, kTw, kTh, pose, st.petDex, st.petShiny, 0);
  saveTall(c, name);
}

// Slice 3: the event marks, frame by frame (80 ms steps), and the rare reactions.
void renderT147Marks(PpCreatureId dexA, PpCreatureId dexDark) {
  const uint32_t t0 = 1000;
  PpGachiHomeLines l = tallLines("CONNECTED", kGood, kBattery);
  l.bottom = "caught 12 fled 3 spun 8";
  for (uint8_t i = 0; i < 2; ++i) {
    PpCreatureId dex = i == 0 ? dexA : dexDark;
    const char* tag = i == 0 ? "" : "_dark";
    char name[64];
    PpGachiState st = petWithPips(dex, 4, 2, 3);
    st.berries = 3;
    st.opponentCount = 1;
    // The worst case on the board: all three kinds live after a burst, the ball at x3.
    PpStage sg;
    ppStageInit(sg, t0);
    ppStageSetBase(sg, PP_STAGE_IDLE, t0);
    ppStageMark(sg, PP_MARK_CATCH, t0);
    ppStageMark(sg, PP_MARK_CATCH, t0 + 300);
    ppStageMark(sg, PP_MARK_CATCH, t0 + 600);
    ppStageMark(sg, PP_MARK_SPIN, t0 + 400);
    ppStageMark(sg, PP_MARK_FLEE, t0 + 820);
    std::snprintf(name, sizeof(name), "t147_s3_all_marks%s", tag);
    tallHomeStage(name, st, l, sg, t0 + 900);
    // The same marks by the sign.
    PpGachiHomeLines ls = tallLines("CONNECTED", kGood, kBattery);
    ls.bottom = "BOX FULL";
    ls.bottomColor = kBad;
    ls.bottomIsCondition = true;
    ppStageInit(sg, t0);
    ppStageSetSign(sg, PP_SIGN_BOX_FULL);
    ppStageSetBase(sg, PP_STAGE_SIGN, t0);
    ppStageMark(sg, PP_MARK_CATCH, t0);
    ppStageMark(sg, PP_MARK_CATCH, t0 + 300);
    ppStageMark(sg, PP_MARK_SPIN, t0 + 400);
    std::snprintf(name, sizeof(name), "t147_s3_marks_by_sign%s", tag);
    tallHomeStage(name, st, ls, sg, t0 + 900);
    // HAPPY: hearts.
    ppStageInit(sg, t0);
    ppStageSetBase(sg, PP_STAGE_IDLE, t0);
    ppStageReact(sg, PP_REACT_HAPPY, t0);
    std::snprintf(name, sizeof(name), "t147_s3_happy%s", tag);
    tallHomeStage(name, st, l, sg, t0 + 400);
    // ALERT: the "!" bubble.
    ppStageInit(sg, t0);
    ppStageSetBase(sg, PP_STAGE_IDLE, t0);
    ppStageReact(sg, PP_REACT_BUBBLE, t0);
    std::snprintf(name, sizeof(name), "t147_s3_alert%s", tag);
    tallHomeStage(name, st, l, sg, t0 + 600);
  }
  PpGachiState st = petWithPips(dexA, 4, 2, 3);
  st.berries = 3;
  st.opponentCount = 1;
  char name[64];
  struct Kind { PpMarkKind kind; const char* word; uint8_t frames; };
  const Kind kinds[] = {
    {PP_MARK_CATCH, "catch", 4}, {PP_MARK_FLEE, "flee", 4}, {PP_MARK_SPIN, "spin", 4},
    {PP_MARK_SPIN_DOWN, "spin_down", 3}, {PP_MARK_SPIN_HOLLOW, "hollow", 2},
  };
  for (const Kind& k : kinds) {
    for (uint8_t f = 0; f < k.frames; ++f) {
      PpStage sg;
      ppStageInit(sg, t0);
      ppStageSetBase(sg, PP_STAGE_IDLE, t0);
      ppStageMark(sg, k.kind, t0);
      PpGachiState s2 = st;
      PpGachiHomeLines l2 = l;
      if (k.kind == PP_MARK_SPIN_HOLLOW) {
        s2.berries = PP_GACHI_BERRY_CAP;
        l2.feedFlash = f == 0;
      }
      std::snprintf(name, sizeof(name), "t147_s3_%s_f%u", k.word, static_cast<unsigned>(f));
      // The puff's full cloud lingers: its last two frames come later.
      static const uint16_t kFleeAt[4] = {0, 80, 720, 800};
      uint32_t when = k.kind == PP_MARK_FLEE ? kFleeAt[f] : f * PP_MARK_FRAME_MS;
      tallHomeStage(name, s2, l2, sg, t0 + when + 10);
    }
  }
  // Hearts frame by frame.
  for (uint8_t f = 0; f < 4; ++f) {
    static const uint16_t kAt[4] = {0, 160, 320, 900};
    PpStage sg;
    ppStageInit(sg, t0);
    ppStageSetBase(sg, PP_STAGE_IDLE, t0);
    ppStageReact(sg, PP_REACT_HAPPY, t0);
    std::snprintf(name, sizeof(name), "t147_s3_hearts_f%u", static_cast<unsigned>(f));
    // HAPPY lasts 1500 ms; the hearts run on 1200 ms of it.
    tallHomeStage(name, st, l, sg, t0 + kAt[f] * 1500 / 1200 + 10);
  }
  // Asleep: the Z glyphs, one step every 0.6 s.
  PpGachiHomeLines ln = tallLines("NO PHONE", kBad, kBattery);
  ln.bottom = "OFF IN 4:59";
  ln.bottomColor = kBad;
  ln.bottomIsCondition = true;
  for (uint8_t f = 0; f < 4; ++f) {
    PpStage sg;
    ppStageInit(sg, t0);
    ppStageSetBase(sg, PP_STAGE_ASLEEP, t0);
    std::snprintf(name, sizeof(name), "t147_s3_z_f%u", static_cast<unsigned>(f));
    tallHomeStage(name, st, ln, sg, t0 + f * 600 + 10);
  }
  // A run of catches 12 s apart: the third pops in with x3.
  {
    PpStage sg;
    ppStageInit(sg, t0);
    ppStageSetBase(sg, PP_STAGE_IDLE, t0);
    ppStageMark(sg, PP_MARK_CATCH, t0);
    ppStageMark(sg, PP_MARK_CATCH, t0 + 12000);
    ppStageMark(sg, PP_MARK_CATCH, t0 + 24000);
    tallHomeStage("t147_s3_catch_run_x3", st, l, sg, t0 + 24000 + 400);
  }
  // A spin: the disk in the upper corner, and the berry on its way down from it. Beside
  // it a catch streak of 37.
  for (uint8_t f = 0; f < 3; ++f) {
    PpStage sg;
    ppStageInit(sg, t0);
    ppStageSetBase(sg, PP_STAGE_IDLE, t0);
    ppStageMarkCount(sg, PP_MARK_CATCH, 37, t0);
    ppStageMark(sg, PP_MARK_DISK, t0 + 400);
    static const uint32_t kBerryAt[3] = {1400, 1240, 1100};   // the berry at frame 0, 1, 3
    ppStageMark(sg, PP_MARK_SPIN, t0 + kBerryAt[f]);
    char name[40];
    std::snprintf(name, sizeof(name), "t147_s3_disk_f%u", static_cast<unsigned>(f));
    tallHomeStage(name, st, l, sg, t0 + 1420);
  }
  // Animations off: the marks are still pictures.
  PpStage sg;
  ppStageInit(sg, t0);
  ppStageSetBase(sg, PP_STAGE_IDLE, t0);
  ppStageSetAnimations(sg, false);
  ppStageMark(sg, PP_MARK_CATCH, t0);
  ppStageMark(sg, PP_MARK_FLEE, t0);
  ppStageMark(sg, PP_MARK_SPIN, t0);
  tallHomeStage("t147_s3_anims_off", st, l, sg, t0 + 10);
}

void renderT147Homes(PpCreatureId dexA, PpCreatureId dexShiny, PpCreatureId dexFinal) {
  {
    PpGachiState st = petWithPips(dexA, 2, 1, 3);
    tallHome("t147_home_waiting", st, tallLines("WAITING", kColors.dim, kBattery), PP_STAGE_IDLE);
    tallHome("t147_home_connected", st, tallLines("CONNECTED", kGood, kBattery), PP_STAGE_IDLE);
    PpGachiHomeLines l = tallLines("DISCONNECTED", kBad, kBattery);
    l.pantryOverride = "sleep in 04:32";
    tallHome("t147_home_disconnected_countdown", st, l, PP_STAGE_ASLEEP);
    l.pantryOverride = nullptr;
    l.bottom = "POKEMON FULL";
    l.bottomColor = kBad;
    l.bottomIsCondition = true;
    tallHome("t147_home_warning", st, l, PP_STAGE_ASLEEP);
  }
  {
    // Frame v3 focus: B moves it from the stage to FEED, then FIGHT.
    PpGachiState st = petWithPips(dexA, 4, 2, 3);
    st.berries = 3;
    st.opponentCount = 1;
    PpGachiHomeLines l = tallLines("CONNECTED", kGood, kBattery);
    tallHome("t147_v3_focus_play", st, l, PP_STAGE_IDLE);
    l.focus = PP_HOME_FEED;
    tallHome("t147_v3_focus_feed", st, l, PP_STAGE_IDLE);
    l.focus = PP_HOME_FIGHT;
    tallHome("t147_v3_focus_fight", st, l, PP_STAGE_IDLE);
    // Board 3: a full pantry, FEED still live.
    st.berries = PP_GACHI_BERRY_CAP;
    l.focus = PP_HOME_STAGE;
    tallHome("t147_v3_pantry_full", st, l, PP_STAGE_IDLE);
    // Board 4: nothing banked, FEED and FIGHT are flat tiles.
    st.berries = 0;
    st.opponentCount = 0;
    tallHome("t147_v3_empty", st, l, PP_STAGE_IDLE);
  }
  {
    // Boards 5 and 6: ready. FEED is a flat FULL tile; FIGHT stays live.
    PpGachiState st = petWithPips(dexA, 5, 5, 5);
    st.berries = 3;
    st.opponentCount = 1;
    PpGachiHomeLines l = tallLines("CONNECTED", kGood, kBattery);
    tallHome("t147_v3_ready_evolve", st, l, PP_STAGE_IDLE);
    l.focus = PP_HOME_FIGHT;
    tallHome("t147_v3_ready_focus_fight", st, l, PP_STAGE_IDLE);
    PpGachiState fin = basePet(dexFinal, false);
    uint8_t need = ppGachiNeed(fin, ppGachiActivePack());
    fin.nutrition = need;
    fin.happiness = need;
    fin.experience = need;
    fin.berries = 3;
    fin.opponentCount = 1;
    l.focus = PP_HOME_STAGE;
    tallHome("t147_v3_ready_retire", fin, l, PP_STAGE_IDLE);
  }
  {
    PpGachiState st;
    ppGachiInit(st, 99);
    tallHome("t147_home_nopet_first", st, tallLines("CONNECTED", kGood, kBattery), PP_STAGE_EMPTY);
    ppGachiDexMark(st, dexA, false);
    tallHome("t147_home_nopet_next", st, tallLines("CONNECTED", kGood, kBattery), PP_STAGE_EMPTY);
  }
  {
    PpGachiState st = petWithPips(dexA, 4, 3, 2);
    st.berries = PP_GACHI_BERRY_CAP;
    st.opponentCount = PP_GACHI_OPPONENT_CAP;
    tallHome("t147_home_full", st, tallLines("CONNECTED", kGood, kBattery), PP_STAGE_IDLE);
  }
  // Every track level: 0, 1, 2 pips, then 3, 4, 5.
  tallHome("t147_home_tracks_012", petWithPips(dexA, 0, 1, 2), tallLines("CONNECTED", kGood, kBattery), PP_STAGE_IDLE);
  tallHome("t147_home_tracks_345", petWithPips(dexA, 3, 4, 5), tallLines("CONNECTED", kGood, kBattery), PP_STAGE_IDLE);
  tallHome("t147_home_ready", petWithPips(dexA, 5, 5, 5), tallLines("CONNECTED", kGood, kBattery), PP_STAGE_IDLE);
  {
    PpGachiState st = basePet(dexShiny, true);
    st.nutrition = 1;
    tallHome("t147_home_shiny", st, tallLines("CONNECTED", kGood, kBattery), PP_STAGE_IDLE);
  }
  {
    // The longest name in the pack at its final stage.
    PpGachiState st = basePet(dexFinal, true);
    tallHome("t147_home_final_shiny", st, tallLines("CONNECTED", kGood, kBattery), PP_STAGE_IDLE);
  }
  {
    PpGachiState st = petWithPips(dexA, 2, 2, 2);
    tallHome("t147_home_battery_10", st, tallLines("CONNECTED", kGood, {true, 10, false}), PP_STAGE_IDLE);
    tallHome("t147_home_battery_5", st, tallLines("CONNECTED", kGood, {true, 5, false}), PP_STAGE_IDLE);
    tallHome("t147_home_charging", st, tallLines("CONNECTED", kGood, {true, 60, true}), PP_STAGE_IDLE);
  }
  {
    // The reset bar over the home's lines band.
    PpGachiState st = petWithPips(dexA, 2, 1, 3);
    Canvas c(kTw, kTh);
    homeWithStage(c, kTw, kTh, st, tallLines("CONNECTED", kGood, kBattery), PP_STAGE_IDLE);
    int16_t top = ppGachiHomeLinesTop(kTw, kTh);
    ppStatusDrawResetHold(c, kTw, kTh, top, static_cast<int16_t>(kTh - top), 2500, 5000, true, kColors);
    saveTall(c, "t147_home_reset_2500");
  }
}

void renderT147Moments(PpCreatureId dexA, PpCreatureId dexB) {
  auto tall = [dexA](StageRun r) {
    r.w = kTw;
    r.h = kTh;
    r.safe = true;
    PpGachiState g = basePet(dexA, false);
    g.nutrition = r.game.nutrition;
    g.happiness = r.game.happiness;
    g.experience = r.game.experience;
    r.game = g;
    r.lines.battery = kBattery;
    return r;
  };
  recordStage("t147_home_idle", tall(petRun(PP_STAGE_IDLE)));
  recordStage("t147_react_happy", tall(reactionRun(PP_REACT_HAPPY, PP_STAGE_IDLE)));
  recordStage("t147_react_flop", tall(reactionRun(PP_REACT_FLOP, PP_STAGE_IDLE)));
  recordStage("t147_react_berry", tall(reactionRun(PP_REACT_BERRY, PP_STAGE_IDLE)));
  recordStage("t147_react_berry_full", tall(reactionRun(PP_REACT_BERRY_FULL, PP_STAGE_IDLE)));
  recordStage("t147_react_alert", tall(reactionRun(PP_REACT_ALERT, PP_STAGE_IDLE)));
  {
    StageRun r = reactionRun(PP_REACT_WAKE, PP_STAGE_ASLEEP);
    r.lines = normalLines();
    recordStage("t147_react_wake", tall(r));
  }
  {
    StageRun r = petRun(PP_STAGE_IDLE);
    r.lengthMs = PP_STAGE_PLAY_MS + 300;
    r.setup = [](PpStage& st, uint32_t now) {
      ppStageSetBase(st, PP_STAGE_IDLE, now);
      ppStageStartPlay(st, PP_SCENE_MEADOW, now);
    };
    recordStage("t147_play_meadow", tall(r));
  }
  {
    StageRun r = tall(petRun(PP_STAGE_IDLE));
    r.game = basePet(dexB, false);
    r.lines.battery = kBattery;
    r.oldDex = dexA;
    r.lengthMs = PP_STAGE_EVOLVE_MS + 300;
    r.setup = [](PpStage& st, uint32_t now) {
      ppStageSetBase(st, PP_STAGE_IDLE, now);
      ppStageStartEvolve(st, now);
    };
    recordStage("t147_evolve", r);
  }
}

// A tall card as the display draws it: the card around the stage, then the stage in
// `location` at its card pose `at` ms after the card showed.
void tallCard(const char* name, const PpGachiCard& card, uint8_t location = 0, uint32_t at = 600,
              PpCreatureId oldDex = 0) {
  Canvas c(kTw, kTh);
  ppGachiDrawTallCard(c, kTw, kTh, card, tallLines("CONNECTED", kGood, kBattery), kColors);
  if (card.tall.look == PP_CARD_LOOK_STAGE) {
    PpStage sg;
    ppStageInit(sg, 1000);
    ppStageSetBase(sg, card.dex != 0 ? PP_STAGE_IDLE : PP_STAGE_EMPTY, 1000);
    ppStageSetHomeLocation(sg, location);
    ppStageShowCard(sg, static_cast<PpStageCard>(card.tall.stageCard), 1000);
    PpStagePose pose;
    ppStagePose(sg, timingsFor(card.dex, card.shiny), 1000 + at, pose);
    drawStage(c, kTw, kTh, pose, card.dex, card.shiny, oldDex);
  }
  saveTall(c, name);
}

// A moment as the display draws it: its card under the stage, the stage `at` ms in.
void tallMoment(const char* name, const PpGachiCard& during, const std::function<void(PpStage&)>& start,
                PpCreatureId dex, PpCreatureId oldDex, uint32_t at) {
  Canvas c(kTw, kTh);
  ppGachiDrawTallCard(c, kTw, kTh, during, tallLines("CONNECTED", kGood, kBattery), kColors);
  PpStage sg;
  ppStageInit(sg, 1000);
  ppStageSetBase(sg, PP_STAGE_IDLE, 1000);
  ppStageSetHomeLocation(sg, 0);
  start(sg);
  PpStagePose pose;
  ppStagePose(sg, timingsFor(dex, false), 1000 + at, pose);
  drawStage(c, kTw, kTh, pose, dex, false, oldDex);
  saveTall(c, name);
}

PpGachiCard stageCard(PpCreatureId dex, PpStageCard pose) {
  PpGachiCard card = {};
  card.dex = dex;
  card.tall.look = PP_CARD_LOOK_STAGE;
  card.tall.stageCard = pose;
  card.tall.hint = "A:ok";
  return card;
}

// Slice 4: the cards, under the stage, as the display builds them.
void renderT147Cards(PpCreatureId dexA, PpCreatureId dexShiny, PpCreatureId dexFinal) {
  static char nameA[16];
  static char line[48];
  static char line2[48];
  ppGachiUpperName(dexA, nameA, sizeof(nameA));
  PpGachiCard card = stageCard(dexA, PP_SCARD_EAT);
  card.tall.caption = "EATING";
  card.tall.headline = "YUM!";
  card.tall.track = PP_CARD_TRACK_FOOD;
  card.tall.trackPips = 5;
  card.tall.trackNew = true;
  card.tall.detail1 = "2 BERRIES LEFT";
  tallCard("t147_s4_feed", card);
  card = stageCard(dexA, PP_SCARD_REFUSE);
  card.tall.caption = "NOT HUNGRY";
  card.tall.headline = "FULL";
  card.tall.track = PP_CARD_TRACK_FOOD;
  card.tall.trackPips = 5;
  card.tall.detail1 = "NO BERRY USED";
  card.tall.detail2 = "3 BERRIES LEFT";
  tallCard("t147_s4_feed_full", card);
  card = stageCard(dexA, PP_SCARD_STILL);
  card.tall.caption = "NOBODY TO FIGHT";
  card.tall.headline = "NO OPPONENT";
  card.tall.headlineSize = 2;
  card.tall.detail1 = "CATCH A POKEMON";
  card.tall.detail2 = "TO FIND ONE";
  tallCard("t147_s4_no_opponent", card);
  // Arrival: mid-walk, then in place; and a shiny one.
  card = stageCard(dexA, PP_SCARD_ARRIVE);
  card.tall.caption = "A NEW PET ARRIVES";
  card.tall.headline = nameA;
  card.tall.detail1 = "STAGE 1 OF 2";
  card.tall.detail2 = "YOUR NEW PET";
  tallCard("t147_s4_arrival_walk", card, 0, 400);
  tallCard("t147_s4_arrival", card, 0, 1500);
  {
    static char nameS[16];
    ppGachiUpperName(dexShiny, nameS, sizeof(nameS));
    PpGachiCard sc = stageCard(dexShiny, PP_SCARD_ARRIVE);
    sc.shiny = true;
    sc.tall.caption = "A NEW PET ARRIVES";
    sc.tall.headline = nameS;
    sc.tall.headlineSize = std::strlen(nameS) <= 8 ? 3 : 2;
    sc.tall.detail1 = "SHINY";
    sc.tall.detail1Color = 0xFD20;
    sc.tall.detail2 = "STAGE 1 OF 3";
    tallCard("t147_s4_arrival_shiny", sc, PP_LOC_CAVE, 1500);
  }
  // Evolve: charge, silhouette, then the evolved card.
  {
    PpGachiCard during = stageCard(dexA, PP_SCARD_STILL);
    during.tall.caption = "SOMETHING IS HAPPENING";
    during.tall.headline = "EVOLVING";
    during.tall.headlineColor = 0xFD20;
    during.tall.hint = nullptr;
    auto evolve = [](PpStage& sg) { ppStageStartEvolve(sg, 1000); };
    PpCreature cr;
    PpCreatureId dexNew = (ppGachiCreature(dexA, cr) && cr.evolvesTo != 0) ? cr.evolvesTo : dexA;
    tallMoment("t147_s4_evolve_charge", during, evolve, dexNew, dexA, 900);
    tallMoment("t147_s4_evolve_silhouette_old", during, evolve, dexNew, dexA, 2200);
    tallMoment("t147_s4_evolve_silhouette_new", during, evolve, dexNew, dexA, 3500);
    static char nameN[16];
    ppGachiUpperName(dexNew, nameN, sizeof(nameN));
    std::snprintf(line, sizeof(line), "%s EVOLVED", nameA);
    card = stageCard(dexNew, PP_SCARD_EVOLVED);
    card.tall.caption = "IT EVOLVED";
    card.tall.headline = nameN;
    card.tall.headlineSize = std::strlen(nameN) <= 8 ? 3 : 2;
    card.tall.detail1 = line;
    card.tall.detail2 = "STAGE 2 OF 2";
    tallCard("t147_s4_evolved", card, PP_LOC_FOREST);
  }
  // Retire: the confirm, then the card with the pet walking off.
  {
    Canvas c(kTw, kTh);
    static char nameF[16];
    static char cap[48];
    ppGachiUpperName(dexFinal, nameF, sizeof(nameF));
    std::snprintf(cap, sizeof(cap), "%s IS READY", nameF);
    ppGachiDrawTallConfirm(c, kTw, kTh, cap, "RETIRE?", "RETIRE", "OFF TO THE SANCTUARY", 0,
                           tallLines("CONNECTED", kGood, kBattery), kColors);
    PpStage sg;
    ppStageInit(sg, 1000);
    ppStageSetBase(sg, PP_STAGE_IDLE, 1000);
    ppStageSetHomeLocation(sg, PP_LOC_POND);
    ppStageShowCard(sg, PP_SCARD_STILL, 1000);
    PpStagePose pose;
    ppStagePose(sg, timingsFor(dexFinal, false), 1600, pose);
    drawStage(c, kTw, kTh, pose, dexFinal, false, 0);
    saveTall(c, "t147_s4_retire_confirm");
    std::snprintf(line2, sizeof(line2), "%s - 3 WINS", nameF);
    PpGachiCard rc = stageCard(dexFinal, PP_SCARD_RETIRE);
    rc.tall.caption = "OFF TO THE SANCTUARY";
    rc.tall.headline = "GOODBYE";
    rc.tall.detail1 = line2;
    rc.tall.detail2 = "NOW IN THE SANCTUARY";
    tallCard("t147_s4_retire", rc, PP_LOC_POND, 1500, dexFinal);
  }
  // Battle won and lost: the black screen, the pet alone.
  {
    PpGachiCard fc = {};
    fc.dex = dexA;
    fc.tall.look = PP_CARD_LOOK_FIGHT;
    fc.tall.opponentDex = 9;
    fc.tall.myWins = 2;
    fc.tall.theirWins = 1;
    fc.tall.fightMark = 1;
    fc.tall.headline = "YOU WIN";
    fc.tall.headlineColor = 0x07E0;
    fc.tall.track = PP_CARD_TRACK_XP;
    fc.tall.trackPips = 4;
    fc.tall.trackNew = true;
    fc.tall.detail1 = "3 WINS SO FAR";
    fc.tall.hint = "A:ok";
    tallCard("t147_s4_battle_won", fc);
    static char opp[16];
    static char wait[48];
    ppGachiUpperName(9, opp, sizeof(opp));
    std::snprintf(wait, sizeof(wait), "%s IS STILL WAITING", opp);
    fc.tall.myWins = 1;
    fc.tall.theirWins = 2;
    fc.tall.fightMark = 2;
    fc.tall.headline = "YOU LOSE";
    fc.tall.headlineColor = 0xF986;
    fc.tall.track = PP_CARD_TRACK_NONE;
    fc.tall.detail1 = wait;
    fc.tall.detail2 = "NOTHING LOST";
    tallCard("t147_s4_battle_lost", fc);
  }
}

// Slice 4: the battle screens, the triangle of picks and a round's result.
void renderT147Battles(PpCreatureId dexA, PpCreatureId dexOpp) {
  auto draw = [dexA](const char* name, const PpGachiBattle& b, bool round) {
    Canvas c(kTw, kTh);
    ppGachiDrawTallBattle(c, kTw, kTh, b, round, dexA, false, tallLines("CONNECTED", kGood, kBattery), kColors);
    saveTall(c, name);
  };
  PpGachiBattle b;
  ppGachiBattleBegin(b, dexOpp);
  draw("t147_s4_battle_pick", b, false);
  b.cursor = 2;
  draw("t147_s4_battle_pick_grass", b, false);
  b.myWins = 1;
  b.myPick = PP_PICK_WATER;
  b.theirPick = PP_PICK_FIRE;
  b.lastRound = PP_ROUND_WIN;
  draw("t147_s4_battle_round_win", b, true);
  b.theirWins = 1;
  b.myPick = PP_PICK_FIRE;
  b.theirPick = PP_PICK_WATER;
  b.lastRound = PP_ROUND_LOSE;
  draw("t147_s4_battle_round_lose", b, true);
  b.myPick = PP_PICK_GRASS;
  b.theirPick = PP_PICK_GRASS;
  b.lastRound = PP_ROUND_TIE;
  draw("t147_s4_battle_round_tie", b, true);
}

// Slice 5: the ten places, by day (name pill up) and by night (asleep), and the play
// moving the pet to the beach.
void renderT147Locations(PpCreatureId dexA, PpCreatureId dexDark) {
  PpGachiState st = petWithPips(dexA, 4, 2, 3);
  st.berries = 3;
  st.opponentCount = 1;
  for (uint8_t loc = 0; loc < PP_LOC_COUNT; ++loc) {
    for (uint8_t night = 0; night < 2; ++night) {
      PpCreatureId dex = night == 0 ? dexA : dexDark;
      PpGachiState g = st;
      g.petDex = dex;
      g.location = loc;
      Canvas c(kTw, kTh);
      PpGachiHomeLines l = tallLines(night == 0 ? "CONNECTED" : "NO PHONE", night == 0 ? kGood : kColors.dim, kBattery);
      ppGachiDrawHome(c, kTw, kTh, g, l, kColors);
      PpStage sg;
      ppStageInit(sg, 1000);
      ppStageSetBase(sg, night == 0 ? PP_STAGE_IDLE : PP_STAGE_ASLEEP, 1000);
      ppStageSetHomeLocation(sg, loc);
      ppStageShowPill(sg, 1000);
      PpStagePose pose;
      ppStagePose(sg, timingsFor(dex, false), 1500, pose);
      CHECK(pose.night == (night == 1));
      CHECK(pose.pill == (night == 0));
      drawStage(c, kTw, kTh, pose, dex, false, 0);
      char name[64];
      std::snprintf(name, sizeof(name), "t147_s5_%s_%s", ppLocationName(loc), night == 0 ? "day" : "night");
      for (char* p = name; *p != '\0'; ++p) {
        if (*p >= 'A' && *p <= 'Z') {
          *p = static_cast<char>(*p - 'A' + 'a');
        }
      }
      saveTall(c, name);
    }
  }
  static char nameA[16];
  static char lives[48];
  ppGachiUpperName(dexA, nameA, sizeof(nameA));
  std::snprintf(lives, sizeof(lives), "%s LIVES HERE NOW", nameA);
  PpGachiCard card = stageCard(dexA, PP_SCARD_STILL);
  card.tall.caption = "OFF TO THE BEACH";
  card.tall.headline = "BEACH";
  card.tall.track = PP_CARD_TRACK_JOY;
  card.tall.trackPips = 2;
  card.tall.detail1 = lives;
  card.tall.hint = "A:skip";
  auto play = [](PpStage& sg) { ppStageStartPlayAt(sg, PP_LOC_BEACH, 1000); };
  tallMoment("t147_s5_play_intro", card, play, dexA, 0, 500);
  card.tall.caption = ppLocationChaseText(PP_LOC_BEACH);
  tallMoment("t147_s5_play_chase", card, play, dexA, 0, 2600);
  card.tall.trackPips = 3;
  card.tall.trackNew = true;
  card.tall.hint = "A:ok";
  tallCard("t147_s5_play_card", card, PP_LOC_BEACH);
  // JOY already full: the trip all the same, no new pip.
  card.tall.trackPips = 5;
  card.tall.trackNew = false;
  card.tall.detail2 = "JOY IS ALREADY FULL";
  tallCard("t147_s5_play_card_full", card, PP_LOC_BEACH);
}

void renderT147Menus(PpCreatureId dexA) {
  const PpMenu& dim = ppSettingsMenuFor(true);
  gStubGachiEnabled = true;
  gStubGachiAvailable = true;
  gStubPackCount = 2;
  stubSetPack(0, ppGachiActivePack().name, 3, ppGachiActivePack().creatureCount);
  stubSetPack(1, "SHAPES", 0, 6);
  ppGachiInit(gStubGachi, 5);
  gStubGachi.hasPet = true;
  gStubGachi.petDex = dexA;
  gStubGachi.berries = 3;
  gStubGachi.opponentCount = 1;
  ppGachiDexMark(gStubGachi, 1, false);
  ppGachiDexMark(gStubGachi, 2, true);
  ppGachiDexMark(gStubGachi, dexA, false);
  gStubGachi.sanctuaryCount = 3;
  gStubGachi.sanctuary[0] = {1, false, 3};
  gStubGachi.sanctuary[1] = {2, true, 12};
  gStubGachi.sanctuary[2] = {3, false, 140};

  PpMenuState top;
  ppMenuOpen(top, dim, 1000);
  CHECK(toRow(top, "Backlight", dim));
  drawMenuScene(kTw, kTh, top, "t147_menu_top_backlight", dim, true);

  PpMenuState st;
  ppMenuOpenAt(st, dim, ppMenuPagePokegachi(), 1000);
  drawMenuScene(kTw, kTh, st, "t147_menu_gachi", dim, true);
  gStubGachi.nutrition = gStubGachi.happiness = gStubGachi.experience = 10;
  ppMenuOpenAt(st, dim, ppMenuPagePokegachi(), 1000);
  drawMenuScene(kTw, kTh, st, "t147_menu_gachi_ready", dim, true);
  gStubGachi.nutrition = gStubGachi.happiness = gStubGachi.experience = 1;

  ppMenuOpenAt(st, dim, ppMenuPagePokegachi(), 1000);
  CHECK(enter(st, "Pokedex", dim));
  drawMenuScene(kTw, kTh, st, "t147_menu_pokedex", dim, true);
  CHECK(enter(st, "Species", dim));
  drawMenuScene(kTw, kTh, st, "t147_menu_species", dim, true);

  ppMenuOpenAt(st, dim, ppMenuPagePokegachi(), 1000);
  CHECK(enter(st, "Pokedex", dim));
  CHECK(enter(st, "Sanctuary", dim));
  drawMenuScene(kTw, kTh, st, "t147_menu_sanctuary", dim, true);

  ppMenuOpenAt(st, dim, ppMenuPagePokegachi(), 1000);
  CHECK(enter(st, "Settings", dim));
  drawMenuScene(kTw, kTh, st, "t147_menu_gachi_settings", dim, true);
  PpMenuState pack = st;
  CHECK(enter(pack, "Pack", dim));
  drawMenuScene(kTw, kTh, pack, "t147_menu_pack", dim, true);
  CHECK(enter(st, "Reset game", dim));
  drawMenuScene(kTw, kTh, st, "t147_menu_reset", dim, true);

  // The longest pack rows.
  stubSetPack(0, "ABCDEFGHIJ", 255, 255);
  stubSetPack(1, "WWWWWWWWWW", 255, 255);
  ppMenuOpenAt(st, dim, ppMenuPagePokegachi(), 1000);
  CHECK(enter(st, "Settings", dim));
  CHECK(enter(st, "Pack", dim));
  drawMenuScene(kTw, kTh, st, "t147_menu_pack_long", dim, true);

  ppGachiInit(gStubGachi, 5);
  ppMenuOpenAt(st, dim, ppMenuPagePokegachi(), 1000);
  drawMenuScene(kTw, kTh, st, "t147_menu_gachi_nopet", dim, true);
  gStubPackCount = 1;
  stubSetPack(0, "SHAPES", 2, 6);
}

void renderT147Status() {
  const int16_t w = kTw;
  const int16_t h = kTh;
  // State 18: the frame carries the header row, the link word in it.
  auto frame = [&](Canvas& c, int link, const PpBatteryView* battery) {
    const char* word = link == PP_STATUS_CONNECTED ? "CONNECTED" : (link == PP_STATUS_DISCONNECTED ? "NO PHONE" : "WAITING");
    uint16_t color = link == PP_STATUS_CONNECTED ? kGood : (link == PP_STATUS_DISCONNECTED ? kBad : kColors.fg);
    ppStatusDrawTallFrame(c, w, h, "TRAVIS 1/3", word, color, battery, kColors);
  };
  struct Still {
    const char* name;
    int link;
    bool countdown;
    uint32_t secs;
    uint16_t caught, fled, spun;
    const char* event;
    uint16_t eventColor;
    const char* condition;
  };
  const Still stills[] = {
      {"t147_status_waiting", PP_STATUS_WAITING, false, 0, 0, 0, 0, "", kColors.dim, nullptr},
      {"t147_status_connected", PP_STATUS_CONNECTED, false, 0, 12, 3, 8, "spun", 0x07FF, nullptr},
      {"t147_status_disconnected", PP_STATUS_DISCONNECTED, true, 299, 12, 3, 8, "", kColors.dim, nullptr},
      {"t147_status_caught", PP_STATUS_CONNECTED, false, 0, 120, 30, 457, "caught!", kGood, nullptr},
      {"t147_status_big_counts", PP_STATUS_CONNECTED, false, 0, 9999, 10000, 65535, "fled", kBad, nullptr},
      {"t147_status_bag_full", PP_STATUS_CONNECTED, false, 0, 12, 3, 8, "stop passed", kColors.dim, "BAG FULL?"},
      {"t147_status_box_full", PP_STATUS_CONNECTED, false, 0, 12, 3, 8, "POKEMON FULL", kBad, "BOX FULL"},
      {"t147_status_reset_pair", PP_STATUS_WAITING, false, 0, 0, 0, 0, "RESET - pair in GO", kBad, nullptr},
  };
  for (const Still& s : stills) {
    Canvas c(w, h);
    frame(c, s.link, &kBattery);
    ppStatusDrawLines(c, w, h, s.link, s.countdown, s.secs, s.caught, s.fled, s.spun, s.event, s.eventColor, kColors,
                      s.condition);
    saveTall(c, s.name);
  }
  {
    // The countdown redraws itself alone each second.
    Canvas c(w, h);
    frame(c, PP_STATUS_DISCONNECTED, &kBattery);
    ppStatusDrawLines(c, w, h, PP_STATUS_DISCONNECTED, true, 600, 12, 3, 8, "", kColors.dim, kColors);
    ppStatusDrawCountdown(c, w, h, 59, kColors);
    saveTall(c, "t147_status_countdown_redraw");
  }
  for (uint32_t held : {0u, 2500u, 5000u}) {
    Canvas c(w, h);
    frame(c, PP_STATUS_CONNECTED, &kBattery);
    ppStatusDrawLines(c, w, h, PP_STATUS_CONNECTED, false, 0, 12, 3, 8, "", kColors.dim, kColors);
    ppStatusDrawResetHold(c, w, h, ppStatusLinesTop(w, h), ppStatusLinesHeight(w, h), held, 5000, true, kColors);
    saveTall(c, "t147_status_reset_" + std::to_string(held));
  }
  for (const char* n : {"ABCD", "ABCDEFGHIJ"}) {
    Canvas c(w, h);
    ppStatusDrawSwitching(c, w, h, n, kColors);
    saveTall(c, "t147_status_switching_" + std::to_string(std::strlen(n)));
  }
  {
    Canvas c(w, h);
    ppStatusDrawBoot(c, w, h, "10.10.10", kColors);
    saveTall(c, "t147_boot");
  }
  const PpBatteryView low = {true, 10, false};
  const PpBatteryView charging = {true, 45, true};
  const char* const batteryNames[2] = {"t147_status_battery_10", "t147_status_charging"};
  const PpBatteryView* const batteries[2] = {&low, &charging};
  for (int i = 0; i < 2; ++i) {
    Canvas c(w, h);
    frame(c, PP_STATUS_CONNECTED, batteries[i]);
    ppStatusDrawLines(c, w, h, PP_STATUS_CONNECTED, false, 0, 12, 3, 8, "", kColors.dim, kColors);
    saveTall(c, batteryNames[i]);
  }
  {
    // No battery view: no icon.
    Canvas c(w, h);
    frame(c, PP_STATUS_CONNECTED, nullptr);
    ppStatusDrawLines(c, w, h, PP_STATUS_CONNECTED, false, 0, 12, 3, 8, "", kColors.dim, kColors);
    saveTall(c, "t147_status_no_battery");
  }
  // The band the display presents after a lines redraw holds every lines pixel.
  {
    Canvas a(w, h);
    frame(a, PP_STATUS_DISCONNECTED, &kBattery);
    Canvas b = a;
    ppStatusDrawLines(b, w, h, PP_STATUS_DISCONNECTED, true, 272, 999, 999, 999, "POKEMON FULL", kBad, kColors, "BOX FULL");
    int16_t top = ppStatusLinesTop(w, h);
    int16_t bottom = static_cast<int16_t>(top + ppStatusLinesHeight(w, h));
    int outside = 0;
    for (int16_t y = 0; y < h; ++y) {
      for (int16_t x = 0; x < w; ++x) {
        if ((y < top || y >= bottom) && a.at(x, y) != b.at(x, y)) {
          ++outside;
        }
      }
    }
    CHECK(outside == 0);
  }
}

// The creatures the 1.47 set shows: a first form with a later one, a shiny, and the
// final form with the longest name (shown at its final stage).
void renderT147() {
  const PpPack& pack = ppGachiActivePack();
  PpCreatureId dexA = 1;
  PpCreatureId dexB = pack.creatureCount >= 2 ? 2 : 1;
  // Creature 10 of the critters pack (SEEDBUD) has shiny art.
  PpCreatureId dexShiny = pack.creatureCount >= 10 ? 10 : (pack.creatureCount >= 2 ? 2 : 1);
  PpCreatureId dexFinal = 1;
  size_t longest = 0;
  for (uint8_t id = 1; id <= pack.creatureCount; ++id) {
    PpCreature sp;
    if (!ppGachiCreature(id, sp)) {
      continue;
    }
    size_t len = std::strlen(sp.name);
    if (sp.stage == sp.stages && len > longest) {
      longest = len;
      dexFinal = id;
    }
  }
  std::printf("1.47 set: pack %s, pet %u, evolves to %u, shiny %u, final %u\n", pack.name, dexA, dexB, dexShiny, dexFinal);
  renderT147Homes(dexA, dexShiny, dexFinal);
  renderT147States(dexA, dexShiny);
  renderT147Marks(dexA, dexShiny);
  renderT147Moments(dexA, dexB);
  renderT147Cards(dexA, dexShiny, dexFinal);
  renderT147Battles(dexA, pack.creatureCount >= 9 ? 9 : dexB);
  renderT147Locations(dexA, dexShiny);
  renderT147Menus(dexA);
  renderT147Status();
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2 || argc > 6) {
    std::printf("usage: preview <out dir> [pack file [care 99 pack file [255 creature pack file [1.47 set pack file]]]]\n");
    return 2;
  }
  gOut = argv[1];
  const char* packPath = argc > 2 ? argv[2] : "tests/packs/standin.pgpk";
  static PpPack standin;
  PpPackError openErr = ppPackOpen(testPackSource(0, packPath), standin);
  if (openErr != PP_PACK_OK) {
    std::printf("cannot open pack %s (error %d)\n", packPath, static_cast<int>(openErr));
    return 2;
  }
  ppGachiSetActivePack(&standin);
  gStandinPack = &standin;
  stubSetPack(0, "SHAPES", 2, 6);
  {
    // The pack stills need a 255 creature pack (tests/packs/limit.pgpk, or argv[4]) and a long name copy of the pack.
    const char* limitPath = argc > 4 ? argv[4] : "tests/packs/limit.pgpk";
    CHECK(openLongNamePack(packPath, gLongNamePack));
    PpPackError limitErr = ppPackOpen(testPackSource(3, limitPath), gLimitPack);
    CHECK(limitErr == PP_PACK_OK);
  }
  renderHomes(240, 240, "");
  renderCards(240, 240, "");
  renderBattles(240, 240, "");
  checkGachiValues();
  checkReset();
  renderMenus(240, 240, "");
  renderStatus();
  renderHomes(172, 320, "_172x320");
  renderCards(172, 320, "_172x320");
  renderBattles(172, 320, "_172x320");
  renderMenus(172, 320, "_172x320");
  checkTapGeometry();
  renderTallHomes();
  checkFrameDrawing();
  checkStagePush();
  checkOffsetGfx();
  renderStageStills();
  renderStageGifs();
  renderCardGifs();
  if (argc > 3) {
    static PpPack solo;
    PpPackError soloErr = ppPackOpen(testPackSource(1, argv[3]), solo);
    CHECK(soloErr == PP_PACK_OK);
    if (soloErr == PP_PACK_OK) {
      ppGachiSetActivePack(&solo);
      renderCare99(240, 240, "");
      renderCare99(172, 320, "_172x320");
      ppGachiSetActivePack(&standin);
    }
  }
  {
    // The 1.47 set, with its own pack when one is given.
    static PpPack tallPack;
    const PpPack* use = &standin;
    if (argc > 5) {
      PpPackError tallErr = ppPackOpen(testPackSource(4, argv[5]), tallPack);
      if (tallErr != PP_PACK_OK) {
        std::printf("cannot open the 1.47 set pack %s (error %d)\n", argv[5], static_cast<int>(tallErr));
      }
      CHECK(tallErr == PP_PACK_OK);
      if (tallErr == PP_PACK_OK) {
        use = &tallPack;
      }
    }
    ppGachiSetActivePack(use);
    renderT147();
    ppGachiSetActivePack(&standin);
  }
  {
    // A roster pack has no pictures: its pet is drawn as the built-in stand-in, both frames.
    static PpPack rosterPack;
    PpPackError rosterErr = ppPackOpen(testPackSource(5, "tests/packs/roster.pgpk"), rosterPack);
    CHECK(rosterErr == PP_PACK_OK);
    if (rosterErr == PP_PACK_OK) {
      ppGachiSetActivePack(&rosterPack);
      PpGachiState st;
      ppGachiInit(st, 1);
      st.hasPet = true;
      st.petDex = 300;
      st.berries = 2;
      const PpGachiSprite* egg = ppGachiSpriteFor(PP_ART_PET, st.petDex, false);
      CHECK(egg != nullptr && egg->anim[PP_SANIM_IDLE].frames == 2);
      const uint32_t frameMs = egg != nullptr ? egg->anim[PP_SANIM_IDLE].ms[0] : 700;
      for (uint8_t f = 0; f < 2; ++f) {
        PpStage sg;
        ppStageInit(sg, 1000);
        ppStageSetBase(sg, PP_STAGE_IDLE, 1000);
        char name[64];
        std::snprintf(name, sizeof(name), "t147_roster_standin_f%u", static_cast<unsigned>(f));
        tallHomeStage(name, st, tallLines("CONNECTED", kGood, kBattery), sg, 1000 + f * frameMs + 10);
      }
      ppGachiSetActivePack(&standin);
    }
  }
  if (gOffStage != 0) {
    std::printf("FAIL: %d pixel(s) drawn outside the stage\n", gOffStage);
    gFailed = 1;
  }
  return gFailed;
}
