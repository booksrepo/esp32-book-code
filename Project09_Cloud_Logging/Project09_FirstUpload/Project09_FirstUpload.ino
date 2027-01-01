/*
  Project 9, Stage 2: First Upload
  Reads the DHT22 once and sends the values to ThingSpeak.
*/

#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include "DHT.h"
#include "config.h"

#define DHTPIN 4
#define DHTTYPE DHT22

DHT dht(DHTPIN, DHTTYPE);

// Send one set of readings. Returns true if ThingSpeak accepted them.
bool sendToThingSpeak(float temperature, float humidity, int rssi) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Not connected to Wi-Fi.");
    return false;
  }

  WiFiClientSecure client;
  client.setInsecure();   // Encrypts, but does not verify the server (see the chapter)

  HTTPClient http;
  http.setConnectTimeout(8000);
  http.setTimeout(8000);

  if (!http.begin(client, "https://api.thingspeak.com/update")) {
    Serial.println("Could not start the HTTP request.");
    return false;
  }

  http.addHeader("Content-Type", "application/x-www-form-urlencoded");

  String body = "api_key=" + String(THINGSPEAK_WRITE_KEY);
  body += "&field1=" + String(temperature, 1);
  body += "&field2=" + String(humidity, 1);
  body += "&field3=" + String(rssi);

  int httpCode = http.POST(body);
  String response = http.getString();
  http.end();

  Serial.print("HTTP status: ");
  Serial.println(httpCode);
  Serial.print("Server reply: ");
  Serial.println(response);

  // Success means HTTP 200 AND an entry number greater than zero
  return (httpCode == 200 && response.toInt() > 0);
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  dht.begin();

  Serial.print("Connecting to Wi-Fi");
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println(" connected.");

  delay(2500);   // Let the DHT22 settle before the first read

  float humidity = dht.readHumidity();
  float temperature = dht.readTemperature();

  if (isnan(humidity) || isnan(temperature)) {
    Serial.println("Sensor read failed. Nothing sent.");
    return;
  }

  Serial.printf("Temperature: %.1f C   Humidity: %.1f %%\n", temperature, humidity);

  if (sendToThingSpeak(temperature, humidity, WiFi.RSSI())) {
    Serial.println("Upload successful! Check your channel.");
  } else {
    Serial.println("Upload failed.");
  }
}

void loop() {
  // Nothing here: this sketch uploads once.
}
