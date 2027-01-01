/*
  Project 15, Stage 1: Clock
  Connects to Wi-Fi, syncs with an NTP server, and prints the local time.
*/

#include <WiFi.h>
#include <time.h>
#include "config.h"

unsigned long lastPrint = 0;

void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.print("Connecting to Wi-Fi");
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println(" connected.");

  // Start the background time sync, with our time zone
  configTzTime(TIMEZONE, "pool.ntp.org", "time.nist.gov");

  Serial.print("Waiting for the time");
  struct tm timeInfo;
  while (!getLocalTime(&timeInfo, 1000)) {   // Waits up to 1 s per try
    Serial.print(".");
  }
  Serial.println(" got it!");
}

void loop() {
  unsigned long now = millis();
  if (now - lastPrint >= 1000) {
    lastPrint = now;

    time_t epoch = time(nullptr);   // Seconds since 1970, UTC

    struct tm local;
    localtime_r(&epoch, &local);    // Convert to local time

    char text[64];
    strftime(text, sizeof(text), "%A %d %B %Y, %H:%M:%S", &local);

    Serial.printf("%s   (Unix time %lld, DST %s, weekday %d)\n",
                  text, (long long)epoch,
                  local.tm_isdst > 0 ? "on" : "off", local.tm_wday);
  }
}
