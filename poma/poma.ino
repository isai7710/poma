// poma — Daily Poem E-Paper Device
//
// Show one pre-rendered poem a day from the SD card and browse earlier ones
// with three buttons. The board spends nearly all its time in deep sleep.
//
// It wakes on a button press or on the RTC's 4 am alarm (SQW), and each wake
// starts again at setup(). Today's poem comes from the date: poem 1 on
// 25 Dec 2026, the next one each day at 4 am. The first boot of a new day puts
// the view back on today's poem; otherwise view_index is restored from NVS.
//
// What woke the board decides what happens:
//   4 am alarm   show the new day's poem
//   a button     that button's action; the press that wakes the board counts:
//                  A  next poem       (ceiling: today's poem, no peeking ahead)
//                  B  back to today
//                  C  previous poem   (floor: the first poem)
//   cold start   (power-on, reset, upload) wait 180 s, then show the poem,
//                because the panel may have just been refreshed
//
// After a refresh the board stays awake for the 180 s cooldown, so presses
// during it are dropped, not queued, and an alarm during it waits for it to
// end. Then it sleeps. Sleeping only after the cooldown means the cooldown
// never has to survive sleep (HARDWARE.md §7).
//
// The NeoPixel is the busy light: dim red while the cooldown is running (a
// press would be dropped). It is switched off, and its power with it, when
// the board goes to sleep.
//
// Before every refresh the battery is read. Below 3.4 V the refresh is
// skipped; otherwise a small battery glyph is drawn top right over the poem,
// with the date of the poem being viewed beside it (from /dates.bin).
//
// If the card fails (missing, no /poems folder, bad file) or the clock is
// missing or has lost its time, a one-line error screen replaces the poem.
// Each failure gets one error refresh, not a loop: the message on the panel
// is remembered in NVS and not drawn again.
//
// The code lives in src/, one class per part:
//   PoemApp          the behaviour: ties the parts below together
//   PoemDisplay      the e-paper panel, and the only caller of display()
//   RefreshCooldown  the 180 s rule
//   PoemLibrary      the poems on the SD card (read-only)
//   PoemBitmap       the 4736-byte bitmap format
//   ViewState        daily_index and view_index, persisted in NVS
//   ErrorRecord      which error message is on the panel, persisted in NVS
//   Buttons          the three buttons, polled and debounced
//   FuelGauge        the MAX17048 battery monitor
//   Clock            the DS3231: the time (read only; see tools/set_clock/) and the 4 am alarm
//   PoemCalendar     which calendar day a moment falls on
//   BusyLight        the NeoPixel
//   DeepSleep        what woke the board, and putting it to sleep
//   Board            pin numbers (HARDWARE.md §3)

#include "src/PoemApp.h"

PoemApp app;

void setup() {
  app.begin();
}

void loop() {
  app.update();
}
