// RefreshCooldown — the 180-second rule, and nothing else.
//
// HARD CONSTRAINT (HARDWARE.md §4.5): the panel may be refreshed at most once
// per 180 seconds. This class is the clock for that rule; PoemDisplay owns one
// and consults it before every refresh.
//
// A COLD START COUNTS AS A REFRESH. The timestamp starts at 0, so after a
// power-on or reset the first refresh cannot happen until the device has been
// up for 180 s: we cannot know how recently the previous run refreshed (you
// may have just pressed reset, or re-uploaded), so we assume the worst.
//
// A WAKE FROM DEEP SLEEP IS DIFFERENT. The firmware only goes to sleep once
// the cooldown is over (HARDWARE.md §7), so after a wake it is known to have
// elapsed, and markElapsed() says so.

#pragma once

#include <Arduino.h>

class RefreshCooldown {
public:
  static constexpr uint32_t PERIOD_MS = 180000;

  // 0 = a refresh is allowed now.
  uint32_t remainingMs() const {
    if (elapsed_) return 0;
    // Unsigned subtraction stays correct when millis() wraps at 49 days.
    uint32_t since = millis() - lastRefreshMs_;
    return since >= PERIOD_MS ? 0 : PERIOD_MS - since;
  }

  // Call immediately after a refresh.
  void restart() {
    lastRefreshMs_ = millis();
    elapsed_ = false;
  }

  // Only after a wake from deep sleep: the last refresh was at least 180 s
  // ago, because the board does not sleep before that.
  void markElapsed() {
    elapsed_ = true;
  }

private:
  uint32_t lastRefreshMs_ = 0;
  bool elapsed_ = false;
};
