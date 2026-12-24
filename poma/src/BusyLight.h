// BusyLight — the Feather's NeoPixel, used as a single on/off indicator.
//
// Lit = the refresh cooldown is running, so a button press would be dropped.
// It is lit, rather than dark, during the cooldown because the device is
// ready almost all day and the light should be dark for almost all of it.
//
// This class only switches the light. PoemApp decides when.
//
// It also owns the NeoPixel's power pin. The core switches that on before
// setup(), and the pixel draws current even when dark, so powerDown() turns it
// off and holds it off through deep sleep (HARDWARE.md §3).

#pragma once

#include <Arduino.h>

class BusyLight {
public:
  // Brightness when lit, 1..255. 1 is the dimmest there is; raise it if that
  // is too dim to see through the enclosure.
  static constexpr uint8_t LEVEL = 1;

  BusyLight(uint8_t dataPin, uint8_t powerPin);

  // Releases the pins held through the last sleep and powers the pixel.
  // Call before set().
  void begin();

  // Safe to call on every pass of loop(): it only writes when the state changes.
  void set(bool on);

  // Dark, unpowered, and both pins held that way through deep sleep. The
  // data line is held LOW too, so it cannot power the pixel through its input.
  void powerDown();

private:
  enum class Shown : uint8_t { Unknown, Off, On };

  const uint8_t pin_;
  const uint8_t powerPin_;
  Shown shown_ = Shown::Unknown;  // Unknown, so that the first call always writes
};
