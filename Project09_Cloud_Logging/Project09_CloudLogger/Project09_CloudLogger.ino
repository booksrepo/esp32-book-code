/*
  Project 9: Cloud Data Logger
  Averages DHT22 readings and uploads them to ThingSpeak once a minute.
  Retries failed uploads, recovers from Wi-Fi loss, and keeps statistics.
*/

#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include "DHT.h"
#include "config.h"

// ---------- Hardware ----------
#define DHTPIN 4
#define DHTTYPE DHT22
const int statusLed = 2;   // Built-in LED on most boards

// ---------- Timing settings ----------
const unsigned long sampleInterval    = 5000;      // Read the sensor every 5 s
const unsigned long uploadInterval    = 60000UL;   // Upload every 60 s (minimum 15 s)
const unsigned long retryInterval     = 20000;     // Wait 20 s between retries
const int           maxAttempts       = 3;         // Tries per upload
const unsigned long wifiCheckInterval = 10000;     // Check Wi-Fi every 10 s
const unsigned long wifiRestartAfter  = 300000UL;  // Restart after 5 min without Wi-Fi

// ---------- Objects ----------
DHT dht(DHTPIN, DHTTYPE);

// ---------- Running totals for averaging ----------
float tempSum = 0;
float humSum = 0;
int sampleCount = 0;

// ---------- The upload waiting to be sent ----------
bool pending = false;
float pendingTemp = 0;
float pendingHum = 0;
int pendingRssi = 0;
int attempts = 0;

// ---------- Timers ----------
unsigned long lastSample = 0;
unsigned long lastUpload = 0;
unsigned long lastAttempt = 0;
unsigned long lastWifiCheck = 0;

// ---------- Wi-Fi watchdog ----------
bool wifiLost = false;
unsigned long wifiLostTime = 0;

// ---------- Statistics ----------
unsigned long uploadsOk = 0;
unsigned long uploadsFailed = 0;     // Individual failed attempts
unsigned long uploadsDropped = 0;    // Uploads abandoned after all attempts

// Blink the status LED a number of times
void blinkLed(int times) {
  for (int i = 0; i < times; i++) {
    digitalWrite(statusLed, HIGH);
    delay(80);
    digitalWrite(statusLed, LOW);
    delay(80);
  }
}

void printStats() {
  Serial.printf("Stats: %lu ok, %lu failed attempts, %lu dropped\n",
                uploadsOk, uploadsFailed, uploadsDropped);
}

// Read the sensor and add valid readings to the running totals
void takeSample() {
  float h = dht.readHumidity();
  float t = dht.readTemperature();

  if (isnan(h) || isnan(t)) {
    Serial.println("Sensor read failed. Skipping this sample.");
    return;
  }

  tempSum += t;
  humSum += h;
  sampleCount++;
  Serial.printf("Sample %d: %.1f C, %.1f %%\n", sampleCount, t, h);
}

// Send one set of values to ThingSpeak. Returns true on success.
bool sendToThingSpeak(float temperature, float humidity, int rssi) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Upload skipped: no Wi-Fi.");
    return false;
  }

  WiFiClientSecure client;
  client.setInsecure();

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

  Serial.printf("HTTP %d, reply: %s\n", httpCode, response.c_str());
  return (httpCode == 200 && response.toInt() > 0);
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

  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("Connected. IP address: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("Not connected yet. Will keep trying.");
  }
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  pinMode(statusLed, OUTPUT);
  dht.begin();

  Serial.println("Cloud logger starting.");
  connectWiFi();
  blinkLed(2);
}

void loop() {
  unsigned long now = millis();

  // --- 1. Take a sensor sample every 5 seconds ---
  if (now - lastSample >= sampleInterval) {
    lastSample = now;
    takeSample();
  }

  // --- 2. Every minute, prepare an upload from the averages ---
  if (!pending && sampleCount > 0 && now - lastUpload >= uploadInterval) {
    lastUpload = now;

    pendingTemp = tempSum / sampleCount;
    pendingHum = humSum / sampleCount;
    pendingRssi = WiFi.RSSI();

    Serial.printf("Prepared upload: %.1f C, %.1f %% (average of %d samples)\n",
                  pendingTemp, pendingHum, sampleCount);

    tempSum = 0;       // Start collecting afresh
    humSum = 0;
    sampleCount = 0;

    pending = true;
    attempts = 0;
  }

  // --- 3. Send the pending upload, retrying on failure ---
  if (pending && (attempts == 0 || now - lastAttempt >= retryInterval)) {
    lastAttempt = now;
    attempts++;

    Serial.printf("Upload attempt %d of %d...\n", attempts, maxAttempts);

    if (sendToThingSpeak(pendingTemp, pendingHum, pendingRssi)) {
      uploadsOk++;
      pending = false;
      Serial.println("Upload OK.");
      blinkLed(1);
      printStats();
    } else {
      uploadsFailed++;
      if (attempts >= maxAttempts) {
        uploadsDropped++;
        pending = false;
        Serial.println("Giving up on this upload.");
        printStats();
      }
    }
  }

  // --- 4. Watch the Wi-Fi connection ---
  if (now - lastWifiCheck >= wifiCheckInterval) {
    lastWifiCheck = now;

    if (WiFi.status() != WL_CONNECTED) {
      if (!wifiLost) {
        wifiLost = true;
        wifiLostTime = now;
      }
      Serial.println("Wi-Fi lost. Reconnecting...");
      WiFi.disconnect();
      WiFi.reconnect();

      // If it stays down for 5 minutes, a restart often clears the problem
      if (now - wifiLostTime >= wifiRestartAfter) {
        Serial.println("Wi-Fi down too long. Restarting...");
        delay(200);
        ESP.restart();
      }
    } else {
      wifiLost = false;
    }
  }
}
