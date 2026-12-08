#pragma once

#include <Arduino.h>

// Board differences in one place. The protocol code is board-agnostic; only the
// reset input, the feedback hardware and the battery gauge change.

#if defined(ARDUINO_NRF52840_CLUE)

#define PP_BOARD_CLUE 1
#define PP_BOARD_NAME "CLUE"
// Button A is the factory reset (hold 5 s) and the System OFF wake source.
#define PP_RESET_BUTTON_ARDUINO_PIN PIN_BUTTON1
#define PP_SECOND_BUTTON_ARDUINO_PIN PIN_BUTTON2
#define PP_HAS_DISPLAY 1
#define PP_HAS_TOUCH 0
#define PP_HAS_BACKLIGHT_DIM 0
#define PP_HAS_DEVICE_ANIMS 1
// The screen may draw into an off-screen buffer that present() shows.
#define PP_HAS_SCREEN_BUFFER 0
#define PP_HAS_BATTERY_GAUGE 0
#define PP_LED_PIN PIN_NEOPIXEL
#define PP_LED_PHYSICAL_COUNT 1
// The NeoPixel is on the back of the board, hidden inside the case: keep it dark.
#define PP_HAS_FEEDBACK_LED 0
#define PP_LED_CLEAR_AT_BOOT 1

#elif defined(PP_BOARD_XIAO147)

// XIAO nRF52840 Plus with the 1.47" touch display. The build flag also frees the NFC
// pins as GPIO (button B is P0.10).
#define PP_BOARD_CLUE 0
#define PP_BOARD_NAME "XIAO147"
#define PP_RESET_BUTTON_ARDUINO_PIN D19
#define PP_SECOND_BUTTON_ARDUINO_PIN D15
#define PP_HAS_DISPLAY 1
#define PP_HAS_TOUCH 1
#define PP_HAS_BACKLIGHT_DIM 1
#define PP_HAS_DEVICE_ANIMS 0
#define PP_HAS_SCREEN_BUFFER 1
#define PP_HAS_BATTERY_GAUGE 1
// The 2 MB flash chip and the display board's card socket: the pet's rich art (pp_rich_art.h).
#define PP_HAS_RICH_ART 1
// No LED: the old LED pin is the touch interrupt, so nothing may drive it.
#define PP_LED_PHYSICAL_COUNT 0
#define PP_HAS_FEEDBACK_LED 0
#define PP_LED_CLEAR_AT_BOOT 0
// VBAT -> 1 M -> P0.31 -> 499 k -> P0.14.
#define PP_BATTERY_DIVIDER_TOP_OHM 1000000UL
#define PP_BATTERY_DIVIDER_BOTTOM_OHM 499000UL
// P0.17: the charger ~CHG line, low while charging.
#define PP_CHARGE_RAW_PIN 17
#define PP_BATTERY_SAMPLE_MS 10000UL
// The one knob for the 1.47 safe margin (the tall layout follows it; the shared menu keeps 6 px).
#define PP_SAFE_MARGIN_147 6
#define PP_GACHI_TALL_MARGIN PP_SAFE_MARGIN_147

#else

#define PP_BOARD_CLUE 0
#define PP_BOARD_NAME "XIAO"
// XIAO nRF52840: P0.17 is the charger CHG line, so the reset is D1 (P0.03) to GND.
#define PP_RESET_BUTTON_ARDUINO_PIN D1
#define PP_SECOND_BUTTON_ARDUINO_PIN (-1)
#define PP_HAS_DISPLAY 0
#define PP_HAS_TOUCH 0
#define PP_HAS_BACKLIGHT_DIM 0
#define PP_HAS_DEVICE_ANIMS 0
#define PP_HAS_SCREEN_BUFFER 0
#define PP_HAS_BATTERY_GAUGE 1
#define PP_LED_PIN D7
#define PP_LED_PHYSICAL_COUNT 7
#define PP_HAS_FEEDBACK_LED 1
#define PP_LED_CLEAR_AT_BOOT 1
#define PP_BATTERY_DIVIDER_TOP_OHM 1000000UL
#define PP_BATTERY_DIVIDER_BOTTOM_OHM 510000UL
#define PP_CHARGE_RAW_PIN 17
#define PP_BATTERY_SAMPLE_MS 2000UL

#endif

#ifndef PP_HAS_RICH_ART
#define PP_HAS_RICH_ART 0
#endif

// System OFF helpers (pp_board_power.cpp). Arm wakes on every button the board has and
// returns the raw pin of the second wake button, or -1 when there is none;
// Prepare puts board hardware into its lowest-power state before sleeping.
int32_t ppBoardArmWake();
void ppBoardPrepareSystemOff();
// After sd_power_system_off() returned (it failed): puts back what Prepare and Arm changed
// so the buttons and the panel work again (empty where the board changes nothing).
void ppBoardRestoreWakeInputs();
// Call just before Bluefruit.begin() (empty where the board needs nothing).
void ppBoardBeforeBleBegin();
// Bring-up log lines for a board that needs them (empty elsewhere). Call once after
// Serial is up.
void ppBoardBringupLog();

// Raw nRF pin number (P0.xx = xx, P1.xx = 32 + xx) for the nrf_gpio_* calls.
inline uint32_t ppRawPin(uint32_t arduinoPin)
{
  return g_ADigitalPinMap[arduinoPin];
}
