#include "Clock.h"

Clock::Clock(TwoWire &wire) : wire_(wire) {}

ClockReading Clock::read() {
  // begin() probes the address, so calling it on every read means a missing
  // or unplugged clock is reported as such rather than read as garbage.
  if (!rtc_.begin(&wire_)) return {"No clock", DateTime()};

  // The DS3231's oscillator-stop flag: set when it has run without power
  // (no coin cell, or a flat one), and on a new chip that was never set.
  if (rtc_.lostPower()) return {"Clock not set", DateTime()};

  return {nullptr, rtc_.now()};
}
