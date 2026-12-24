// Clock — the DS3231 real-time clock: the time over I2C, and the daily alarm
// on its SQW pin.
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
  // The caller owns the bus and must have called wire.begin() before any of
  // the calls below. alarmPin is wired to the DS3231's SQW pin, which has an
  // external 10k pull-up (HARDWARE.md §6).
  Clock(TwoWire &wire, uint8_t alarmPin);

  void begin();

  ClockReading read();

  // Sets the alarm to go off every day at hour:00:00, and clears any alarm
  // already pending. Safe to repeat: it is called on every boot. Returns
  // false if the clock does not answer.
  bool armDailyAlarm(uint8_t hour);

  // True from the moment the alarm goes off until clearAlarm(). Reads the pin,
  // not the bus, so it is cheap enough to poll.
  bool alarmFired() const;

  // Lets SQW go high again. HARDWARE.md §6.2: if this is skipped, SQW stays
  // low, and once the device sleeps it would wake again at once, in a loop.
  void clearAlarm();

private:
  TwoWire &wire_;
  const uint8_t alarmPin_;
  RTC_DS3231 rtc_;  // RTClib: the DS3231's address (0x68) is fixed in the library
};
