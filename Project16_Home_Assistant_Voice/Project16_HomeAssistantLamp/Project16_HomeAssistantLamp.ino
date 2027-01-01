/*
  Project 16: Home Assistant-ready smart lamp
  A relay switch plus temperature and humidity sensors that announce
  themselves to Home Assistant through MQTT discovery.
*/

#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include "DHT.h"
#include "config.h"

// ---------- Hardware ----------
#define DHTPIN 4
#define DHTTYPE DHT22
const int relayPin  = 26;
const int buttonPin = 27;
const int ledPin    = 2;

const int RELAY_ON  = LOW;     // Swap if your module is active-HIGH
const int RELAY_OFF = HIGH;

// ---------- Topics ----------
#define BASE_TOPIC      "home/lamp"
#define TOPIC_STATUS    BASE_TOPIC "/status"
#define TOPIC_STATE     BASE_TOPIC "/state"
#define TOPIC_SET       BASE_TOPIC "/set"
#define TOPIC_TEMP      BASE_TOPIC "/temperature"
#define TOPIC_HUM       BASE_TOPIC "/humidity"
#define TOPIC_HA_STATUS "homeassistant/status"   // Home Assistant's birth message

// ---------- Timing ----------
const unsigned long readingInterval   = 30000;   // Sensor update every 30 s
const unsigned long reconnectInterval = 5000;
const unsigned long wifiCheckInterval = 10000;
const unsigned long minSwitchInterval = 1000;    // Relay protection (see Project 12)
const unsigned long debounceDelay     = 50;

// ---------- Objects and state ----------
DHT dht(DHTPIN, DHTTYPE);
WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);

String deviceId;            // Permanent unique ID built from the chip's hardware address
String clientId;
String discoveryTopic;

bool relayOn = false;
bool hasSwitched = false;
unsigned long lastSwitch = 0;

bool discoveryPending = false;
unsigned long discoveryDueAt = 0;

unsigned long lastReading = 0;
unsigned long lastReconnectAttempt = 0;
unsigned long lastWifiCheck = 0;

// ---------- State announcements ----------
void publishState() {
  if (mqtt.connected()) {
    mqtt.publish(TOPIC_STATE, relayOn ? "ON" : "OFF", true);   // Retained
  }
}

// ---------- THE ONE FUNCTION THAT SWITCHES THE RELAY ----------
bool setRelay(bool on, const char *source) {
  if (on == relayOn) { publishState(); return true; }

  unsigned long now = millis();
  if (hasSwitched && (now - lastSwitch) < minSwitchInterval) {
    Serial.printf("[%s] refused: switching too fast\n", source);
    return false;
  }

  relayOn = on;
  hasSwitched = true;
  lastSwitch = now;

  digitalWrite(relayPin, on ? RELAY_ON : RELAY_OFF);
  digitalWrite(ledPin, on ? HIGH : LOW);
  publishState();

  Serial.printf("[%s] lamp %s\n", source, on ? "ON" : "OFF");
  return true;
}

// ---------- The discovery message: the device's "business card" ----------
void publishDiscovery() {
  JsonDocument doc;

  // Who is this device?
  JsonObject device = doc["device"].to<JsonObject>();
  device["identifiers"].add(deviceId);
  device["name"] = "Smart Lamp";
  device["manufacturer"] = "DIY";
  device["model"] = "ESP32 Smart Lamp";
  device["sw_version"] = "1.0";

  // Which software produced this message? (Required for device discovery)
  JsonObject origin = doc["origin"].to<JsonObject>();
  origin["name"] = "Getting Started with ESP32";

  // One availability topic, shared by every entity
  doc["availability_topic"] = TOPIC_STATUS;

  JsonObject components = doc["components"].to<JsonObject>();

  // Entity 1: the lamp switch
  JsonObject lamp = components["lamp"].to<JsonObject>();
  lamp["platform"] = "switch";
  lamp["name"] = "Lamp";
  lamp["unique_id"] = deviceId + "_lamp";
  lamp["command_topic"] = TOPIC_SET;
  lamp["state_topic"] = TOPIC_STATE;
  lamp["payload_on"] = "ON";
  lamp["payload_off"] = "OFF";

  // Entity 2: temperature
  JsonObject temp = components["temperature"].to<JsonObject>();
  temp["platform"] = "sensor";
  temp["name"] = "Temperature";
  temp["unique_id"] = deviceId + "_temperature";
  temp["state_topic"] = TOPIC_TEMP;
  temp["device_class"] = "temperature";
  temp["unit_of_measurement"] = "°C";

  // Entity 3: humidity
  JsonObject hum = components["humidity"].to<JsonObject>();
  hum["platform"] = "sensor";
  hum["name"] = "Humidity";
  hum["unique_id"] = deviceId + "_humidity";
  hum["state_topic"] = TOPIC_HUM;
  hum["device_class"] = "humidity";
  hum["unit_of_measurement"] = "%";

  String payload;
  serializeJson(doc, payload);

  // Retained, so Home Assistant receives it whenever it subscribes
  bool ok = mqtt.publish(discoveryTopic.c_str(), payload.c_str(), true);
  Serial.printf("Discovery message (%u bytes): %s\n", (unsigned)payload.length(),
                ok ? "sent" : "FAILED (is the MQTT buffer big enough?)");
}

// ---------- Incoming messages ----------
void onMessage(char *topic, byte *payload, unsigned int length) {
  String message;
  for (unsigned int i = 0; i < length; i++) message += (char)payload[i];
  message.trim();

  if (strcmp(topic, TOPIC_HA_STATUS) == 0) {
    // Home Assistant has just started: send our business card again, after a random delay
    if (message == "online") {
      discoveryPending = true;
      discoveryDueAt = millis() + random(1000, 5000);
      Serial.println("Home Assistant came online. Discovery scheduled.");
    }
    return;
  }

  if (strcmp(topic, TOPIC_SET) == 0) {
    message.toUpperCase();
    if (message == "ON")          setRelay(true, "mqtt");
    else if (message == "OFF")    setRelay(false, "mqtt");
    else if (message == "TOGGLE") setRelay(!relayOn, "mqtt");
  }
}

// ---------- MQTT connection ----------
bool connectMqtt() {
  Serial.print("Connecting to MQTT...");
  bool ok = mqtt.connect(clientId.c_str(), MQTT_USER, MQTT_PASSWORD,
                         TOPIC_STATUS, 1, true, "offline");   // Last Will: "offline"
  if (!ok) {
    Serial.printf(" failed (state %d)\n", mqtt.state());
    return false;
  }
  Serial.println(" connected.");

  mqtt.publish(TOPIC_STATUS, "online", true);
  mqtt.subscribe(TOPIC_SET);
  mqtt.subscribe(TOPIC_HA_STATUS);

  publishDiscovery();
  publishState();
  return true;
}

// ---------- Sensor ----------
void publishReadings() {
  float t = dht.readTemperature();
  float h = dht.readHumidity();
  if (isnan(t) || isnan(h)) {
    Serial.println("Sensor read failed.");
    return;
  }

  char buf[16];
  snprintf(buf, sizeof(buf), "%.1f", t);
  mqtt.publish(TOPIC_TEMP, buf);
  snprintf(buf, sizeof(buf), "%.1f", h);
  mqtt.publish(TOPIC_HUM, buf);
  Serial.printf("Published %.1f C, %.1f %%\n", t, h);
}

// ---------- Button ----------
bool buttonPressed() {
  static int lastRead = HIGH, stable = HIGH;
  static unsigned long lastChange = 0;
  int reading = digitalRead(buttonPin);
  if (reading != lastRead) { lastChange = millis(); lastRead = reading; }
  if ((millis() - lastChange) > debounceDelay && reading != stable) {
    stable = reading;
    if (stable == LOW) return true;
  }
  return false;
}

// ---------- Setup ----------
void setup() {
  Serial.begin(115200);
  delay(500);

  // Safe boot: relay off before the pin becomes an output
  digitalWrite(relayPin, RELAY_OFF);
  pinMode(relayPin, OUTPUT);
  pinMode(ledPin, OUTPUT);
  pinMode(buttonPin, INPUT_PULLUP);
  dht.begin();

  // A permanent, unique ID from the chip's hardware address
  char id[24];
  snprintf(id, sizeof(id), "esp32_lamp_%08x", (uint32_t)ESP.getEfuseMac());
  deviceId = String(id);
  clientId = deviceId;
  discoveryTopic = "homeassistant/device/" + deviceId + "/config";
  Serial.println("Device ID: " + deviceId);

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Connecting to Wi-Fi");
  unsigned long startTime = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - startTime < 15000) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();

  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(onMessage);
  mqtt.setKeepAlive(30);
  mqtt.setBufferSize(1536);   // The discovery message is far bigger than the 256-byte default
}

// ---------- Main loop ----------
void loop() {
  unsigned long now = millis();

  if (buttonPressed()) setRelay(!relayOn, "button");   // Always works, even offline

  if (WiFi.status() == WL_CONNECTED) {
    if (!mqtt.connected()) {
      if (now - lastReconnectAttempt >= reconnectInterval) {
        lastReconnectAttempt = now;
        connectMqtt();
      }
    } else {
      mqtt.loop();

      if (discoveryPending && (long)(now - discoveryDueAt) >= 0) {
        discoveryPending = false;
        publishDiscovery();
        publishState();
        publishReadings();
      }

      if (now - lastReading >= readingInterval) {
        lastReading = now;
        publishReadings();
      }
    }
  }

  if (now - lastWifiCheck >= wifiCheckInterval) {
    lastWifiCheck = now;
    if (WiFi.status() != WL_CONNECTED) {
      WiFi.disconnect();
      WiFi.reconnect();
    }
  }
}
