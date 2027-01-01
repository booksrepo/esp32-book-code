/*
  Project 8, Stage 1: Weather API
  Reads a DHT22 and serves the latest values as JSON at /api/current.
*/

#include <WiFi.h>
#include <WebServer.h>
#include "DHT.h"
#include "config.h"

#define DHTPIN 4
#define DHTTYPE DHT22

const unsigned long sensorInterval = 2500;   // Read the sensor every 2.5 seconds

DHT dht(DHTPIN, DHTTYPE);
WebServer server(80);

float currentTemp = NAN;
float currentHum = NAN;
unsigned long lastSensorRead = 0;

void readSensor() {
  float h = dht.readHumidity();
  float t = dht.readTemperature();

  if (isnan(h) || isnan(t)) {
    Serial.println("Sensor read failed.");
    return;   // Keep the previous values
  }

  currentTemp = t;
  currentHum = h;
  Serial.printf("Temp: %.1f C   Humidity: %.1f %%\n", t, h);
}

void handleCurrent() {
  String json = "{";
  if (isnan(currentTemp)) {
    json += "\"valid\":false";
  } else {
    json += "\"valid\":true";
    json += ",\"temp\":" + String(currentTemp, 1);
    json += ",\"hum\":" + String(currentHum, 1);
  }
  json += "}";

  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", json);
}

void setup() {
  Serial.begin(115200);
  dht.begin();

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Connecting");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();
  Serial.print("Try: http://");
  Serial.print(WiFi.localIP());
  Serial.println("/api/current");

  server.on("/api/current", handleCurrent);
  server.begin();
}

void loop() {
  server.handleClient();

  unsigned long now = millis();
  if (now - lastSensorRead >= sensorInterval) {
    lastSensorRead = now;
    readSensor();
  }
}
