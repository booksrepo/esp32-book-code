/*
  Chapter 5: Battery Sensor Node
  Wakes, measures, reports over MQTT, and returns to deep sleep.
  (ESP32 Arduino core 3.x)
*/

#include <WiFi.h>
#include <PubSubClient.h>
#include <esp_sleep.h>
#include "DHT.h"
#include "config.h"

// ---------- Hardware ----------
#define DHTPIN 4
#define DHTTYPE DHT22
const int sensorPowerPin = 27;
const int batteryPin     = 35;
const float DIVIDER_RATIO = 2.0;     // Two equal resistors halve the voltage

// ---------- Behavior ----------
const uint32_t SLEEP_NORMAL_S   = 600;          // 10 minutes
const uint32_t SLEEP_LOWBATT_S  = 3600;         // 1 hour when the battery is low
const uint32_t SLEEP_CRITICAL_S = 6UL * 3600;   // 6 hours when it is nearly flat
const float BATT_LOW_V      = 3.45;
const float BATT_CRITICAL_V = 3.30;
const unsigned long WIFI_TIMEOUT_MS = 10000;
const bool DEBUG_SERIAL = true;                 // Set to false for the final build

// ---------- Remembered across deep sleep ----------
RTC_DATA_ATTR uint32_t bootCount = 0;
RTC_DATA_ATTR bool     wifiCached = false;
RTC_DATA_ATTR uint8_t  wifiChannel = 0;
RTC_DATA_ATTR uint8_t  wifiBssid[6] = {0};
RTC_DATA_ATTR uint8_t  failedCycles = 0;
RTC_DATA_ATTR bool     lowBatteryReported = false;

// ---------- MQTT topics ----------
#define BASE "home/batterynode"

DHT dht(DHTPIN, DHTTYPE);
WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);

unsigned long wakeStart = 0;

void debug(const String &s) {
  if (DEBUG_SERIAL) Serial.println(s);
}

// ---------- Sleep ----------
void goToSleep(uint32_t seconds) {
  debug("Active for " + String(millis() - wakeStart) + " ms. Sleeping " + String(seconds) + " s.");
  if (DEBUG_SERIAL) Serial.flush();

  mqtt.disconnect();
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  digitalWrite(sensorPowerPin, LOW);             // Sensor off

  esp_sleep_enable_timer_wakeup((uint64_t)seconds * 1000000ULL);
  esp_deep_sleep_start();
}

// ---------- Battery ----------
float readBatteryVolts() {
  long total = 0;
  for (int i = 0; i < 8; i++) {
    total += analogReadMilliVolts(batteryPin);   // Uses the chip's factory calibration
    delay(2);
  }
  return (total / 8.0f) / 1000.0f * DIVIDER_RATIO;
}

int batteryPercent(float v) {
  // Rough points for a lithium cell under a light load: {volts, percent}
  static const float pts[][2] = {
    {4.20, 100}, {4.10, 90}, {4.00, 80}, {3.90, 65}, {3.80, 50},
    {3.70, 30},  {3.60, 15}, {3.50, 8},  {3.30, 0}
  };
  const int n = sizeof(pts) / sizeof(pts[0]);
  if (v >= pts[0][0]) return 100;
  if (v <= pts[n - 1][0]) return 0;
  for (int i = 0; i < n - 1; i++) {
    if (v <= pts[i][0] && v >= pts[i + 1][0]) {
      float span = pts[i][0] - pts[i + 1][0];
      float frac = (v - pts[i + 1][0]) / span;
      return (int)(pts[i + 1][1] + frac * (pts[i][1] - pts[i + 1][1]) + 0.5f);
    }
  }
  return 0;
}

// ---------- Sensor ----------
bool readSensor(float &t, float &h) {
  digitalWrite(sensorPowerPin, HIGH);            // Power the sensor
  dht.begin();
  delay(1500);                                   // The DHT22 needs a moment to settle

  for (int attempt = 0; attempt < 3; attempt++) {
    t = dht.readTemperature();
    h = dht.readHumidity();
    if (!isnan(t) && !isnan(h)) break;
    delay(600);
  }
  digitalWrite(sensorPowerPin, LOW);             // Sensor off straight away
  return !isnan(t) && !isnan(h);
}

// ---------- Wi-Fi: fast reconnect using cached details ----------
bool connectWiFi() {
  WiFi.mode(WIFI_STA);

  if (wifiCached) {
    // Skip the channel scan: go straight to the known access point
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD, wifiChannel, wifiBssid, true);
    unsigned long start = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - start < 4000) delay(10);
    if (WiFi.status() != WL_CONNECTED) {
      debug("Cached connection failed. Scanning normally.");
      wifiCached = false;                        // The router may have changed
      WiFi.disconnect();
    }
  }

  if (!wifiCached) {
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    unsigned long start = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - start < WIFI_TIMEOUT_MS) delay(10);
  }

  if (WiFi.status() != WL_CONNECTED) return false;

  // Remember where we connected, to be faster next time
  wifiChannel = WiFi.channel();
  memcpy(wifiBssid, WiFi.BSSID(), 6);
  wifiCached = true;
  return true;
}

// ---------- MQTT ----------
bool publishReport(float t, float h, float vbat, int pct) {
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setSocketTimeout(3);

  char clientId[32];
  snprintf(clientId, sizeof(clientId), "batnode_%08x", (uint32_t)ESP.getEfuseMac());
  if (!mqtt.connect(clientId, MQTT_USER, MQTT_PASSWORD)) return false;

  char buf[16];
  if (!isnan(t)) { snprintf(buf, sizeof(buf), "%.1f", t); mqtt.publish(BASE "/temperature", buf, true); }
  if (!isnan(h)) { snprintf(buf, sizeof(buf), "%.0f", h); mqtt.publish(BASE "/humidity", buf, true); }
  snprintf(buf, sizeof(buf), "%.2f", vbat);   mqtt.publish(BASE "/battery_v", buf, true);
  snprintf(buf, sizeof(buf), "%d", pct);      mqtt.publish(BASE "/battery_pct", buf, true);
  snprintf(buf, sizeof(buf), "%d", WiFi.RSSI()); mqtt.publish(BASE "/rssi", buf, true);
  snprintf(buf, sizeof(buf), "%lu", (unsigned long)bootCount); mqtt.publish(BASE "/wake_count", buf, true);

  mqtt.loop();
  delay(50);                                     // Give the packets a moment to leave
  return true;
}

void setup() {
  wakeStart = millis();

  if (DEBUG_SERIAL) { Serial.begin(115200); delay(100); }
  setCpuFrequencyMhz(80);                        // Saves power. Wi-Fi works at 80 MHz
  bootCount++;
  debug("Wake-up " + String(bootCount));

  pinMode(sensorPowerPin, OUTPUT);
  digitalWrite(sensorPowerPin, LOW);

  // 1. Battery first, BEFORE the radio makes the voltage dip
  float vbat = readBatteryVolts();
  int pct = batteryPercent(vbat);
  debug("Battery: " + String(vbat, 2) + " V (" + String(pct) + " %)");

  if (vbat < BATT_CRITICAL_V) {
    debug("Battery critical. Sleeping without using the radio.");
    goToSleep(SLEEP_CRITICAL_S);                 // Protect the cell: do not wake the radio
  }

  // 2. Measure
  float t = NAN, h = NAN;
  bool sensorOk = readSensor(t, h);
  if (!sensorOk) debug("Sensor read failed.");

  // 3. Connect, report
  bool sent = false;
  if (connectWiFi()) {
    sent = publishReport(t, h, vbat, pct);
    if (sent && vbat < BATT_LOW_V && !lowBatteryReported) {
      lowBatteryReported = true;
      mqtt.publish(BASE "/alert", "battery low", true);
      mqtt.loop();
      delay(50);
    }
    if (vbat >= BATT_LOW_V + 0.15) lowBatteryReported = false;   // Reset once recharged
  } else {
    debug("Wi-Fi failed.");
  }

  // 4. Decide how long to sleep
  failedCycles = sent ? 0 : (failedCycles < 6 ? failedCycles + 1 : 6);

  uint32_t sleepFor = SLEEP_NORMAL_S;
  if (vbat < BATT_LOW_V) sleepFor = SLEEP_LOWBATT_S;
  if (failedCycles > 0) sleepFor = SLEEP_NORMAL_S * (1 + failedCycles);   // Back off after failures
  if (sleepFor > SLEEP_CRITICAL_S) sleepFor = SLEEP_CRITICAL_S;

  goToSleep(sleepFor);
}

void loop() {
  // Never reached
}
