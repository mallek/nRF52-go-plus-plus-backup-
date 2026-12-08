#include <Arduino.h>
#include <nrf_gpio.h>

#include <bluefruit.h>

#include "pp_board.h"
#include "pp_rich_art.h"

int32_t ppBoardArmWake()
{
  nrf_gpio_cfg_sense_input(ppRawPin(PP_RESET_BUTTON_ARDUINO_PIN),
                           NRF_GPIO_PIN_PULLUP,
                           NRF_GPIO_PIN_SENSE_LOW);
#if defined(PP_BOARD_XIAO147)
  nrf_gpio_cfg_sense_input(ppRawPin(PP_SECOND_BUTTON_ARDUINO_PIN),
                           NRF_GPIO_PIN_PULLUP,
                           NRF_GPIO_PIN_SENSE_LOW);
  return static_cast<int32_t>(ppRawPin(PP_SECOND_BUTTON_ARDUINO_PIN));
#else
  return -1;
#endif
}

void ppBoardPrepareSystemOff()
{
#if defined(PP_BOARD_XIAO147)
  // D17 is the shared panel and touch reset line: hold it low while asleep.
  pinMode(D17, OUTPUT);
  digitalWrite(D17, LOW);
#endif
  ppRichArtPowerDown();
}

void ppBoardRestoreWakeInputs()
{
#if defined(PP_BOARD_XIAO147)
  nrf_gpio_cfg_input(ppRawPin(PP_SECOND_BUTTON_ARDUINO_PIN), NRF_GPIO_PIN_PULLUP);
  // Prepare held the shared panel and touch reset line low: release it.
  digitalWrite(D17, HIGH);
#endif
  ppRichArtResume();
}

void ppBoardBeforeBleBegin()
{
#if defined(PP_BOARD_XIAO147)
  Bluefruit.autoConnLed(false);  // the blue LED pin is not free on this board
#endif
}

void ppBoardBringupLog()
{
#if defined(PP_BOARD_XIAO147)
  // PROTECT set means the NFC pins are still NFC antenna pins.
  if ((NRF_UICR->NFCPINS & UICR_NFCPINS_PROTECT_Msk) == 0) {
    Serial.println("NFC pins as GPIO (button B): yes");
  } else {
    Serial.println("NFC pins as GPIO (button B): NO - button B (P0.10) cannot work, see docs");
  }
#endif
}
