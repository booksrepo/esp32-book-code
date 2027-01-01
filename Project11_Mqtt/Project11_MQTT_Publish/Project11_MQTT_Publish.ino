/*
  Project 11, Stage 2: MQTT Publish
  Reads a DHT22 and publishes the values to an MQTT broker.
*/

#include <WiFi.h>
#include <PubSubClient.h>
#include "DHT.h"
#include "config.h"

#define DHTPIN 4
#define DHTTYPE DHT22

#define TOPIC_TEMP "home/livingroom/temperature"
#define TOPIC_HUM  "home/livingroom/humidity"

const unsigned long publishInterval = 10000;   // Every 10 seconds

DHT dht(DHTPIN, DHTTYPE);
WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);

unsigned long lastPublish = 0;

void connectWiFi() {
  Serial.print("Connecting to Wi-Fi");
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println(" connected.");
}

void connectMqtt() {
  String clientId = "esp32-livingroom-" + String((uint32_t)ESP.getEfuseMac(), HEX);

  while (!mqtt.connected()) {
    Serial.print("Connecting to MQTT broker...");
    if (mqtt.connect(clientId.c_str(), MQTT_USER, MQTT_PASSWORD)) {
      Serial.println(" connected.");
    } else {
      Serial.printf(" failed (state %d). Retrying in 5 seconds.\n", mqtt.state());
      delay(5000);
    }
  }
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  dht.begin();

  connectWiFi();
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  connectMqtt();
}

void loop() {
  if (!mqtt.connected()) {
    connectMqtt();
  }
  mqtt.loop();   // Keeps the connection alive. Call it often.

  unsigned long now = millis();
  if (now - lastPublish >= publishInterval) {
    lastPublish = now;

    float h = dht.readHumidity();
    float t = dht.readTemperature();

    if (isnan(h) || isnan(t)) {
      Serial.println("Sensor read failed.");
      return;
    }

    char tempText[16];
    char humText[16];
    snprintf(tempText, sizeof(tempText), "%.1f", t);
    snprintf(humText, sizeof(humText), "%.1f", h);

    mqtt.publish(TOPIC_TEMP, tempText);
    mqtt.publish(TOPIC_HUM, humText);

    Serial.printf("Published: %s C, %s %%\n", tempText, humText);
  }
}
