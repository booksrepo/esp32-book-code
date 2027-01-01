/*
  Project 8: Local Weather Station Dashboard
  Reads a DHT22, keeps a 24-hour history, and serves a live dashboard
  with a JSON API. Works entirely on your local network, with no internet.
*/

#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include "DHT.h"
#include "config.h"
#include "dashboard_html.h"

// ---------- Settings ----------
#define DHTPIN 4
#define DHTTYPE DHT22

const char* hostName = "esp32-weather";            // http://esp32-weather.local
const unsigned long sensorInterval  = 2500;        // Read the sensor every 2.5 s
const unsigned long historyInterval = 300000UL;    // Save a history point every 5 min
const unsigned long wifiCheckInterval = 10000;     // Check Wi-Fi every 10 s
const int maxFailedReads = 3;                      // Failures before data is "stale"

// ---------- History (ring buffer) ----------
const int HISTORY_SIZE = 288;                      // 288 x 5 min = 24 hours
const int16_t INVALID_SAMPLE = INT16_MIN;          // Marks a missing reading

struct Sample {
  int16_t temp10;   // Temperature in tenths of a degree C
  int16_t hum10;    // Humidity in tenths of a percent
};

Sample history[HISTORY_SIZE];
int historyHead = 0;      // Where the next sample will be written
int historyCount = 0;     // How many samples are stored

// ---------- Objects ----------
DHT dht(DHTPIN, DHTTYPE);
WebServer server(80);

// ---------- Live values ----------
float currentTemp = NAN;
float currentHum = NAN;
float currentFeelsLike = NAN;
float minTemp = NAN;
float maxTemp = NAN;
bool haveReading = false;     // True while the data is fresh
int failedReads = 0;

unsigned long lastSensorRead = 0;
unsigned long lastHistorySave = 0;
unsigned long lastWifiCheck = 0;

// ---------- Sensor ----------
void readSensor() {
  float h = dht.readHumidity();
  float t = dht.readTemperature();

  if (isnan(h) || isnan(t)) {
    failedReads++;
    Serial.printf("Sensor read failed (%d in a row)\n", failedReads);
    if (failedReads >= maxFailedReads) {
      haveReading = false;   // Data is stale: tell the dashboard
    }
    return;
  }

  failedReads = 0;
  haveReading = true;
  currentTemp = t;
  currentHum = h;
  currentFeelsLike = dht.computeHeatIndex(t, h, false);

  if (isnan(minTemp) || t < minTemp) minTemp = t;
  if (isnan(maxTemp) || t > maxTemp) maxTemp = t;

  Serial.printf("Temp: %.1f C   Humidity: %.1f %%\n", t, h);
}

// ---------- History ----------
void saveHistorySample() {
  Sample s;
  if (haveReading) {
    s.temp10 = (int16_t)round(currentTemp * 10.0);
    s.hum10  = (int16_t)round(currentHum * 10.0);
  } else {
    s.temp10 = INVALID_SAMPLE;
    s.hum10  = INVALID_SAMPLE;
  }

  history[historyHead] = s;
  historyHead = (historyHead + 1) % HISTORY_SIZE;   // Wrap around at the end
  if (historyCount < HISTORY_SIZE) historyCount++;

  Serial.printf("History sample saved (%d stored)\n", historyCount);
}

// Append a stored value to a JSON array: a number, or null if missing
void appendValue(String &out, int16_t value10) {
  if (value10 == INVALID_SAMPLE) {
    out += "null";
  } else {
    out += String(value10 / 10.0, 1);
  }
}

// ---------- Route handlers ----------
void handleRoot() {
  server.send(200, "text/html", DASHBOARD_HTML);
}

void handleCurrent() {
  String json = "{";
  json += "\"valid\":" + String(haveReading ? "true" : "false");

  if (haveReading) {
    json += ",\"temp\":" + String(currentTemp, 1);
    json += ",\"hum\":" + String(currentHum, 1);
    json += ",\"feels\":" + String(currentFeelsLike, 1);
  }
  if (!isnan(minTemp)) {
    json += ",\"min\":" + String(minTemp, 1);
    json += ",\"max\":" + String(maxTemp, 1);
  }

  json += ",\"rssi\":" + String(WiFi.RSSI());
  json += ",\"uptime\":" + String(millis() / 1000);
  json += ",\"heap\":" + String(ESP.getFreeHeap());
  json += "}";

  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", json);
}

void handleHistory() {
  String json;
  json.reserve(historyCount * 14 + 64);   // Avoid repeated memory reallocation

  json = "{\"interval\":" + String(historyInterval / 1000);
  json += ",\"count\":" + String(historyCount);

  // The oldest sample is at index 0 until the buffer has filled up,
  // and at historyHead after that.
  int start = (historyCount < HISTORY_SIZE) ? 0 : historyHead;

  json += ",\"temp\":[";
  for (int i = 0; i < historyCount; i++) {
    if (i > 0) json += ",";
    appendValue(json, history[(start + i) % HISTORY_SIZE].temp10);
  }

  json += "],\"hum\":[";
  for (int i = 0; i < historyCount; i++) {
    if (i > 0) json += ",";
    appendValue(json, history[(start + i) % HISTORY_SIZE].hum10);
  }
  json += "]}";

  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", json);
}

void handleNotFound() {
  server.send(404, "text/plain", "404: Not found");
}

// ---------- Wi-Fi ----------
void connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(hostName);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  Serial.print("Connecting to Wi-Fi");
  unsigned long startTime = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - startTime < 20000) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("Connected! Open http://");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("Wi-Fi not connected yet. Will keep retrying.");
  }
}

void setup() {
  Serial.begin(115200);
  delay(500);
  dht.begin();

  // Mark the whole history as empty
  for (int i = 0; i < HISTORY_SIZE; i++) {
    history[i].temp10 = INVALID_SAMPLE;
    history[i].hum10 = INVALID_SAMPLE;
  }

  connectWiFi();

  if (MDNS.begin(hostName)) {
    Serial.print("Also at http://");
    Serial.print(hostName);
    Serial.println(".local");
  }

  server.on("/", handleRoot);
  server.on("/api/current", handleCurrent);
  server.on("/api/history", handleHistory);
  server.onNotFound(handleNotFound);
  server.begin();
  Serial.println("Weather station running.");
}

void loop() {
  server.handleClient();
  unsigned long now = millis();

  // Read the sensor
  if (now - lastSensorRead >= sensorInterval) {
    lastSensorRead = now;
    readSensor();
  }

  // Save a history point: immediately after the first good reading,
  // and then every 5 minutes
  if (haveReading && (historyCount == 0 || now - lastHistorySave >= historyInterval)) {
    lastHistorySave = now;
    saveHistorySample();
  } else if (!haveReading && historyCount > 0 && now - lastHistorySave >= historyInterval) {
    lastHistorySave = now;
    saveHistorySample();   // Record a gap, so the time axis stays correct
  }

  // Check the Wi-Fi connection
  if (now - lastWifiCheck >= wifiCheckInterval) {
    lastWifiCheck = now;
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("Wi-Fi lost. Reconnecting...");
      WiFi.disconnect();
      WiFi.reconnect();
    }
  }
}
