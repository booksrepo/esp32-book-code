/*
  Project 7, Stage 1: Wi-Fi Connect
  Connects to your Wi-Fi network and prints the connection details.
*/

#include <WiFi.h>
#include "config.h"

const unsigned long connectTimeout = 20000;   // Give up after 20 seconds

void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.println();
  Serial.print("Connecting to: ");
  Serial.println(WIFI_SSID);

  WiFi.mode(WIFI_STA);                       // Station mode: join an existing network
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  unsigned long startTime = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - startTime < connectTimeout) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("Connected!");
    Serial.print("IP address:    ");
    Serial.println(WiFi.localIP());
    Serial.print("Signal (RSSI): ");
    Serial.print(WiFi.RSSI());
    Serial.println(" dBm");
    Serial.print("MAC address:   ");
    Serial.println(WiFi.macAddress());
  } else {
    Serial.print("Connection failed. Status code: ");
    Serial.println(WiFi.status());
  }
}

void loop() {
  // Nothing to do yet
}
