// comms.h: Wi-Fi, time, MQTT with Home Assistant discovery, Telegram with a queue,
// and the event log. Everything here is layer 4: it may fail without harming layers 0 to 3.
#pragma once
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <time.h>

// ---------- Topics ----------
#define BASE        "home/hub"
#define T_STATUS    BASE "/status"
#define T_LAMP_STATE BASE "/lamp/state"
#define T_LAMP_SET   BASE "/lamp/set"
#define T_FAN_STATE  BASE "/fan/state"
#define T_FAN_SET    BASE "/fan/set"
#define T_AWAY_STATE BASE "/away/state"
#define T_AWAY_SET   BASE "/away/set"
#define T_AUTO_SET   BASE "/auto/set"
#define T_TEMP       BASE "/temperature"
#define T_HUM        BASE "/humidity"
#define T_LIGHT      BASE "/light"
#define T_MOTION     BASE "/motion"
#define T_PROBLEM    BASE "/problem"
#define T_HA_STATUS  "homeassistant/status"

// ---------- Time and the event log ----------
String timeStamp() {
  time_t now = time(nullptr);
  if (now < MIN_VALID_TIME) return "up " + String(millis() / 1000) + "s";
  struct tm t;
  localtime_r(&now, &t);
  char buf[24];
  strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &t);
  return String(buf);
}

// ---------- Alerts that wait for the network ----------
const int ALERT_SLOTS = 6;
String alertQueue[ALERT_SLOTS];
int alertHead = 0, alertCount = 0;
unsigned long lastAlertSend = 0;
int alertFails = 0;

void queueAlert(const String &text) {
  if (alertCount == ALERT_SLOTS) {          // Full: drop the oldest
    alertHead = (alertHead + 1) % ALERT_SLOTS;
    alertCount--;
  }
  alertQueue[(alertHead + alertCount) % ALERT_SLOTS] = text;
  alertCount++;
}

bool sendTelegramNow(const String &text) {
  JsonDocument doc;
  doc["chat_id"] = TELEGRAM_CHAT_ID;
  doc["text"] = text;
  String body;
  serializeJson(doc, body);

  WiFiClientSecure client;
  client.setInsecure();                      // Encrypts, but does not verify (see Project 9)
  HTTPClient http;
  http.setConnectTimeout(4000);
  http.setTimeout(4000);
  String url = String("https://api.telegram.org/bot") + TELEGRAM_BOT_TOKEN + "/sendMessage";
  if (!http.begin(client, url)) return false;
  http.addHeader("Content-Type", "application/json");
  int code = http.POST(body);
  http.end();
  return code == 200;
}

// Send one queued alert at a time, at most every 3 seconds
void flushAlerts(unsigned long now) {
  if (alertCount == 0 || WiFi.status() != WL_CONNECTED) return;
  if (now - lastAlertSend < 3000) return;
  lastAlertSend = now;

  if (sendTelegramNow(alertQueue[alertHead]) || ++alertFails >= 3) {
    alertFails = 0;                          // Sent, or given up after 3 tries
    alertHead = (alertHead + 1) % ALERT_SLOTS;
    alertCount--;
  }
}

// ---------- The event log (kept in RAM) ----------
String events[10];
int evPos = 0, evCount = 0;

void logEvent(const String &text, bool alert) {
  String line = timeStamp() + "  " + text;
  Serial.println(line);
  events[evPos] = line;
  evPos = (evPos + 1) % 10;
  if (evCount < 10) evCount++;
  if (alert) queueAlert(line);
}

// ---------- MQTT ----------
WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);
String deviceId;
bool discoveryPending = false;
unsigned long discoveryDueAt = 0;

void publishStates() {
  if (!mqtt.connected()) return;
  mqtt.publish(T_LAMP_STATE, outs[OUT_LAMP].on ? "ON" : "OFF", true);
  mqtt.publish(T_FAN_STATE,  outs[OUT_FAN].on  ? "ON" : "OFF", true);
  mqtt.publish(T_AWAY_STATE, awayMode ? "ON" : "OFF", true);
  mqtt.publish(T_PROBLEM,    faultBits ? "ON" : "OFF", true);
}

void onOutputChanged(int index) { publishStates(); }

void publishMotion() { if (mqtt.connected()) mqtt.publish(T_MOTION, "ON"); }

void publishReadings() {
  if (!mqtt.connected()) return;
  char b[16];
  if (!isnan(tempC)) { snprintf(b, sizeof(b), "%.1f", tempC); mqtt.publish(T_TEMP, b); }
  if (!isnan(humPct)) { snprintf(b, sizeof(b), "%.0f", humPct); mqtt.publish(T_HUM, b); }
  snprintf(b, sizeof(b), "%d", lightRaw);
  mqtt.publish(T_LIGHT, b);
}

// Add one entity to the discovery message
JsonObject addEntity(JsonObject &components, const char *key, const char *platform, const char *name) {
  JsonObject c = components[key].to<JsonObject>();
  c["platform"] = platform;
  c["name"] = name;
  c["unique_id"] = deviceId + "_" + key;
  return c;
}

void publishDiscovery() {
  JsonDocument doc;

  JsonObject device = doc["device"].to<JsonObject>();
  device["identifiers"].add(deviceId);
  device["name"] = "Smart Home Hub";
  device["manufacturer"] = "DIY";
  device["model"] = "ESP32 Hub";
  doc["origin"]["name"] = "Getting Started with ESP32";
  doc["availability_topic"] = T_STATUS;

  JsonObject comps = doc["components"].to<JsonObject>();
  JsonObject e;

  e = addEntity(comps, "lamp", "switch", "Lamp");
  e["command_topic"] = T_LAMP_SET; e["state_topic"] = T_LAMP_STATE;
  e["payload_on"] = "ON"; e["payload_off"] = "OFF";

  e = addEntity(comps, "fan", "switch", "Fan");
  e["command_topic"] = T_FAN_SET; e["state_topic"] = T_FAN_STATE;
  e["payload_on"] = "ON"; e["payload_off"] = "OFF";

  e = addEntity(comps, "away", "switch", "Away mode");
  e["command_topic"] = T_AWAY_SET; e["state_topic"] = T_AWAY_STATE;
  e["payload_on"] = "ON"; e["payload_off"] = "OFF";

  e = addEntity(comps, "auto", "button", "Return to automatic");
  e["command_topic"] = T_AUTO_SET; e["payload_press"] = "ALL";

  e = addEntity(comps, "temperature", "sensor", "Temperature");
  e["state_topic"] = T_TEMP; e["device_class"] = "temperature"; e["unit_of_measurement"] = "°C";

  e = addEntity(comps, "humidity", "sensor", "Humidity");
  e["state_topic"] = T_HUM; e["device_class"] = "humidity"; e["unit_of_measurement"] = "%";

  e = addEntity(comps, "light", "sensor", "Light level");
  e["state_topic"] = T_LIGHT;

  e = addEntity(comps, "motion", "binary_sensor", "Motion");
  e["state_topic"] = T_MOTION; e["device_class"] = "motion"; e["off_delay"] = 60;

  e = addEntity(comps, "problem", "binary_sensor", "Problem");
  e["state_topic"] = T_PROBLEM; e["device_class"] = "problem";

  String payload;
  serializeJson(doc, payload);
  String topic = "homeassistant/device/" + deviceId + "/config";
  bool ok = mqtt.publish(topic.c_str(), payload.c_str(), true);
  Serial.printf("Discovery message (%u bytes): %s\n", (unsigned)payload.length(), ok ? "sent" : "FAILED");
}

// Commands from MQTT. They REQUEST changes: the same rules still apply.
void onMqttMessage(char *topic, byte *payload, unsigned int length) {
  String m;
  for (unsigned int i = 0; i < length; i++) m += (char)payload[i];
  m.trim();
  m.toUpperCase();

  if (strcmp(topic, T_HA_STATUS) == 0) {
    if (m == "ONLINE") { discoveryPending = true; discoveryDueAt = millis() + random(1000, 5000); }
    return;
  }

  auto outputCommand = [&](int i) {
    if (m == "ON") setMode(i, M_ON, "mqtt");
    else if (m == "OFF") setMode(i, M_OFF, "mqtt");
    else if (m == "AUTO") setMode(i, M_AUTO, "mqtt");
  };

  if (strcmp(topic, T_LAMP_SET) == 0) outputCommand(OUT_LAMP);
  else if (strcmp(topic, T_FAN_SET) == 0) outputCommand(OUT_FAN);
  else if (strcmp(topic, T_AWAY_SET) == 0) {
    if (m == "ON") setAway(true, "mqtt");
    else if (m == "OFF") setAway(false, "mqtt");
  } else if (strcmp(topic, T_AUTO_SET) == 0) {
    if (m == "ALL") { setMode(OUT_LAMP, M_AUTO, "mqtt"); setMode(OUT_FAN, M_AUTO, "mqtt"); }
  }
}

bool connectMqtt() {
  String clientId = deviceId;
  if (!mqtt.connect(clientId.c_str(), MQTT_USER, MQTT_PASSWORD, T_STATUS, 1, true, "offline")) {
    return false;
  }
  mqtt.publish(T_STATUS, "online", true);
  mqtt.subscribe(T_LAMP_SET);
  mqtt.subscribe(T_FAN_SET);
  mqtt.subscribe(T_AWAY_SET);
  mqtt.subscribe(T_AUTO_SET);
  mqtt.subscribe(T_HA_STATUS);
  publishDiscovery();
  publishStates();
  publishReadings();
  return true;
}

// ---------- Setup and the network supervisor ----------
void initNetwork() {
  char id[24];
  snprintf(id, sizeof(id), "esp32_hub_%08x", (uint32_t)ESP.getEfuseMac());
  deviceId = String(id);

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);        // Do NOT wait: the hub works without it
  configTzTime(TIMEZONE, "pool.ntp.org", "time.nist.gov");

  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(onMqttMessage);
  mqtt.setKeepAlive(30);
  mqtt.setSocketTimeout(3);
  mqtt.setBufferSize(2560);                    // The discovery message is large
}

void networkLoop(unsigned long now) {
  static unsigned long lastWifiCheck = 0, wifiDownSince = 0;
  static unsigned long lastMqttTry = 0, mqttDownSince = 0, lastPublish = 0;

  // Wi-Fi: reconnect, and raise a fault after a minute
  if (now - lastWifiCheck >= 5000) {
    lastWifiCheck = now;
    if (WiFi.status() != WL_CONNECTED) {
      if (wifiDownSince == 0) wifiDownSince = now;
      WiFi.reconnect();
      if (now - wifiDownSince > 60000) setFault(FAULT_WIFI, true);
    } else {
      wifiDownSince = 0;
      setFault(FAULT_WIFI, false);
    }
    // The clock: a fault if there is still no valid time after 3 minutes
    if (now > 180000) setFault(FAULT_TIME, time(nullptr) < MIN_VALID_TIME);
  }

  // MQTT: only while Wi-Fi is up
  if (WiFi.status() == WL_CONNECTED) {
    if (!mqtt.connected()) {
      if (mqttDownSince == 0) mqttDownSince = now;
      if (now - lastMqttTry >= 5000) { lastMqttTry = now; connectMqtt(); }
      if (now - mqttDownSince > 120000) setFault(FAULT_MQTT, true);
    } else {
      mqttDownSince = 0;
      setFault(FAULT_MQTT, false);
      mqtt.loop();

      if (discoveryPending && (long)(now - discoveryDueAt) >= 0) {
        discoveryPending = false;
        publishDiscovery();
        publishStates();
        publishReadings();
      }
      if (now - lastPublish >= 30000) { lastPublish = now; publishReadings(); publishStates(); }
    }
  }

  flushAlerts(now);
}
