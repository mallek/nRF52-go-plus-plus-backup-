#include "pp_screen.h"

#if PP_BOARD_CLUE && PP_HAS_DISPLAY

#include <Adafruit_ST7789.h>
#include <SPI.h>

static_assert(PP_HAS_SCREEN_BUFFER == 0, "the CLUE screen draws on the panel: PP_HAS_SCREEN_BUFFER must be 0");

// The CLUE's 240x240 ST7789 on SPI1. gfx() is the panel itself, so every draw
// shows at once and present() does nothing.

namespace {

// The ST7789 ignores Sleep Out sent sooner than this after Sleep In.
static constexpr uint32_t kPanelSleepGapMs = 120;
// Wait after Sleep Out before the next command.
static constexpr uint32_t kPanelWakeSettleMs = 5;

static Adafruit_ST7789 tft(&SPI1, PIN_TFT_CS, PIN_TFT_DC, PIN_TFT_RST);

class PpScreenClue : public PpScreen {
 public:
  bool begin() override
  {
    pinMode(PIN_TFT_LITE, OUTPUT);
    digitalWrite(PIN_TFT_LITE, HIGH);
    tft.init(240, 240);
    tft.setRotation(1);
    tft.setTextWrap(false);
    return true;
  }

  int16_t width() const override
  {
    return tft.width();
  }

  int16_t height() const override
  {
    return tft.height();
  }

  Adafruit_GFX& gfx() override
  {
    return tft;
  }

  void present(int16_t, int16_t, int16_t, int16_t) override {}

  bool buffered() const override
  {
    return false;
  }

  void sleepPanel() override
  {
    tft.enableSleep(true);
    sleptAt_ = millis();
  }

  void wakePanel() override
  {
    uint32_t since = millis() - sleptAt_;
    if (since < kPanelSleepGapMs) {
      delay(kPanelSleepGapMs - since);
    }
    tft.enableSleep(false);
    delay(kPanelWakeSettleMs);
  }

  void backlight(uint8_t level) override
  {
    digitalWrite(PIN_TFT_LITE, level > 0 ? HIGH : LOW);
  }

  bool readTouch(int16_t&, int16_t&) override
  {
    return false;
  }

  PpInsets safeInsets() const override
  {
    return PpInsets{ 0, 0, 0, 0 };
  }

  void drawRGBBitmap(int16_t x, int16_t y, const uint16_t* px, int16_t w, int16_t h) override
  {
    // The panel's own fast push (it clips to the screen).
    tft.drawRGBBitmap(x, y, const_cast<uint16_t*>(px), w, h);
  }

  void fillScreenBlack() override
  {
    tft.fillScreen(PpColor::Black);
  }

 private:
  uint32_t sleptAt_ = 0;
};

static PpScreenClue screen;

}  // namespace

PpScreen& ppScreen()
{
  return screen;
}

#endif  // PP_BOARD_CLUE && PP_HAS_DISPLAY
