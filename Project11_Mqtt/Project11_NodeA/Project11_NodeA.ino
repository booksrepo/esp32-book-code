/*
  Project 11, Stage 3: Node A (Living Room)
  Publishes temperature and humidity, controls a light via MQTT,
  reports its availability, and recovers from connection problems.
*/

#include <WiFi.h>
#include <PubSubClient.h>
#include "DHT.h"
#include "config.h"

// ---------- Hardware ----------
#define DHTPIN 4
#define DHTTYPE DHT22
const int lightPin = 16;

// ---------- Topics ----------
#define BASE_TOPIC        "home/livingroom"
#define TOPIC_STATUS      BASE_TOPIC "/status"
#define TOPIC_TEMP        BASE_TOPIC "/temperature"
#define TOPIC_HUM         BASE_TOPIC "/humidity"
#define TOPIC_LIGHT_STATE BASE_TOPIC "/light/state"
#define TOPIC_LIGHT_SET   BASE_TOPIC "/light/set"

// ---------- Timing ----------
const unsigned long publishInterval   = 10000;   // Sensor readings every 10 s
const unsigned long reconnectInterval = 5000;    // MQTT retry every 5 s
const unsigned long wifiCheckInterval = 10000;   // Wi-Fi check every 10 s

// ---------- Objects and state ----------
DHT dht(DHTPIN, DHTTYPE);
WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);

String clientId;
bool lightOn = false;

unsigned long lastPublish = 0;
unsigned long lastReconnectAttempt = 0;
unsigned long lastWifiCheck = 0;

// ---------- The light ----------
void publishLightState() {
  if (mqtt.connected()) {
    mqtt.publish(TOPIC_LIGHT_STATE, lightOn ? "ON" : "OFF", true);   // true = retained
  }
}

void setLight(bool on) {
  lightOn = on;
  digitalWrite(lightPin, on ? HIGH : LOW);
  Serial.println(on ? "Light ON" : "Light OFF");
  publishLightState();
}

// ---------- Incoming messages ----------
// Called by PubSubClient whenever a subscribed message arrives
void onMessage(char *topic, byte *payload, unsigned int length) {
  // The payload is NOT null-terminated, so copy it into a String
  String message;
  message.reserve(length);
  for (unsigned int i = 0; i < length; i++) {
    message += (char)payload[i];
  }
  message.trim();
  message.toUpperCase();

  Serial.printf("Received [%s]: %s\n", topic, message.c_str());

  if (strcmp(topic, TOPIC_LIGHT_SET) == 0) {
    if (message == "ON") {
      setLight(true);
    } else if (message == "OFF") {
      setLight(false);
    } else if (message == "TOGGLE") {
      setLight(!lightOn);
    } else {
      Serial.println("Unknown light command.");
    }
  }
}

// ---------- Connecting ----------
bool connectMqtt() {
  Serial.print("Connecting to MQTT broker...");

  // Last Will: if we vanish, the broker publishes "offline" (retained, QoS 1)
  bool ok = mqtt.connect(clientId.c_str(), MQTT_USER, MQTT_PASSWORD,
                         TOPIC_STATUS, 1, true, "offline");

  if (!ok) {
    Serial.printf(" failed (state %d).\n", mqtt.state());
    return false;
  }

  Serial.println(" connected.");
  mqtt.publish(TOPIC_STATUS, "online", true);   // Announce ourselves (retained)
  publishLightState();                          // Publish the current light state
  mqtt.subscribe(TOPIC_LIGHT_SET);              // Listen for commands
  return true;
}

void connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  Serial.print("Connecting to Wi-Fi");
  unsigned long startTime = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - startTime < 20000) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();
}

// ---------- Sensor ----------
void publishReadings() {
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

void setup() {
  Serial.begin(115200);
  delay(1000);

  pinMode(lightPin, OUTPUT);
  digitalWrite(lightPin, LOW);
  dht.begin();

  clientId = "esp32-livingroom-" + String((uint32_t)ESP.getEfuseMac(), HEX);
  Serial.println("Client ID: " + clientId);

  connectWiFi();

  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(onMessage);
  mqtt.setKeepAlive(30);       // Tell the broker to expect us at least every 30 s
  mqtt.setBufferSize(512);     // Room for larger messages

  connectMqtt();
}

void loop() {
  unsigned long now = millis();

  if (WiFi.status() == WL_CONNECTED) {

    if (!mqtt.connected()) {
      // Try again every 5 seconds, without blocking
      if (now - lastReconnectAttempt >= reconnectInterval) {
        lastReconnectAttempt = now;
        connectMqtt();
      }
    } else {
      mqtt.loop();   // Process messages and keep the connection alive

      if (now - lastPublish >= publishInterval) {
        lastPublish = now;
        publishReadings();
      }
    }
  }

  // Keep Wi-Fi alive
  if (now - lastWifiCheck >= wifiCheckInterval) {
    lastWifiCheck = now;
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("Wi-Fi lost. Reconnecting...");
      WiFi.disconnect();
      WiFi.reconnect();
    }
  }
}
