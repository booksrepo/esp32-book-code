/*
  Chapter 6, Stage 3: Safe OTA design
  - Wi-Fi and OTA start FIRST, before the risky application code
  - A boot counter detects crash loops
  - After 3 failed boots, the device enters SAFE MODE: only Wi-Fi and OTA
  - A successful OTA update resets the counter
*/

#include <WiFi.h>
#include <ESPmDNS.h>
#include <ArduinoOTA.h>
#include <Preferences.h>
#include "config.h"

const char *FIRMWARE_VERSION = "1.0.0";
const char *HOSTNAME = "esp32-safe";

const int ledPin = 2;
const int outputPin = 26;                          // Stands in for a relay, pump or similar
const unsigned long HEALTHY_AFTER_MS = 60000;      // Declare the boot healthy after 60 s
const uint8_t MAX_BOOT_ATTEMPTS = 3;

Preferences prefs;
bool safeMode = false;
bool healthyDeclared = false;

void allOutputsOff() {
  digitalWrite(outputPin, LOW);
  digitalWrite(ledPin, LOW);
}

// ---------- OTA ----------
void startWiFiAndOta() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);              // Do not block: keep going while it connects

  ArduinoOTA.setHostname(HOSTNAME);
  ArduinoOTA.setPassword(OTA_PASSWORD);

  ArduinoOTA.onStart([]() {
    allOutputsOff();
    Serial.println("OTA starting...");
  });
  ArduinoOTA.onEnd([]() {
    prefs.putUChar("boots", 0);                      // A new version deserves a fresh start
    Serial.println("\nOTA finished.");
  });
  ArduinoOTA.onError([](ota_error_t e) { Serial.printf("OTA error %u\n", e); });

  ArduinoOTA.begin();
}

// ---------- The risky part: your real program ----------
void applicationSetup() {
  pinMode(outputPin, OUTPUT);
  digitalWrite(outputPin, LOW);
  Serial.println("Application started.");
}

void applicationLoop() {
  // Blink once a second: the normal application
  digitalWrite(ledPin, (millis() / 500) % 2);

  // For testing: type 'c' in the Serial Monitor to simulate a crash
  if (Serial.available() && Serial.read() == 'c') {
    Serial.println("Simulating a crash...");
    delay(100);
    abort();                                         // Forces a panic and a restart
  }
}

// ---------- Safe mode ----------
void safeModeLoop() {
  // Rapid triple-flash: the device is in safe mode, waiting for new firmware
  unsigned long t = millis() % 2000;
  bool on = (t < 100) || (t > 250 && t < 350) || (t > 500 && t < 600);
  digitalWrite(ledPin, on);
}

void setup() {
  Serial.begin(115200);
  delay(500);
  pinMode(ledPin, OUTPUT);
  pinMode(outputPin, OUTPUT);
  digitalWrite(outputPin, LOW);                      // Safe boot: output off

  Serial.printf("\nFirmware %s, built %s %s\n", FIRMWARE_VERSION, __DATE__, __TIME__);

  // ----- Count this boot -----
  prefs.begin("boot", false);
  uint8_t attempts = prefs.getUChar("boots", 0) + 1;
  prefs.putUChar("boots", attempts);
  Serial.printf("Boot attempt %u of %u before safe mode\n", attempts, MAX_BOOT_ATTEMPTS);

  // ----- OTA FIRST, before anything that might crash -----
  startWiFiAndOta();

  if (attempts >= MAX_BOOT_ATTEMPTS) {
    safeMode = true;
    Serial.println("*** SAFE MODE: the application has failed to run. Waiting for new firmware. ***");
    return;                                          // The application never starts
  }

  applicationSetup();
}

void loop() {
  ArduinoOTA.handle();                               // OTA is always serviced

  if (safeMode) {
    safeModeLoop();
    return;
  }

  applicationLoop();

  // After a minute of running without a crash, this boot counts as healthy
  if (!healthyDeclared && millis() > HEALTHY_AFTER_MS) {
    healthyDeclared = true;
    prefs.putUChar("boots", 0);
    Serial.println("Boot declared healthy.");
  }
}
