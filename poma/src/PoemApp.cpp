#include "PoemApp.h"

#include <SPI.h>
#include <Wire.h>

#include "Board.h"
#include "PoemCalendar.h"

namespace {
// HARDWARE.md §8: below this, do not refresh. A brownout halfway through the
// waveform leaves a corrupted image; skipping leaves the last good poem.
const int BATTERY_MIN_MV = 3400;

// How often the buttons are sampled. This period is the debounce: see Buttons.
const uint32_t BUTTON_SAMPLE_MS = 20;

// Development only: how long each boot waits for a USB serial monitor to
// attach, so the log is not lost. With no computer attached it is pure delay,
// on every wake: set it to 0 for the finished device.
const uint32_t SERIAL_WAIT_MS = 0;

const char *const NVS_NAMESPACE = "poma";

const char *wakeName(WakeCause cause) {
  switch (cause) {
    case WakeCause::ColdStart: return "cold start (power-on or reset)";
    case WakeCause::Alarm: return "woken by the 4 am alarm";
    case WakeCause::ButtonA: return "woken by button A";
    case WakeCause::ButtonB: return "woken by button B";
    case WakeCause::ButtonC: return "woken by button C";
  }
  return "?";
}
}  // namespace

// The wiring: which pin, bus and storage each part is given.
PoemApp::PoemApp()
  : gauge_(Wire, board::FUEL_GAUGE_ADDR),
    clock_(Wire, board::RTC_SQW),
    light_(board::NEOPIXEL, board::NEOPIXEL_POWER_PIN),
    library_(board::SD_CS, SPI),
    display_(board::EPD_DC, board::EPD_RESET, board::EPD_CS, board::EPD_SRAM_CS,
             board::EPD_BUSY, SPI),
    buttons_(board::BTN_A, board::BTN_B, board::BTN_C),
    sleep_(board::BTN_A, board::BTN_B, board::BTN_C, board::RTC_SQW),
    state_(prefs_),
    errors_(prefs_) {}

void PoemApp::begin() {
  WakeCause wake = sleep_.wakeCause();
  bool coldStart = wake == WakeCause::ColdStart;

  board::deselectSpiDevices();
  buttons_.begin();
  clock_.begin();
  light_.begin();
  // Written explicitly because a NeoPixel can keep its last colour across a
  // reset. update() takes it over from here.
  light_.set(false);
  Wire.begin();  // for the fuel gauge and the clock

  Serial.begin(115200);
  for (uint32_t t0 = millis(); !Serial && millis() - t0 < SERIAL_WAIT_MS;) delay(10);
  Serial.println("\n--- poma ---");
  Serial.printf("Boot: %s.\n", wakeName(wake));

  BatteryReading battery = gauge_.read();
  if (battery.known) {
    Serial.printf("Battery: %d mV, %d %%\n", battery.mv, battery.percent);
  } else {
    Serial.println("Battery: gauge did not answer");
  }

  prefs_.begin(NVS_NAMESPACE);
  errors_.begin();
  if (errors_.showing()) Serial.println("The panel is showing an error screen from an earlier run.");

  // begin() talks to the controller but does not refresh. It runs even if
  // the card turns out to be bad, because the error screen needs the panel.
  display_.begin(coldStart);

  // Today's poem needs both the number of poems and the date. Without either
  // there is no "today", so only the error can be shown.
  todayError_ = library_.count(poemCount_);
  if (!todayError_) todayError_ = updateToday();
  if (todayError_) {
    Serial.printf("ERROR: %s. Buttons are off until the next wake.\n", todayError_);
  }

  // Re-armed on every boot, even after an error, because arming also clears
  // the alarm that may have woken us (HARDWARE.md §6.2). Left set, SQW would
  // stay LOW and wake the board again the moment it slept.
  if (clock_.armDailyAlarm(calendar::CHANGE_HOUR)) {
    Serial.printf("Daily alarm set for %02d:00.\n", calendar::CHANGE_HOUR);
  } else {
    Serial.println("WARNING: could not set the daily alarm.");
  }

  if (coldStart) {
    // We cannot know what the panel shows, or when it last changed.
    needsRefresh_ = true;
    Serial.printf("First refresh in %lu s (a cold start counts as a refresh).\n",
                  (unsigned long)(display_.cooldownRemainingMs() + 999) / 1000);
  } else if (todayError_ || wake == WakeCause::Alarm || state_.newDay()) {
    // An error to show (or retry), the new day's poem, or a new day noticed
    // late (a missed alarm): all need the panel brought up to date.
    needsRefresh_ = true;
  } else {
    // The press that woke the board is that press, so one press of C wakes
    // the board and goes back one poem.
    needsRefresh_ = false;
    if (wake == WakeCause::ButtonA) onButton(Button::A);
    if (wake == WakeCause::ButtonB) onButton(Button::B);
    if (wake == WakeCause::ButtonC) onButton(Button::C);
  }
}

void PoemApp::update() {
  delay(BUTTON_SAMPLE_MS);

  // Lit for as long as the cooldown is running.
  light_.set(!display_.canRefresh());

  if (!todayError_ && clock_.alarmFired()) onAlarm();

  if (!todayError_) {
    Button button = buttons_.poll();
    if (button != Button::None) onButton(button);
  }

  // The single place a refresh is started. PoemDisplay enforces the cooldown
  // again on its own; checking here just avoids touching the card for a
  // refresh that would be refused.
  if (needsRefresh_ && display_.canRefresh()) {
    needsRefresh_ = false;  // one attempt per request, even if it fails
    refreshPanel();
  }

  // HARDWARE.md §7: the board stays awake for the whole cooldown and only
  // sleeps once it is over, so nothing about the cooldown has to survive
  // sleep. Not while a button is held: the wake pins fire on LOW, so the
  // board would wake again at once.
  if (!needsRefresh_ && display_.canRefresh() && !buttons_.anyHeld()) goToSleep();
}

void PoemApp::goToSleep() {
  // If SQW is somehow still LOW (the alarm could not be cleared), leaving it
  // in the wake pins would wake the board again at once, over and over.
  bool withAlarm = !clock_.alarmFired();
  if (!withAlarm) Serial.println("WARNING: SQW is LOW; sleeping without the alarm as a wake source.");

  light_.powerDown();
  Serial.printf("Sleeping until a button%s.\n", withAlarm ? " or the 4 am alarm" : "");
  Serial.flush();
  sleep_.sleep(withAlarm);
}

const char *PoemApp::updateToday() {
  ClockReading clock = clock_.read();
  if (clock.error) return clock.error;

  const DateTime &t = clock.time;
  int day = calendar::dayNumber(t);
  dayNumber_ = day;
  state_.setToday(day, day % poemCount_);

  Serial.printf("Clock: %04d-%02d-%02d %02d:%02d:%02d, calendar day %d.\n", t.year(), t.month(),
                t.day(), t.hour(), t.minute(), t.second(), day);
  Serial.printf("%d poems. Today is poem %d. %s: poem %d.\n", poemCount_,
                state_.dailyIndex() + 1, state_.newDay() ? "New day, view reset" : "Restored view",
                state_.viewIndex() + 1);
  return nullptr;
}

// The 4 am alarm (HARDWARE.md §7: view_index = daily_index, refresh).
void PoemApp::onAlarm() {
  clock_.clearAlarm();
  Serial.println("Alarm: the day has changed.");

  todayError_ = updateToday();
  if (todayError_) {
    Serial.printf("ERROR: %s. Buttons are off until the next reset.\n", todayError_);
  }

  // Unlike a button press, the alarm is never dropped: if the cooldown is
  // running, update() shows the new poem as soon as it ends.
  needsRefresh_ = true;
}

// What each button means (HARDWARE.md §7). This is the only place that says.
void PoemApp::onButton(Button button) {
  int target = state_.viewIndex();
  const char *name = "?";
  switch (button) {
    case Button::A:
      name = "A (next)";
      target = state_.nextIndex();
      break;
    case Button::B:
      name = "B (today)";
      target = state_.dailyIndex();
      break;
    case Button::C:
      name = "C (previous)";
      target = state_.previousIndex();
      break;
    case Button::None:
      return;
  }

  // If an error screen is up, the panel is not showing the poem view_index
  // says it is, so a press is a retry even when the index does not change.
  bool alreadyShown = target == state_.viewIndex() && !errors_.showing();

  if (alreadyShown) {
    // Already at the floor, the ceiling, or today. No change, so no refresh.
    Serial.printf("Button %s: already there, nothing to do\n", name);
  } else if (uint32_t ms = display_.cooldownRemainingMs()) {
    // Dropped, not queued (HARDWARE.md §7): acknowledging it on the panel
    // would itself cost a refresh.
    Serial.printf("Button %s: ignored, cooldown has %lu s left\n", name,
                  (unsigned long)(ms + 999) / 1000);
  } else {
    Serial.printf("Button %s: poem %d -> %d\n", name, state_.viewIndex() + 1, target + 1);
    if (target != state_.viewIndex()) state_.moveTo(target);
    needsRefresh_ = true;
  }
}

void PoemApp::refreshPanel() {
  uint32_t t0 = millis();

  // The battery check comes first and covers the error screen too: an error
  // screen is a refresh like any other, and a brownout would corrupt it.
  BatteryReading battery = gauge_.read();
  if (battery.known) {
    Serial.printf("Battery: %d mV, %d %%\n", battery.mv, battery.percent);
    if (battery.mv < BATTERY_MIN_MV) {
      Serial.println("Battery too low to refresh. Panel left untouched.");
      return;
    }
  } else {
    // Deliberately not an error: the gauge may not answer with no battery
    // plugged in, and then we are on USB power, where a brownout is not the
    // risk. The refresh goes ahead without a glyph.
    Serial.println("Battery: gauge did not answer, refreshing without a glyph");
  }

  const char *err = todayError_;
  if (!err) err = library_.load(state_.viewIndex(), bitmap_);

  if (!err) {
    display_.drawPoem(bitmap_);
    display_.drawBatteryGlyph(battery);
    drawViewedDate();
    if (!pushToPanel()) return;
    errors_.clear();
    Serial.printf("Showing poem %d (%lu ms). Next refresh allowed in 180 s.\n",
                  state_.viewIndex() + 1, millis() - t0);
    return;
  }

  // The card failed (HARDWARE.md §8). One error refresh, not a loop: if this
  // message is already on the panel, leave it there.
  if (errors_.isShowing(err)) {
    Serial.printf("ERROR: %s. Already on the panel, so it is left untouched.\n", err);
    return;
  }
  display_.drawError(err);
  if (!pushToPanel()) return;
  // Recorded after the refresh, not before: if power is lost in between, the
  // cost is one repeated error refresh rather than an error never shown.
  errors_.set(err);
  Serial.printf("ERROR: %s. Error screen shown (%lu ms).\n", err, millis() - t0);
}

// The date of the poem being viewed, not today's: browsing back three poems
// shows the date three days ago. Before the start date this is the start
// date, because the day number stays 0 until then.
void PoemApp::drawViewedDate() {
  int viewedDay = dayNumber_ - (state_.dailyIndex() - state_.viewIndex());
  DateTime d = calendar::dateOfDay(viewedDay);
  if (const char *err = library_.loadDate(d.month(), d.day(), date_)) {
    // Not worth an error screen: the poem is what matters.
    Serial.printf("Date not shown: %s.\n", err);
    return;
  }
  display_.drawDate(date_);
  Serial.printf("Date shown: %d/%d.\n", d.day(), d.month());
}

bool PoemApp::pushToPanel() {
  if (!display_.canRefresh()) {
    Serial.println("Refresh refused: cooldown still running.");  // update() checks first
    return false;
  }
  // The light comes on now, not after: refresh() blocks for 2.5 s, and this
  // is the only sign for that long that the press was accepted.
  light_.set(true);
  return display_.refresh();
}
