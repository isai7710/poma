// sleep_test — step 4a: what survives deep sleep, and do the wake pins work?
//
// It never touches the panel or the SD card, so the 180 s rule does not apply.
//
// Boot 1 (power-on or upload):
//   Lights the NeoPixel dim red, holds its power and data pins, records two
//   clocks, and sleeps for 10 s on a timer.
//   You should see: the light stays on through those 10 s.
// Boot 2 (the timer wake):
//   Prints whether each clock kept counting through the sleep, turns the
//   light off, sets a DS3231 alarm about 45 s ahead, and sleeps with ext1
//   armed on A, B, C (internal pull-ups) and SQW (external 10k).
// After that, every wake prints what woke it and sleeps again:
//   "SQW"        the alarm, about 45 s after boot 2 (once)
//   "A", "B", "C" a button press
//   "timer"      nothing happened for 2 minutes (a heartbeat, not a fault)
// Before each sleep it waits for the buttons to be released, because ext1
// wakes on any LOW pin and a held button would wake it straight away.
//
// The USB serial port drops while the board sleeps, so every event is also
// kept in RTC memory and the whole history is printed on each wake.
//
// When done, upload the poem firmware again: it puts the 4 am alarm back.

#include <RTClib.h>
#include <Wire.h>
#include <driver/gpio.h>
#include <driver/rtc_io.h>
#include <esp_sleep.h>
#include <esp_timer.h>
#include <sys/time.h>

const gpio_num_t BTN_A = GPIO_NUM_11;
const gpio_num_t BTN_B = GPIO_NUM_12;
const gpio_num_t BTN_C = GPIO_NUM_13;
const gpio_num_t RTC_SQW = GPIO_NUM_18;
const gpio_num_t NEO_POWER = GPIO_NUM_21;
const gpio_num_t NEO_DATA = GPIO_NUM_33;

const uint64_t FIRST_SLEEP_US = 10ULL * 1000000;   // boot 1: timer only
const uint64_t HEARTBEAT_US = 120ULL * 1000000;    // later: a fallback wake

// RTC slow memory survives deep sleep (but not a reset or power loss).
RTC_DATA_ATTR int bootCount = 0;
RTC_DATA_ATTR int64_t timerBeforeUs = 0;    // esp_timer_get_time() before sleep 1
RTC_DATA_ATTR int64_t todBeforeUs = 0;      // gettimeofday() before sleep 1
RTC_DATA_ATTR char history[16][56];
RTC_DATA_ATTR int historyCount = 0;

RTC_DS3231 rtc;

void remember(const char *event) {
  int slot = historyCount % 16;
  snprintf(history[slot], sizeof history[slot], "%s", event);
  historyCount++;
}

int64_t timeOfDayUs() {
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  return (int64_t)tv.tv_sec * 1000000 + tv.tv_usec;
}

void printHistory() {
  Serial.printf("History (%d events):\n", historyCount);
  int first = historyCount > 16 ? historyCount - 16 : 0;
  for (int i = first; i < historyCount; i++) Serial.printf("  %2d  %s\n", i + 1, history[i % 16]);
}

// Which pins woke us, as text: "A", "B C", "SQW", ...
void describeExt1(char *out, size_t size) {
  uint64_t mask = esp_sleep_get_ext1_wakeup_status();
  out[0] = '\0';
  if (mask & (1ULL << BTN_A)) strlcat(out, "A ", size);
  if (mask & (1ULL << BTN_B)) strlcat(out, "B ", size);
  if (mask & (1ULL << BTN_C)) strlcat(out, "C ", size);
  if (mask & (1ULL << RTC_SQW)) strlcat(out, "SQW ", size);
  if (!out[0]) strlcat(out, "(no pin recorded)", size);
}

void releaseHolds() {
  // Hold is released only after the pins are put back into a known state;
  // see the note on gpio_hold_dis() in driver/gpio.h.
  pinMode(NEO_POWER, OUTPUT);
  digitalWrite(NEO_POWER, HIGH);
  gpio_hold_dis(NEO_POWER);
  gpio_hold_dis(NEO_DATA);
}

void neopixel(uint8_t red) {
  digitalWrite(NEO_POWER, HIGH);
  rgbLedWrite(NEO_DATA, red, 0, 0);
}

void waitForButtonsReleased() {
  for (gpio_num_t pin : {BTN_A, BTN_B, BTN_C}) pinMode(pin, INPUT_PULLUP);
  uint32_t t0 = millis();
  while (!digitalRead(BTN_A) || !digitalRead(BTN_B) || !digitalRead(BTN_C)) {
    if (millis() - t0 > 10000) {
      Serial.println("A button has been LOW for 10 s: stuck, or no pull-up?");
      remember("button stuck LOW at sleep");
      break;
    }
    delay(10);
  }
  delay(50);  // let the contact settle
}

void sleepUntilPinOrHeartbeat() {
  waitForButtonsReleased();

  // HARDWARE.md §7 trap: internal pull-ups need the RTC peripheral domain
  // powered in deep sleep. Keeping it on costs a few uA.
  esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);
  for (gpio_num_t pin : {BTN_A, BTN_B, BTN_C}) {
    rtc_gpio_pullup_en(pin);
    rtc_gpio_pulldown_dis(pin);
  }
  rtc_gpio_pullup_dis(RTC_SQW);  // the external 10k does this one
  rtc_gpio_pulldown_dis(RTC_SQW);

  uint64_t mask = (1ULL << BTN_A) | (1ULL << BTN_B) | (1ULL << BTN_C) | (1ULL << RTC_SQW);
  esp_err_t err = esp_sleep_enable_ext1_wakeup_io(mask, ESP_EXT1_WAKEUP_ANY_LOW);
  if (err != ESP_OK) Serial.printf("ext1 setup failed: %s\n", esp_err_to_name(err));
  esp_sleep_enable_timer_wakeup(HEARTBEAT_US);

  // Light off and its power off, both held through the sleep.
  rgbLedWrite(NEO_DATA, 0, 0, 0);
  digitalWrite(NEO_POWER, LOW);
  gpio_hold_en(NEO_POWER);
  gpio_hold_en(NEO_DATA);
  gpio_deep_sleep_hold_en();

  Serial.println("Sleeping until a button, SQW, or 2 min.\n");
  Serial.flush();
  esp_deep_sleep_start();
}

void setup() {
  bootCount++;
  releaseHolds();

  Serial.begin(115200);
  for (uint32_t t0 = millis(); !Serial && millis() - t0 < 4000;) delay(10);
  Serial.printf("\n--- poma sleep_test, boot %d ---\n", bootCount);

  Wire.begin();
  bool haveRtc = rtc.begin(&Wire);

  char event[56];
  esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();

  if (bootCount == 1) {
    remember("boot 1: power-on, light on, 10 s sleep");
    printHistory();
    neopixel(1);  // the busy light's level
    timerBeforeUs = esp_timer_get_time();
    todBeforeUs = timeOfDayUs();
    Serial.println("Light on. Sleeping 10 s on a timer: the light should stay on.\n");
    Serial.flush();

    esp_sleep_enable_timer_wakeup(FIRST_SLEEP_US);
    gpio_hold_en(NEO_POWER);
    gpio_hold_en(NEO_DATA);
    gpio_deep_sleep_hold_en();
    esp_deep_sleep_start();
  }

  if (bootCount == 2) {
    int64_t timerNowUs = esp_timer_get_time();
    int64_t todNowUs = timeOfDayUs();
    // About 10 s passed in sleep. A clock that kept counting has moved on by
    // that much; one that restarted at boot reads about a second.
    Serial.printf("esp_timer_get_time(): %.1f s before sleep, %.1f s now -> %s\n",
                  timerBeforeUs / 1e6, timerNowUs / 1e6,
                  timerNowUs > timerBeforeUs + 5000000 ? "KEPT COUNTING" : "RESTARTED at wake");
    Serial.printf("gettimeofday():       %.1f s elapsed across the sleep -> %s\n",
                  (todNowUs - todBeforeUs) / 1e6,
                  todNowUs - todBeforeUs > 5000000 ? "KEPT COUNTING" : "RESTARTED at wake");
    snprintf(event, sizeof event, "boot 2: timer %s, tod %s",
             timerNowUs > timerBeforeUs + 5000000 ? "kept" : "reset",
             todNowUs - todBeforeUs > 5000000 ? "kept" : "reset");
    remember(event);

    // One alarm, about 45 s from now, to test SQW as a wake source.
    if (haveRtc) {
      rtc.writeSqwPinMode(DS3231_OFF);
      rtc.disableAlarm(2);
      rtc.clearAlarm(2);
      rtc.clearAlarm(1);
      DateTime at = rtc.now() + TimeSpan(45);
      rtc.setAlarm1(at, DS3231_A1_Hour);
      Serial.printf("SQW alarm set for %02d:%02d:%02d (about 45 s).\n", at.hour(), at.minute(),
                    at.second());
    } else {
      Serial.println("No DS3231: the SQW wake will not be tested.");
    }
    printHistory();
    sleepUntilPinOrHeartbeat();
  }

  // Every later boot: what woke us?
  if (cause == ESP_SLEEP_WAKEUP_EXT1) {
    char pins[24];
    describeExt1(pins, sizeof pins);
    snprintf(event, sizeof event, "boot %d: woken by %s", bootCount, pins);
    if (strstr(pins, "SQW") && haveRtc) {
      rtc.clearAlarm(1);  // otherwise SQW stays LOW and we wake again at once
      rtc.disableAlarm(1);
    }
  } else if (cause == ESP_SLEEP_WAKEUP_TIMER) {
    snprintf(event, sizeof event, "boot %d: timer (nothing pressed)", bootCount);
  } else {
    snprintf(event, sizeof event, "boot %d: other cause %d", bootCount, (int)cause);
  }
  remember(event);
  Serial.println(event);
  printHistory();
  sleepUntilPinOrHeartbeat();
}

void loop() {}
