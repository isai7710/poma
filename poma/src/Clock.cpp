#include "Clock.h"

Clock::Clock(TwoWire &wire, uint8_t alarmPin) : wire_(wire), alarmPin_(alarmPin) {}

void Clock::begin() {
  // No internal pull-up: the external 10k does that job, in deep sleep too.
  pinMode(alarmPin_, INPUT);
}

ClockReading Clock::read() {
  // begin() probes the address, so calling it on every read means a missing
  // or unplugged clock is reported as such rather than read as garbage.
  if (!rtc_.begin(&wire_)) return {"No clock", DateTime()};

  // The DS3231's oscillator-stop flag: set when it has run without power
  // (no coin cell, or a flat one), and on a new chip that was never set.
  if (rtc_.lostPower()) return {"Clock not set", DateTime()};

  return {nullptr, rtc_.now()};
}

bool Clock::armDailyAlarm(uint8_t hour) {
  if (!rtc_.begin(&wire_)) return false;

  // HARDWARE.md §6.1: SQW as an alarm output, not a square wave.
  rtc_.writeSqwPinMode(DS3231_OFF);

  // Alarm 2 is not used; make sure it cannot pull SQW low too.
  rtc_.disableAlarm(2);
  rtc_.clearAlarm(2);

  // Alarm 1 when hours, minutes and seconds match: once a day. The date part
  // is ignored in this mode.
  rtc_.clearAlarm(1);
  return rtc_.setAlarm1(DateTime(2000, 1, 1, hour, 0, 0), DS3231_A1_Hour);
}

bool Clock::alarmFired() const {
  return digitalRead(alarmPin_) == LOW;
}

void Clock::clearAlarm() {
  if (rtc_.begin(&wire_)) rtc_.clearAlarm(1);
}
