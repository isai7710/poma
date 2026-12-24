#include "DeepSleep.h"

#include <driver/rtc_io.h>
#include <esp_sleep.h>

DeepSleep::DeepSleep(uint8_t pinA, uint8_t pinB, uint8_t pinC, uint8_t alarmPin)
  : pinA_(pinA), pinB_(pinB), pinC_(pinC), alarmPin_(alarmPin) {}

WakeCause DeepSleep::wakeCause() const {
  if (esp_sleep_get_wakeup_cause() != ESP_SLEEP_WAKEUP_EXT1) return WakeCause::ColdStart;

  uint64_t pins = esp_sleep_get_ext1_wakeup_status();
  if (pins & (1ULL << alarmPin_)) return WakeCause::Alarm;
  if (pins & (1ULL << pinA_)) return WakeCause::ButtonA;
  if (pins & (1ULL << pinB_)) return WakeCause::ButtonB;
  if (pins & (1ULL << pinC_)) return WakeCause::ButtonC;
  return WakeCause::ColdStart;  // ext1 with no pin recorded: treat as unknown
}

void DeepSleep::sleep(bool withAlarm) {
  // HARDWARE.md §7 trap: without this, the internal pull-ups switch off in
  // deep sleep and the button pins float. Costs a few uA.
  esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);

  uint64_t mask = 0;
  for (uint8_t pin : {pinA_, pinB_, pinC_}) {
    rtc_gpio_pullup_en((gpio_num_t)pin);
    rtc_gpio_pulldown_dis((gpio_num_t)pin);
    mask |= 1ULL << pin;
  }
  if (withAlarm) {
    rtc_gpio_pullup_dis((gpio_num_t)alarmPin_);  // the external 10k does this
    rtc_gpio_pulldown_dis((gpio_num_t)alarmPin_);
    mask |= 1ULL << alarmPin_;
  }

  esp_sleep_enable_ext1_wakeup_io(mask, ESP_EXT1_WAKEUP_ANY_LOW);
  esp_deep_sleep_start();
}
