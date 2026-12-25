// PoemApp — the device's behaviour.
//
// It owns one of each part and is the only class that knows how they work
// together: what a button means, what the daily alarm does, when to refresh,
// when the busy light is lit, what a low battery prevents, and what happens
// when the card or the clock fails. The parts do not know about each other.
// It is also the only class that prints to Serial.
//
// The sketch calls begin() once from setup() and update() from loop(). Every
// wake from deep sleep starts at setup() again, so begin() runs on each one.

#pragma once

#include <Arduino.h>
#include <Preferences.h>

#include "BusyLight.h"
#include "Buttons.h"
#include "Clock.h"
#include "DeepSleep.h"
#include "ErrorRecord.h"
#include "FuelGauge.h"
#include "PoemBitmap.h"
#include "PoemDisplay.h"
#include "PoemLibrary.h"
#include "ViewState.h"

class PoemApp {
public:
  PoemApp();

  void begin();
  void update();

private:
  // Reads the clock and works out today's poem; nullptr on success. Called at
  // boot and when the daily alarm goes off.
  const char *updateToday();

  void onAlarm();
  void onButton(Button button);

  // One attempt to bring the panel up to date: battery -> card -> RAM ->
  // panel. Ends with a poem on the panel, an error screen on the panel, or
  // the panel left untouched, and prints which.
  void refreshPanel();

  // Reads the viewed poem's date from the card and draws it top right.
  void drawViewedDate();

  // Lights the busy light and pushes the framebuffer to the panel.
  bool pushToPanel();

  // Busy light and its power off, then deep sleep. Never returns.
  [[noreturn]] void goToSleep();

  Preferences prefs_;  // NVS: the only mutable storage. The card is read-only.

  FuelGauge gauge_;
  Clock clock_;
  BusyLight light_;
  PoemLibrary library_;
  PoemDisplay display_;
  Buttons buttons_;
  DeepSleep sleep_;
  ViewState state_;
  ErrorRecord errors_;

  PoemBitmap bitmap_;  // the poem most recently read from the card
  DateBitmap date_;    // and the date drawn with it

  int dayNumber_ = 0;  // today's calendar day (PoemCalendar), set by updateToday()

  int poemCount_ = 0;  // counted once at boot

  // Set if today's poem cannot be worked out (no card, no poems, no clock).
  // There is then nothing to browse: the buttons and the alarm are ignored
  // and only the error can be shown. The next wake tries again.
  const char *todayError_ = nullptr;

  bool needsRefresh_ = true;  // begin() decides, from what woke the board
};
