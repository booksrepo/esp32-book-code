/*
  Project 11, Stage 4: Node B (Controller)
  A button toggles Node A's light through MQTT. An LED mirrors the light's
  state, and blinks if Node A is offline.
*/

#include <WiFi.h>
#include <PubSubClient.h>
#include "config.h"

// ---------- Hardware ----------
const int buttonPin = 27;   // Button between GPIO 27 and GND
const int ledPin    = 4;    // Mirror LED

// ---------- Topics (must match Node A) ----------
#define BASE_TOPIC        "home/livingroom"
#define TOPIC_STATUS      BASE_TOPIC "/status"
#define TOPIC_LIGHT_STATE BASE_TOPIC "/light/state"
#define TOPIC_LIGHT_SET   BASE_TOPIC "/light/set"

// ---------- Timing ----------
const unsigned long reconnectInterval = 5000;
const unsigned long wifiCheckInterval = 10000;
const unsigned long debounceDelay     = 50;

// ---------- Objects and state ----------
WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);

String clientId;
bool lightOn = false;        // What Node A says its light is doing
bool nodeOnline = false;     // What Node A says about its availability

unsigned long lastReconnectAttempt = 0;
unsigned long lastWifiCheck = 0;

// Debounced button: returns true once per press
bool buttonPressed() {
  static int lastReading = HIGH;
  static int stableState = HIGH;
  static unsigned long lastChange = 0;

  int reading = digitalRead(buttonPin);
  if (reading != lastReading) {
    lastChange = millis();
    lastReading = reading;
  }

  if ((millis() - lastChange) > debounceDelay && reading != stableState) {
    stableState = reading;
    if (stableState == LOW) return true;
  }
  return false;
}

// Called when a message arrives
void onMessage(char *topic, byte *payload, unsigned int length) {
  String message;
  for (unsigned int i = 0; i < length; i++) {
    message += (char)payload[i];
  }
  message.trim();
  message.toUpperCase();

  Serial.printf("Received [%s]: %s\n", topic, message.c_str());

  if (strcmp(topic, TOPIC_LIGHT_STATE) == 0) {
    lightOn = (message == "ON");
  } else if (strcmp(topic, TOPIC_STATUS) == 0) {
    nodeOnline = (message == "ONLINE");
  }
}

bool connectMqtt() {
  Serial.print("Connecting to MQTT broker...");

  if (!mqtt.connect(clientId.c_str(), MQTT_USER, MQTT_PASSWORD)) {
    Serial.printf(" failed (state %d).\n", mqtt.state());
    return false;
  }

  Serial.println(" connected.");
  mqtt.subscribe(TOPIC_LIGHT_STATE);   // Retained, so we learn the state at once
  mqtt.subscribe(TOPIC_STATUS);
  return true;
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  pinMode(buttonPin, INPUT_PULLUP);
  pinMode(ledPin, OUTPUT);

  clientId = "esp32-controller-" + String((uint32_t)ESP.getEfuseMac(), HEX);

  Serial.print("Connecting to Wi-Fi");
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println(" connected.");

  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(onMessage);
  mqtt.setKeepAlive(30);
  connectMqtt();
}

void loop() {
  unsigned long now = millis();

  // --- MQTT connection ---
  if (WiFi.status() == WL_CONNECTED) {
    if (!mqtt.connected()) {
      if (now - lastReconnectAttempt >= reconnectInterval) {
        lastReconnectAttempt = now;
        connectMqtt();
      }
    } else {
      mqtt.loop();
    }
  }

  // --- Button: ask Node A to toggle its light ---
  if (buttonPressed()) {
    if (mqtt.connected()) {
      mqtt.publish(TOPIC_LIGHT_SET, "TOGGLE");
      Serial.println("Sent TOGGLE");
    } else {
      Serial.println("Not connected: command not sent.");
    }
  }

  // --- LED: mirror the state, or blink if Node A is offline ---
  if (!mqtt.connected() || !nodeOnline) {
    digitalWrite(ledPin, (now / 500) % 2);   // Slow blink: no information available
  } else {
    digitalWrite(ledPin, lightOn ? HIGH : LOW);
  }

  // --- Wi-Fi watchdog ---
  if (now - lastWifiCheck >= wifiCheckInterval) {
    lastWifiCheck = now;
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("Wi-Fi lost. Reconnecting...");
      WiFi.disconnect();
      WiFi.reconnect();
    }
  }
}
