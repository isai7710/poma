# HARDWARE.md — Daily Poem E-Paper Device

Reference for the hardware stack, verified findings, and known traps.
Written after a hands-on bring-up session. **Findings marked VERIFIED were
observed on the physical device. Findings marked ASSUMED have not been tested.**

---

## 1. Project Summary

A small, rechargeable, fully offline e-paper device that displays one short
poem per day. No networking. The ESP32 spends >99.9% of its time in deep
sleep, waking on an RTC alarm to change the poem, or on a button press to
browse previous poems.

Poems are **pre-rendered to 1-bit bitmaps on a developer machine** and stored
on a microSD card. The firmware does no text layout - it reads a bitmap and
blits it.

---

## 2. Hardware Inventory

| Component | Product                                                                       | Link                                  |
| --------- | ----------------------------------------------------------------------------- | ------------------------------------- |
| MCU       | Adafruit Feather ESP32-S3 (8MB Flash with w.FL, has MAX17048 battery monitor) | https://www.adafruit.com/product/5885 |
| Display   | Adafruit 2.9" Grayscale eInk FeatherWing (SSD1680)                            | https://www.adafruit.com/product/4777 |
| RTC       | Adafruit DS3231 Precision RTC - STEMMA QT                                     | https://www.adafruit.com/product/5188 |
| Battery   | LiPo (3.7V 1200mAh)                                                           | https://www.adafruit.com/product/258  |
| Coin cell | CR1220 (RTC backup, **not included with RTC**)                                | -                                     |
| Storage   | microSD card (must be FAT32)                                                  | -                                     |

### Reference documentation

- Display guide: https://learn.adafruit.com/adafruit-2-9-eink-display-breakouts-and-featherwings
- RTC guide: https://learn.adafruit.com/adafruit-ds3231-precision-rtc-breakout
- Adafruit_EPD: https://github.com/adafruit/Adafruit_EPD
- Adafruit_GFX: https://github.com/adafruit/adafruit-gfx-library
- RTClib: https://github.com/adafruit/RTClib

---

## 3. Pin Map

```cpp
// --- eInk FeatherWing (fixed by PCB traces) ---
#define EPD_CS     9    // VERIFIED
#define EPD_DC    10    // VERIFIED
#define SD_CS      5    // VERIFIED
#define SRAM_CS   -1    // VERIFIED — deliberately NOT 6. See §5.
#define EPD_RESET -1    // VERIFIED — tied to Feather RESET, not separately routed
#define EPD_BUSY  -1    // VERIFIED — not routed on the FeatherWing
#define EPD_SPI   &SPI

// --- On-wing SRAM chip select (the physical pin; the library is given -1) ---
#define WING_SRAM_CS 6  // VERIFIED — firmware drives it HIGH at boot. See §5.

// --- Buttons on the FeatherWing (active LOW, switch to GND) ---
#define BTN_A     11    // Next poem
#define BTN_B     12    // Return to today
#define BTN_C     13    // Previous poem

// --- On the Feather itself (names defined by the ESP32 core) ---
// PIN_NEOPIXEL    33   // VERIFIED — NeoPixel data. Used as the busy light (§7).
// NEOPIXEL_POWER  21   // NeoPixel power. The core drives it HIGH before setup().
// MAX17048 fuel gauge: I2C address 0x36 on SDA 3 / SCL 4. VERIFIED

// --- DS3231 alarm wire (user-soldered or hand wired) ---
#define RTC_SQW   18    // A0 on the Feather silkscreen. VERIFIED: A0 follows SQW.
                        // Needs an external 10k pull-up (§6).
```

### Pin notes

- **Do not use the `#if defined(ESP32)` pin ladder** from
  `examples/FeatherWingGray4/FeatherWingGray4.ino`. `ESP32` is very likely
  defined for the ESP32-S3 as well, which would select pins 32/15/33 intended
  for the classic ESP32 Feather. Use the explicit defines above.
- **GPIO 13 is shared with `LED_BUILTIN`** on Feather boards. I removed the LED
  with a soldering iron.
- **ESP32-S3 RTC-capable GPIOs are 0–21.** All four wake sources (3 buttons +
  SQW) fall in this range, so they can share one `ext1` wake mask.
- SPI pins (SCK 36 / MOSI 35 / MISO 37) are outside the RTC range. This is
  fine — they are not wake sources.
- **`A0` maps to GPIO 18:** confirmed in the ESP32 core's variant file for this
  board (`pins_arduino.h`: `A0 = 18`, core 3.3.11). VERIFIED on hardware:
  GPIO 18 follows the DS3231's SQW when an alarm fires and is cleared
  (`tools/set_clock/`).
- **The NeoPixel is powered from boot.** The core's `initVariant()` drives
  `NEOPIXEL_POWER` (GPIO 21) HIGH before `setup()` runs, so the pixel draws its
  idle current even when dark. This must be switched off before deep sleep.

---

## 4. Display: Critical Configuration

This configuration is **VERIFIED working**. Do not change it without reading
§4.1, which documents a multi-hour debugging session.

```cpp
#include "Adafruit_ThinkInk.h"

ThinkInk_290_Grayscale4_EAAMFGN display(EPD_DC, EPD_RESET, EPD_CS,
                                        SRAM_CS, EPD_BUSY, EPD_SPI);

display.begin(THINKINK_MONO);
display.setRotation(2);   // upright = ribbon cable on the RIGHT
```

- Panel: **296 x 128**, 4-level grayscale capable, SSD1680 controller.
- Operating mode: **MONO only.** See §4.2 for why.

### 4.1 Panel class selection — THIS IS THE BIG TRAP

Adafruit product #4777 has shipped with multiple different panels over time
(IL0373, then SSD1680; ribbon revisions FPC-A005 and FPC-7519rev.b, the latter
with sub-revisions 0x44 and 0xca). `Adafruit_EPD` models these as **one C++
class per panel variant**.

**The SSD1680 stores a panel ID byte, but `Adafruit_EPD` never reads it back.**
The library therefore cannot auto-detect the panel; class selection is manual
and trial-and-error. This single fact explains most of the confusion in this
area.

A `ThinkInk_*` class bundles two separate things:

1. Panel identity data (RAM offset, buffer polarity, dimensions)
2. Mode implementations — a `THINKINK_MONO` branch and a `THINKINK_GRAYSCALE4` branch

**`ThinkInk_290_Grayscale4_FPC7519` has a stub mono branch.** Its
`THINKINK_MONO` path reuses `ssd1680_fpc7519_init_code`, which carries a
_4-level grayscale_ waveform. Driving mono content with a grayscale waveform
leaves pixels near threshold, so the panel's intrinsic per-pixel variation
becomes visible as **coarse random speckle across the whole display**.
This was observed directly on hardware.

`ThinkInk_290_Grayscale4_EAAMFGN` has a real, separate mono init sequence
(`ti_290mfgn_monofull_init_code`) and a dedicated mono LUT
(`ti_290mfgn_monofull_lut_code`). **In mono mode, EAAMFGN is the only working
choice**, regardless of which physical panel is fitted.

Note: this does _not_ establish which physical panel is present. Mono
waveforms have large margin (full-rail transitions), so a close-enough
waveform works fine. Grayscale has no such margin.

**If grayscale is ever needed**, the working recipe per
`examples/FeatherWingGray4/FeatherWingGray4.ino` is:

```cpp
ThinkInk_290_Grayscale4_FPC7519 display(...);
display.begin(THINKINK_GRAYSCALE4);
display.setColorBuffer(1, true);   // polarity flip for 0xca sub-revision
display.setBlackBuffer(0, true);
display.setRotation(0);
```

### 4.2 Why mono, not grayscale

From the panel class headers:

| Mode                  | `default_refresh_delay` |
| --------------------- | ----------------------- |
| `THINKINK_MONO`       | 800 ms                  |
| `THINKINK_GRAYSCALE4` | 9000 ms                 |

Grayscale costs roughly **11x the awake time per update**. Adafruit also
documents that SSD1680 4-level grayscale on this panel looks grainier than the
older IL0373 part. For a battery device showing black text, mono is correct.

### 4.3 Example files — which to trust

The `examples/` directory mixes three kinds of file:

- **Board-specific** (`FeatherWingTest`, `FeatherWingGray4`) — curated for one
  product, correct pins, quirk workarounds included. **Prefer these.**
- **Mode-generic** (`ThinkInk_mono`, `ThinkInk_gray4`) — menus listing every
  panel class as commented-out lines. Comments are loosely maintained and
  contain at least one scope error (listing FPC7519 as a mono option).
- **Feature-specific** — partial refresh, image reader, etc.

The learn guide's Arduino page is **stale** — it still names
`ThinkInk_290_Grayscale4_T5`, which is two hardware revisions out of date.

### 4.4 Measured timing

VERIFIED: every `display()` call in mono mode returned **2562–2564 ms**,
identical across panel classes, modes, and content.

This is a **hardcoded delay, not a measurement.** Because `EPD_BUSY` is not
routed on the FeatherWing, the library waits a fixed worst-case interval and
has no idea when the panel actually finished.

The BUSY signal is available on a solder pad on the wing. Wiring it to a spare
RTC-capable GPIO would let the driver poll for real completion and likely cut
awake time substantially. **Not yet done.** Worth revisiting during power
optimization.

### 4.5 Refresh frequency limit — HARD CONSTRAINT

**Do not refresh the display more than once per 180 seconds.** Adafruit warns
this may permanently damage the panel. Repeated rapid cycling causes thermal
and electrical stress and can produce permanent image retention.

Consequences for code:

- **Never put `display.display()` in a `loop()` with a short delay.** Several
  Adafruit example sketches do exactly this; they are wiring smoke-tests, not
  templates.
- All display work belongs in `setup()` or behind an enforced cooldown.
- Button presses must be rate-limited (see §7).
- Normal operation is ~365 refreshes/year, far below any lifetime limit. The
  constraint bites during _development_, not in production.

### 4.6 Drawing bitmaps

Use the public GFX API, **not** a `memcpy` into the framebuffer. The internal
buffer layout is library-private (two planes, inversion flags, `_xram_offset`)
and varies between panel classes.

```cpp
display.clearBuffer();
display.drawBitmap(0, 0, buf, 296, 128, EPD_BLACK);
display.display();
```

Bitmap format: **296 / 8 = 37 bytes per row exactly** (no padding),
37 x 128 = **4,736 bytes per image**. MSB = leftmost pixel, 1 = black,
row-major, top to bottom. This matches `drawBitmap()`'s expected layout.

GFX has both PROGMEM and RAM overloads of `drawBitmap`. The RAM
overload (`uint8_t *bitmap`) is the one needed here.

---

## 5. SPI Bus Sharing — VERIFIED HAZARD

The eInk controller, the on-wing SPI SRAM, and the microSD socket **share
MOSI/MISO/SCK**. Chip select is the only thing keeping them apart.

**Observed failure:** with `SRAM_CS 6` and a microSD card inserted, the display
rendered with vertical banding. Setting `SRAM_CS -1` eliminated it completely.

**Cause:** with `SRAM_CS 6`, the framebuffer lives in the external SRAM and is
read back over SPI during `display()`. `SD_CS` (pin 5) was never driven, so an
inserted card floated on a shared bus and could contend on MISO during those
reads. Corrupted bytes in a row-packed framebuffer appear as vertical bands.

**Resolution: use `SRAM_CS -1`.** The ESP32-S3 has ample RAM, the framebuffer
is then never on the SPI bus at all, and `drawPixel()` becomes a memory write
instead of an SPI transaction (also faster).

**General rule for this project: every device on the shared SPI bus must be
explicitly deselected.** When adding SD support, ensure `SD_CS` is driven HIGH
when not in use and that the SD library releases the bus before `display()`.

**VERIFIED: the SD card and the panel coexist.** The firmware drives all three
chip selects HIGH (EPD 9, SD 5, on-wing SRAM 6) before any SPI traffic. For
each poem it mounts the card, reads the file, and calls `SD.end()` before the
panel is driven. All 11 test poems read back with matching CRC32s and rendered
correctly.

---

## 6. RTC (DS3231)

- I²C via STEMMA QT. **STEMMA QT carries I²C only** — the SQW/INT pin is on the
  0.1" header and must be wired separately.
- Temperature-compensated, ~±2ppm (about a minute per year).
- **Requires a CR1220 coin cell** for backup across power loss. Not included
  with the board. VERIFIED: with USB and LiPo both unplugged for about two
  days, the clock came back to the second.
- The time is set with `tools/set_clock/` (sketch) and `tools/set_clock.py`
  (laptop), never by the poem firmware. Local time; daylight saving is ignored.
- Chosen over the ESP32's internal timer because the Feather ESP32-S3 likely
  lacks a 32.768 kHz crystal, leaving an uncompensated RC oscillator with
  drift plausibly in the 0.1–1%/day range.

### Setup gotchas (classic DS3231 traps)

1. **`writeSqwPinMode(DS3231_OFF)`** is required to make the SQW/INT pin act as
   an alarm interrupt rather than a square-wave output.
2. **`clearAlarm(1)` must be called after every wake.** If the alarm flag is
   not cleared, INT stays LOW and the ESP32 wakes immediately in a loop.
3. **SQW is open-drain** and needs a pull-up. **VERIFIED: the Adafruit DS3231
   STEMMA QT breakout has no pull-up on SQW** (the pin reads LOW against the
   S3's internal pull-down). The wire to A0 is verified with an alarm. A 10k
   pull-up to 3.3V is required. VERIFIED: the 10k is fitted and holds SQW
   HIGH; A0 still follows an alarm low and back.
4. Setting the time from `__DATE__`/`__TIME__` uses _compile_ time, not upload
   time — expect a 10–30 second offset. Acceptable for a daily device.
5. **Check for an always-on power LED** on the breakout. A continuous few mA
   would dominate the power budget; the DS3231 itself draws tens of µA.

### Poem index derivation

The displayed poem is a **pure function of the date**, not an incrementing
counter:

```
index = (days since EPOCH_DATE) % poem_count
```

This is drift-free, survives missed wakes, and resumes correctly if the device
is powered off for a period.

`POEM_CHANGE_HOUR` should be a `#define` (recommended: 4, i.e. 4am — nobody is
watching, avoids changeover while reading).

IMPLEMENTED and VERIFIED (by setting test times with `set_clock.py --at`):

- `EPOCH_DATE` is **25 Dec 2026**, and the change hour is 4. Both are
  `constexpr` constants in `poma/src/PoemCalendar.h` rather than `#define`s.
- Before the start date the day number is 0, so the device shows poem 1.
- After the last poem the index wraps to poem 1.
- The day the view was saved on is stored in NVS with it. The first boot of a
  new day resets the view to today's poem, which also covers a missed alarm or
  a power cut over 4am.
- The daily alarm (alarm 1, hours/minutes/seconds match) is re-armed at every
  boot, which also clears an alarm that went off unseen. When it goes off, the
  new poem is shown as soon as the cooldown allows; an alarm is never dropped.

---

## 7. Buttons, Sleep, and UI Behavior

### Button map

| Button | GPIO | Action          |
| ------ | ---- | --------------- |
| A      | 11   | Next poem       |
| B      | 12   | Return to today |
| C      | 13   | Previous poem   |

### State model

Two values. `daily_index` is derived from the RTC date (§6). `view_index`
persists in NVS.

| Event             | Effect                                          |
| ----------------- | ----------------------------------------------- |
| RTC alarm (daily) | `view_index = daily_index`, refresh             |
| Button A          | `view_index++` (ceiling `daily_index`), refresh |
| Button B          | `view_index = daily_index`, refresh             |
| Button C          | `view_index--` (floor 0), refresh               |

The ceiling prevents peeking at future poems. The daily alarm always returns
to today's poem, so the device self-heals if left on an old one.

### Design principles

- **No menus.** Each menu step costs a full refresh (2.5s + lifetime budget).
  One button press = one direct action = at most one refresh.
- **No "new poem available" notification.** Displaying a badge costs exactly
  the same refresh as displaying the poem itself, so it is strictly worse.
  On the panel there is no such thing as a cheap visual hint. The one
  exception is the busy light below, which costs no refresh.
- **Battery indicator is drawn inline** in the poem layout — no button, no
  extra refresh. The Feather's MAX17048 (I²C 0x36) is read before each refresh,
  so the glyph is a snapshot: it shows the charge at the last refresh and can
  be up to a day old. An empty outline means under 10%.
- **Busy light.** The Feather's NeoPixel is dim red while the 180s cooldown is
  running (a press would be dropped) and dark otherwise. It is lit during the
  cooldown rather than when ready because the device is ready almost all day,
  and the light should be dark for almost all of it.
- Deep browsing is not viable: the 180s cooldown means 5 presses = 15 minutes.
  Browsing is realistically for "what was yesterday's?"

### Deep sleep wake configuration

All four wake sources (3 buttons + SQW) are active-LOW and RTC-capable, so
they share one mask:

```cpp
esp_sleep_enable_ext1_wakeup_io(mask, ESP_EXT1_WAKEUP_ANY_LOW);
```

**TRAP: internal pullups and pulldowns do not work when RTC peripherals are
powered down**, which is the deep-sleep default. Either keep the domain
powered (`esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON)`,
costs µA) or rely on ESP-IDF's automatic HOLD on wakeup IOs. **Verify by
measurement over hours, not seconds** — this fails intermittently.
Three external 10k pull-ups solve it permanently if flaky.

**VERIFIED: the FeatherWing has no external pull-ups on A/B/C** (all three
read LOW against the S3's internal pull-down). Internal pull-ups will be tried
first; external 10k only if the soak test shows false or missed wakes. SQW
already has its external 10k (§6).

**VERIFIED (`tools/sleep_test/`, step 4a): all four pins wake the board** from
deep sleep, and `esp_sleep_get_ext1_wakeup_status()` names the right one. A/B/C
use the internal pull-ups (`rtc_gpio_pullup_en`) with the RTC peripheral
domain kept on; SQW uses only its external 10k. No unexplained wakes in about
7 minutes. That is seconds-scale evidence; the hours-long check is still owed.
Before sleeping, wait until no button is held: ext1 wakes on any LOW pin, so a
held button wakes the board straight away.

**VERIFIED: what survives deep sleep.** A wake is effectively a reboot:
`setup()` runs again and RAM is lost. `esp_timer_get_time()` and `millis()`
**restart from zero** at every wake. `gettimeofday()` **keeps counting** (it
runs on the RTC timer). `RTC_DATA_ATTR` variables, NVS and the DS3231 survive.

**VERIFIED: the NeoPixel can stay lit through deep sleep.** Hold its power
pin (GPIO 21, RTC-capable) and its data pin (GPIO 33, digital) with
`gpio_hold_en()`, plus `gpio_deep_sleep_hold_en()` for the digital pad.
Release the holds after waking, once the pins are back in a known state.

### Refresh cooldown

**IMPLEMENTED and VERIFIED (step 4b): the board stays awake for the cooldown.** After a refresh
the board stays awake for the full 180s with the busy light on, handling
presses and the 4am alarm exactly as the always-awake firmware does. Then it
turns the light off and sleeps. Because sleep only ever starts after the
cooldown is over:

- **nothing about the cooldown has to survive sleep**, and a wake from deep
  sleep may refresh at once;
- a **cold start** (power-on or reset) still counts as a refresh, because the
  board cannot know when the panel last changed, so it waits 180s first;
- a too-soon press is dropped while awake, as before. Feedback on the panel
  would itself cost a refresh, so the busy light is the feedback: lit means a
  press will be dropped.

The cost is about 3 minutes awake per refresh. That is unmeasured, estimated
at ~1.5 mAh per refresh, roughly halving battery life compared with the
alternative below. Accepted for now: the device will be charged regularly.

What woke the board decides what happens (`esp_sleep_get_wakeup_cause()`):

| Wake                         | Effect                                                          |
| ---------------------------- | --------------------------------------------------------------- |
| Cold start (power-on, reset) | wait 180s, refresh, stay awake 180s, sleep                      |
| 4am alarm (SQW)              | new day's poem at once, stay awake 180s, sleep                  |
| Button A / B / C             | that button's action at once: the waking press **is** the press |
| Button with nothing to do    | no refresh, straight back to sleep                              |
| Error already on the panel   | no refresh, straight back to sleep; each wake retries the card  |

VERIFIED with test times: a cold start, then the alarm waking the board at
04:00:01, then C, C, A, B and A from sleep. Each press moved the view as
expected, and a press during the cooldown was dropped. The panel refreshes
normally after a deep-sleep wake. Two details: a button is usually still held
when `setup()` runs, so `Buttons` takes its starting state from the pins
rather than counting that press twice; and the board does not sleep while a
button is held, because ext1 would wake it again at once.

**Uploading to a sleeping board.** A sleeping board has no USB port, so an
upload fails with "port busy or doesn't exist". Wake it first: press
**RESET** (a cold start stays awake for about 6 minutes), or hold **BOOT**,
press RESET and release BOOT to wait in the bootloader indefinitely (press
RESET again after the upload).

**Development only:** each boot waits up to 4s (`SERIAL_WAIT_MS` in
`PoemApp.cpp`) for a serial monitor. With no computer attached that is pure
delay on every wake. **Set it to 0 for the finished device.**

#### Power optimization for later: sleep through the cooldown ("Option 2")

Not implemented. If battery life needs to improve, sleep straight after each
refresh instead:

1. After the refresh, store its time in RTC slow memory as **DS3231 seconds**
   (`RTC_DATA_ATTR uint32_t last_refresh_unix`). Use the DS3231, not
   `esp_timer` (it restarts at wake). `gettimeofday()` would also survive, but
   it runs on the internal RC oscillator, whose accuracy over 180s is
   unmeasured, and this timestamp protects the panel.
2. Leave the busy light lit through the sleep, holding the NeoPixel's pins
   (verified above), and arm a **timer wake** for the end of the cooldown plus
   a second or two, as well as ext1.
3. On every wake, read the DS3231 and compare it with `last_refresh_unix`:
   - **timer wake, cooldown over:** turn the light off, release the holds,
     power the NeoPixel down, sleep;
   - **button wake, cooldown running:** drop the press, sleep again with the
     timer re-armed for the time left;
   - **alarm wake, cooldown running:** must not be dropped. Remember it in RTC
     memory and refresh at the timer wake;
   - **cold start:** `RTC_DATA_ATTR` is zero, which means unknown, so wait 180s
     as now.
4. Expected saving: the board is awake for a few seconds per refresh instead
   of ~3 minutes.

---

## 8. Storage and Failure Behavior

- **SD card is strictly read-only.** All mutable state lives in ESP32 NVS
  (Arduino `Preferences` library). This removes write corruption, mid-write
  brownouts, and filesystem repair from the failure surface.
- Poems: `poems/001.bin` … `poems/NNN.bin`, 4,736 bytes each. ~1.7 MB per year.
- File count is determined at boot.

### Failure handling

- On failure (no card, missing directory, missing file, wrong file size):
  render a minimal single-line GFX error screen and record it in NVS. If it is
  already recorded, sleep without refreshing — one error refresh, not a loop.
  IMPLEMENTED and VERIFIED: the firmware stores the error message itself (key
  `error`), not a bare flag, so a different failure replaces a stale message.
  The record is written after the refresh and cleared when a poem is shown.
  The 180 s cooldown and the battery cutoff apply to the error screen too.
- **Check battery voltage before any refresh.** Below ~3.4V, skip the refresh
  and sleep. A brownout mid-waveform freezes particles in transit, leaving a
  corrupted image until the next successful refresh. IMPLEMENTED and VERIFIED
  (tested by raising the cutoff above the battery voltage): the cutoff is
  3400 mV, read from the MAX17048. If the gauge does not answer, the
  refresh goes ahead without a battery glyph — the gauge may be silent with no
  battery connected, and the device is then on USB power.
- Because e-paper is bistable, "do nothing" leaves the last good poem visible
  indefinitely. The device degrades into a static page rather than a corrupted
  one. **Design for this — it is the best property of the technology.**

---

## 9. Mental Model: Where Problems Live

Three layers. Knowing which one a symptom belongs to tells you where to look.

| Layer                               | Responsibility                                    | Symptom signature                                 |
| ----------------------------------- | ------------------------------------------------- | ------------------------------------------------- |
| `Adafruit_GFX`                      | coordinates, text, shapes                         | wrong position or size                            |
| `Adafruit_EPD` / `Adafruit_SSD1680` | framebuffer, SPI transport, `display()`           | corruption, shifts, missing data                  |
| `ThinkInk_*` panel class            | init sequence, waveform LUT, RAM offset, polarity | speckle, inversion, wrong gray levels, 8px strips |

"Content is correct but rendering quality is wrong" is the panel-class
signature.

### What `display()` actually does

1. Power up — reset (software reset here, since `EPD_RESET` is -1), then
   register writes: driver output control, data entry mode, border waveform,
   temperature sensor source, waveform LUT if the class supplies one.
2. Set RAM window and address counter.
3. Write RAM — `EPD_DC` LOW for the command byte, HIGH for the data stream;
   the framebuffer goes out over SPI (~4.7 KB, single-digit ms).
4. Trigger update — charge pump on, waveform clocked out through source/gate
   drivers. **This is where all the time and current go.**
5. Wait for busy — polls the BUSY pin, or (here) sleeps a fixed delay.
6. Power down — **does not happen with this wiring.** `display()` defaults to
   `sleep = false`, so the controller is left as it is after the refresh.
   `display(true)` calls `powerDown()`, but the driver only sends the
   deep-sleep command when it has a reset pin to wake the controller with.
   With `EPD_RESET` at -1 it sends a software reset instead (Adafruit_EPD
   4.6.13, `Adafruit_SSD1680::powerDown()`). Read from source; the controller's
   idle current afterwards is unmeasured.

---

## 10. Open Items / To Verify

| Item                                                   | Status                                |
| ------------------------------------------------------ | ------------------------------------- |
| `A0` → GPIO 18 mapping on ESP32-S3 Feather             | VERIFIED                              |
| `SD_CS` = 5 correct on this board                      | VERIFIED                              |
| SD + EPD coexisting while both in active use           | VERIFIED                              |
| Deep-sleep wake with `EPD_RESET` tied to Feather reset | VERIFIED: panel refreshes after wake  |
| Pull-up behavior on wake pins during deep sleep        | UNTESTED — measure over hours         |
| External pull-ups on the wing's buttons                | VERIFIED absent — internal used first |
| `esp_timer_get_time()` persistence across deep sleep   | VERIFIED: restarts at wake            |
| SQW pull-up present on Adafruit DS3231 breakout        | Absent; external 10k fitted, VERIFIED |
| Actual deep-sleep current                              | UNMEASURED                            |
| `drawBitmap` RAM vs PROGMEM overload                   | VERIFIED                              |
| Wiring the BUSY pad to reduce awake time               | NOT DONE — optimization               |
| Panel controller not powered down after `display()`    | UNMEASURED — see §9, Session 2        |
| SD card idle current (no power switch on the wing)     | UNMEASURED — Session 2                |
| NeoPixel power (GPIO 21) off during deep sleep         | DONE (held LOW); current unmeasured   |
| Busy light switched off 180s after a refresh           | VERIFIED: stay awake for it (§7)      |
| NeoPixel held lit through deep sleep                   | VERIFIED                              |
| Sleep through the cooldown ("Option 2", §7)            | NOT DONE — power optimization         |
| MAX17048 percent reported at the 3.4V cutoff           | UNMEASURED                            |

---

## 11. Content Constraint

**Poems:** private repo, personal one-off gift, not for distribution.
Public-domain poems come from Project Gutenberg; poems still in copyright are
typed or pasted in by the owner from their own sources, never scraped.
**Keep this repo private.**

New poems go in `poems_inbox/` and are added with `tools/add_poems.py`, which
appends them to `poems_src/` (`NNNN-author-slug.txt`), refuses any that do not
fit, and orders them so no author shows two days running. Never renumber or
reorder `poems_src/`: the device shows poem `day % count`, so only appending
keeps earlier poems on their days.
