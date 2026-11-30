#include <Arduino.h>
#include <nrf_gpio.h>

#include "pp_board.h"

void ppBoardArmWake()
{
  nrf_gpio_cfg_sense_input(ppRawPin(PP_RESET_BUTTON_ARDUINO_PIN),
                           NRF_GPIO_PIN_PULLUP,
                           NRF_GPIO_PIN_SENSE_LOW);
#if defined(PP_BOARD_XIAO147)
  nrf_gpio_cfg_sense_input(ppRawPin(PP_SECOND_BUTTON_ARDUINO_PIN),
                           NRF_GPIO_PIN_PULLUP,
                           NRF_GPIO_PIN_SENSE_LOW);
#endif
}

void ppBoardPrepareSystemOff()
{
#if defined(PP_BOARD_XIAO147)
  // D17 is the shared panel and touch reset line: hold it low while asleep.
  pinMode(D17, OUTPUT);
  digitalWrite(D17, LOW);
#endif
}
