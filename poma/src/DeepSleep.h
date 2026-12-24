// DeepSleep — why this boot happened, and putting the board to sleep.
//
// A wake from deep sleep is effectively a reboot: setup() runs again and RAM
// is lost (HARDWARE.md §7). So the firmware asks, once at boot, what woke it.
//
// Wake sources: the three buttons and the DS3231's SQW pin, all active LOW,
// sharing one ext1 mask. The buttons use the internal pull-ups, which only
// work in deep sleep if the RTC peripheral domain stays powered; SQW has an
// external 10k. Verified in step 4a (tools/sleep_test/).

#pragma once

#include <Arduino.h>

enum class WakeCause : uint8_t {
  ColdStart,  // power-on, reset, upload, or anything unexpected
  Alarm,      // the DS3231's daily alarm
  ButtonA,
  ButtonB,
  ButtonC,
};

class DeepSleep {
public:
  DeepSleep(uint8_t pinA, uint8_t pinB, uint8_t pinC, uint8_t alarmPin);

  // If the alarm and a button both woke the board, the alarm wins: the new
  // day is shown, and the press is not acted on.
  WakeCause wakeCause() const;

  // Sleeps until a button is pressed or, if withAlarm, until SQW goes low.
  // Never returns: a wake starts again at setup(). The caller must make sure
  // no wake pin is already LOW, or the board wakes again at once.
  [[noreturn]] void sleep(bool withAlarm);

private:
  const uint8_t pinA_, pinB_, pinC_, alarmPin_;
};
