/*
  Chapter 6, Stage 1: OTA from the Arduino IDE
  Blinks an LED, and accepts a new sketch over Wi-Fi.
*/

#include <WiFi.h>
#include <ESPmDNS.h>
#include <ArduinoOTA.h>
#include "config.h"

const char *HOSTNAME = "esp32-ota-demo";
const int ledPin = 2;
const unsigned long blinkMs = 1000;     // Change this, and upload again over the air!

// Anything dangerous (pumps, relays, locks) must be switched OFF during an update.
void allOutputsOff() {
  digitalWrite(ledPin, LOW);
  // digitalWrite(pumpPin, LOW);  digitalWrite(relayPin, RELAY_OFF);  ...
}

void setup() {
  Serial.begin(115200);
  delay(500);
  pinMode(ledPin, OUTPUT);

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Connecting to Wi-Fi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();
  Serial.print("IP address: ");
  Serial.println(WiFi.localIP());

  ArduinoOTA.setHostname(HOSTNAME);
  ArduinoOTA.setPassword(OTA_PASSWORD);

  ArduinoOTA.onStart([]() {
    allOutputsOff();                                  // Safe state during the update
    Serial.println("OTA update starting...");
  });
  ArduinoOTA.onEnd([]() {
    Serial.println("\nOTA update finished. Restarting.");
  });
  ArduinoOTA.onProgress([](unsigned int done, unsigned int total) {
    Serial.printf("Progress: %u%%\r", (done * 100) / total);
  });
  ArduinoOTA.onError([](ota_error_t error) {
    Serial.printf("OTA error %u: ", error);
    if (error == OTA_AUTH_ERROR)         Serial.println("authentication failed");
    else if (error == OTA_BEGIN_ERROR)   Serial.println("could not begin (not enough space?)");
    else if (error == OTA_CONNECT_ERROR) Serial.println("connection failed");
    else if (error == OTA_RECEIVE_ERROR) Serial.println("receive failed");
    else if (error == OTA_END_ERROR)     Serial.println("end failed");
  });

  ArduinoOTA.begin();
  Serial.println("OTA ready.");
}

void loop() {
  ArduinoOTA.handle();                                // Must run often

  static unsigned long last = 0;
  if (millis() - last >= blinkMs) {
    last = millis();
    digitalWrite(ledPin, !digitalRead(ledPin));
  }
}
