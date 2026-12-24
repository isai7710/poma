// Clock — the DS3231 real-time clock, read over I2C.
//
// It only reports the time. It never sets it: tools/set_clock/ does that, so
// a dead coin cell shows up as "Clock not set" rather than as a stale date.

#pragma once

#include <Arduino.h>
#include <RTClib.h>
#include <Wire.h>

struct ClockReading {
  const char *error;  // nullptr on success, otherwise a message for the error screen
  DateTime time;      // local time; only meaningful when error is nullptr
};

class Clock {
public:
  // The caller owns the bus and must have called wire.begin() before read().
  explicit Clock(TwoWire &wire);

  ClockReading read();

private:
  TwoWire &wire_;
  RTC_DS3231 rtc_;  // RTClib: the DS3231's address (0x68) is fixed in the library
};
