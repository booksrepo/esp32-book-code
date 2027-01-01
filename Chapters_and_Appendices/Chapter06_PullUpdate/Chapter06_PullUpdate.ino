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

#include <HTTPClient.h>
#include <HTTPUpdate.h>

const char *VERSION_URL  = "http://192.168.1.60:8000/version.txt";
const char *FIRMWARE_URL = "http://192.168.1.60:8000/firmware.bin";
const unsigned long UPDATE_CHECK_MS = 6UL * 3600UL * 1000UL;   // Every 6 hours

// Is "remote" a higher version than "local"? Both look like "1.2.3"
bool isNewer(String remote, String local) {
  int r[3] = {0, 0, 0}, l[3] = {0, 0, 0};
  sscanf(remote.c_str(), "%d.%d.%d", &r[0], &r[1], &r[2]);
  sscanf(local.c_str(),  "%d.%d.%d", &l[0], &l[1], &l[2]);
  for (int i = 0; i < 3; i++) {
    if (r[i] > l[i]) return true;
    if (r[i] < l[i]) return false;
  }
  return false;
}

// A hook for YOUR rules: never update while something important is happening
bool safeToUpdateNow() {
  // return !pumpRunning && !doorUnlocked && ...;
  return true;
}

void checkForUpdate() {
  if (WiFi.status() != WL_CONNECTED || !safeToUpdateNow()) return;

  // 1. Ask for the newest version number
  WiFiClient client;
  HTTPClient http;
  http.setConnectTimeout(5000);
  http.setTimeout(5000);
  if (!http.begin(client, VERSION_URL)) return;
  int code = http.GET();
  String remote = (code == 200) ? http.getString() : "";
  http.end();
  remote.trim();

  if (remote.length() == 0) { Serial.println("Update check: no answer."); return; }
  Serial.printf("Update check: running %s, server has %s\n", FIRMWARE_VERSION, remote.c_str());
  if (!isNewer(remote, FIRMWARE_VERSION)) return;

  // 2. Download and install it
  Serial.println("A newer version exists. Updating...");
  allOutputsOff();                                       // Safe state first

  WiFiClient updateClient;
  httpUpdate.rebootOnUpdate(false);
  t_httpUpdate_return result = httpUpdate.update(updateClient, FIRMWARE_URL);

  switch (result) {
    case HTTP_UPDATE_FAILED:
      Serial.printf("Update failed (%d): %s\n", httpUpdate.getLastError(),
                    httpUpdate.getLastErrorString().c_str());
      break;
    case HTTP_UPDATE_NO_UPDATES:
      Serial.println("No update available.");
      break;
    case HTTP_UPDATE_OK:
      Serial.println("Update installed. Restarting...");
      prefs.putUChar("boots", 0);
      delay(500);
      ESP.restart();
      break;
  }
}

// In loop():
//   static unsigned long lastCheck = 0;
//   if (millis() - lastCheck > UPDATE_CHECK_MS) { lastCheck = millis(); checkForUpdate(); }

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
  static unsigned long lastCheck = 0;
  if (millis() - lastCheck > UPDATE_CHECK_MS) { lastCheck = millis(); checkForUpdate(); }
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
