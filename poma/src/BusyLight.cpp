#include "BusyLight.h"

#include <driver/gpio.h>

BusyLight::BusyLight(uint8_t dataPin, uint8_t powerPin) : pin_(dataPin), powerPin_(powerPin) {}

void BusyLight::begin() {
  // Put the power pin in a known state before releasing its hold, or it
  // glitches to the pad's default for a moment (see gpio_hold_dis() in
  // driver/gpio.h).
  pinMode(powerPin_, OUTPUT);
  digitalWrite(powerPin_, HIGH);
  gpio_hold_dis((gpio_num_t)powerPin_);
  gpio_hold_dis((gpio_num_t)pin_);
  shown_ = Shown::Unknown;
}

void BusyLight::set(bool on) {
  Shown wanted = on ? Shown::On : Shown::Off;
  if (shown_ == wanted) return;
  rgbLedWrite(pin_, on ? LEVEL : 0, 0, 0);  // red only. rgbLedWrite() comes with the core.
  shown_ = wanted;
}

void BusyLight::powerDown() {
  rgbLedWrite(pin_, 0, 0, 0);
  digitalWrite(powerPin_, LOW);
  gpio_hold_en((gpio_num_t)powerPin_);  // GPIO 21: an RTC pin, held by itself
  gpio_hold_en((gpio_num_t)pin_);       // GPIO 33: a digital pin, which needs
  gpio_deep_sleep_hold_en();            //   this as well (verified in step 4a)
  shown_ = Shown::Off;
}
