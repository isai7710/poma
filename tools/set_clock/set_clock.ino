// set_clock — one-off tool: set the DS3231 to the laptop's local time.
//
// The poem firmware never sets the clock itself (a dead coin cell would then
// silently give it a stale date). Instead, upload this sketch, run
//     uv run tools/set_clock.py
// on the laptop, then upload the poem firmware again.
//
// It also checks the two things about the RTC wiring that HARDWARE.md §6
// leaves open: whether the breakout pulls SQW up, and whether the clock had
// lost its time.
//
// This sketch never touches the panel, so the 180 s rule does not apply.
//
// Serial protocol (115200 baud):
//   board -> laptop   "READY"                      once a second until set
//   laptop -> board   "SET 2026-12-21 14:03:00"
//   board -> laptop   the checks, then "OK 2026-12-21 14:03:00" (what the RTC
//                     now reads), then "Done."
// The checks are printed in reply rather than at boot, because the laptop
// usually connects after boot and would miss them.

#include <RTClib.h>
#include <Wire.h>

const uint8_t RTC_SQW = 18;  // A0 on the silkscreen (HARDWARE.md §3)

RTC_DS3231 rtc;
bool rtcFound = false;
bool lostPowerAtBoot = false;

void printTime(const char *label, const DateTime &t) {
  Serial.printf("%s %04d-%02d-%02d %02d:%02d:%02d\n", label, t.year(), t.month(),
                t.day(), t.hour(), t.minute(), t.second());
}

// SQW is open-drain: the DS3231 only ever pulls it low. With the internal
// pull-DOWN on, the pin can only read HIGH if something on the breakout is
// pulling it up harder (the S3's internal pull-down is roughly 45k).
void checkSqwPullUp() {
  // Interrupt mode (no square wave) with both alarms off and cleared, so the
  // DS3231 is not driving the pin at all.
  rtc.writeSqwPinMode(DS3231_OFF);
  rtc.disableAlarm(1);
  rtc.disableAlarm(2);
  rtc.clearAlarm(1);
  rtc.clearAlarm(2);

  pinMode(RTC_SQW, INPUT_PULLDOWN);
  delay(10);
  int high = 0;
  for (int i = 0; i < 50; i++) {
    high += digitalRead(RTC_SQW);
    delay(10);
  }
  pinMode(RTC_SQW, INPUT);

  if (high == 50) {
    Serial.println("SQW pull-up: PRESENT (pin held HIGH against the internal pull-down)");
  } else if (high == 0) {
    Serial.println("SQW pull-up: MISSING (pin LOW against the internal pull-down)");
  } else {
    Serial.printf("SQW pull-up: UNCLEAR (%d of 50 samples HIGH)\n", high);
  }
}

// Is the SQW-to-A0 wire connected? With the S3's internal pull-UP on, make
// the DS3231 pull the line low with an alarm, then let it go. If A0 follows,
// the wire is good, whatever the pull-up check above said.
void checkSqwWire() {
  pinMode(RTC_SQW, INPUT_PULLUP);
  delay(10);
  int idle = digitalRead(RTC_SQW);

  // Alarm 1 in "every second" mode: it fires within one second.
  rtc.setAlarm1(rtc.now(), DS3231_A1_PerSecond);
  int fired = HIGH;
  for (int i = 0; i < 150 && fired == HIGH; i++) {
    delay(10);
    fired = digitalRead(RTC_SQW);
  }

  rtc.disableAlarm(1);
  rtc.clearAlarm(1);
  delay(10);
  int released = digitalRead(RTC_SQW);
  pinMode(RTC_SQW, INPUT);

  Serial.printf("SQW wire: idle %s, alarm %s, cleared %s -> %s\n", idle ? "HIGH" : "LOW",
                fired ? "HIGH" : "LOW", released ? "HIGH" : "LOW",
                (idle && !fired && released) ? "GOOD (A0 follows the DS3231)"
                                             : "NOT FOLLOWING (check the SQW-to-A0 wire)");
}

void setup() {
  Serial.begin(115200);
  for (uint32_t t0 = millis(); !Serial && millis() - t0 < 4000;) delay(10);
  Serial.println("\n--- poma set_clock ---");

  Wire.begin();
  rtcFound = rtc.begin(&Wire);
  // Read now, before anything is written, and reported when asked.
  if (rtcFound) lostPowerAtBoot = rtc.lostPower();
}

void loop() {
  if (!rtcFound) {
    Serial.println("ERROR: no DS3231 at 0x68. Check the STEMMA QT cable.");
    delay(1000);
    return;
  }

  static uint32_t lastReady = 0;
  if (millis() - lastReady >= 1000) {
    lastReady = millis();
    Serial.println("READY");
  }

  if (!Serial.available()) return;
  String line = Serial.readStringUntil('\n');
  line.trim();

  int y, mo, d, h, mi, s;
  if (sscanf(line.c_str(), "SET %d-%d-%d %d:%d:%d", &y, &mo, &d, &h, &mi, &s) != 6) {
    Serial.printf("ERROR: could not parse \"%s\"\n", line.c_str());
    return;
  }

  // Set first, so the time is not held up by the checks.
  DateTime before = rtc.now();
  rtc.adjust(DateTime(y, mo, d, h, mi, s));  // also clears the lost-power flag

  Serial.printf("Lost power before this set: %s\n",
                lostPowerAtBoot ? "YES (expected for a clock never set)" : "no");
  printTime("RTC read before this set:", before);
  checkSqwPullUp();
  checkSqwWire();
  printTime("OK", rtc.now());
  Serial.printf("Lost power: %s\n", rtc.lostPower() ? "YES (set failed?)" : "no");
  Serial.println("Done. Upload the poem firmware again.");
  while (true) delay(1000);  // stop sending READY
}
