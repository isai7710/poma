// ViewState — which poem is today's and which one is being shown.
//
// The state model of HARDWARE.md §7: two values. daily_index is today's poem;
// view_index is the poem on the panel, and it persists in NVS, which is the
// only mutable storage in the device (the card is read-only).
//
// Indexes are 0-based. The view can never go below the first poem or past
// today's, so there is no peeking ahead.
//
// The day the view belongs to is saved with it. On the first begin() of a new
// day the view goes back to today's poem: that is the daily reset of §7 ("RTC
// alarm: view_index = daily_index"), and it also happens after a missed alarm
// or a power cut that spans 4 am.

#pragma once

#include <Arduino.h>
#include <Preferences.h>

class ViewState {
public:
  // The caller owns the NVS handle and must have opened it before begin().
  explicit ViewState(Preferences &prefs);

  // day is the calendar day number (PoemCalendar), dailyIndex today's poem.
  // Restores the saved view if it was saved today; otherwise (a new day, or
  // the first boot ever) the view starts on today's poem. A saved value that
  // is out of range for the card now inserted is clamped.
  void begin(int day, int dailyIndex);

  // True if begin() found a new day and moved the view to today's poem.
  bool newDay() const {
    return newDay_;
  }

  int dailyIndex() const {
    return dailyIndex_;
  }
  int viewIndex() const {
    return viewIndex_;
  }

  // Where each action would land. These change nothing; the caller compares
  // the answer with viewIndex() and calls moveTo() if it decides to go there.
  int nextIndex() const;      // stops at today's poem
  int previousIndex() const;  // stops at the first poem

  // Changes the view and saves it to NVS.
  void moveTo(int index);

private:
  Preferences &prefs_;
  int dailyIndex_ = 0;
  int viewIndex_ = 0;
  bool newDay_ = false;
};
