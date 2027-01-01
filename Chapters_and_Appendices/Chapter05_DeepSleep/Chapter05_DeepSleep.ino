/*
  Chapter 5: Deep Sleep Basics
  Wakes every 10 seconds, or when a button on GPIO 27 pulls the pin LOW,
  prints why it woke up, and goes back to sleep.
  The button needs an EXTERNAL 10 kOhm pull-up to 3.3V on GPIO 27.
*/

#include <esp_sleep.h>

RTC_DATA_ATTR int bootCount = 0;   // Lives in RTC memory: survives deep sleep

void printWakeReason() {
  switch (esp_sleep_get_wakeup_cause()) {
    case ESP_SLEEP_WAKEUP_TIMER:     Serial.println("Woke up: timer");              break;
    case ESP_SLEEP_WAKEUP_EXT0:      Serial.println("Woke up: button (ext0)");      break;
    case ESP_SLEEP_WAKEUP_EXT1:      Serial.println("Woke up: pins (ext1)");        break;
    case ESP_SLEEP_WAKEUP_TOUCHPAD:  Serial.println("Woke up: touch");              break;
    default:                         Serial.println("Not a deep sleep wake-up: power on or reset"); break;
  }
}

void setup() {
  Serial.begin(115200);
  delay(500);

  bootCount++;
  Serial.printf("\nWake-up number %d\n", bootCount);
  printWakeReason();

  // ----- Do the work here: read a sensor, send a message... -----
  Serial.println("Doing the work...");
  delay(1000);

  // ----- Prepare to sleep -----
  esp_sleep_enable_timer_wakeup(10ULL * 1000000ULL);   // 10 seconds, in microseconds
  esp_sleep_enable_ext0_wakeup(GPIO_NUM_27, 0);        // Wake when GPIO 27 goes LOW

  Serial.println("Going to sleep...");
  Serial.flush();                                      // Let the text finish sending
  esp_deep_sleep_start();                              // Never returns
}

void loop() {
  // Never reached: the board sleeps at the end of setup()
}
