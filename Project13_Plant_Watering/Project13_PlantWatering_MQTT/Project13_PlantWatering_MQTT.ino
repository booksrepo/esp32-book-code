/*
  Project 13: Automatic Plant Watering System
  Pulse watering with soak delays, fault detection, and layered safety limits.
  Runs completely stand-alone: no network is needed for safe operation.
*/
#include <WiFi.h>
#include <PubSubClient.h>
#include "config.h"

#define BASE_TOPIC     "home/garden"
#define TOPIC_STATUS   BASE_TOPIC "/status"
#define TOPIC_MOISTURE BASE_TOPIC "/moisture"
#define TOPIC_STATE    BASE_TOPIC "/state"
#define TOPIC_FAULT    BASE_TOPIC "/fault"
#define TOPIC_PUMP     BASE_TOPIC "/pump"
#define TOPIC_CMD      BASE_TOPIC "/cmd"

const unsigned long reportInterval    = 30000;
const unsigned long reconnectInterval = 10000;

WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);
String clientId;
unsigned long lastReport = 0;
unsigned long lastReconnect = 0;

// ---------- Pins ----------
const int moisturePin = 34;   // Capacitive soil sensor (ADC1)
const int relayPin    = 26;   // Relay module IN (pump)
const int buttonPin   = 27;   // Button to GND
const int floatPin    = 25;   // Float switch to GND (optional)
const int ledPin      = 2;    // Built-in LED

// ---------- Relay type (swap if your module is active-HIGH) ----------
const int RELAY_ON  = LOW;
const int RELAY_OFF = HIGH;

// ---------- Sensor calibration: REPLACE WITH YOUR OWN VALUES ----------
const int dryValue = 3000;    // Reading in air
const int wetValue = 1300;    // Reading in water
const int minPlausible = (wetValue - 300 > 0) ? wetValue - 300 : 0;
const int maxPlausible = (dryValue + 300 < 4095) ? dryValue + 300 : 4095;

// ---------- Watering behavior: TUNE FOR YOUR PLANT AND POT ----------
const float dryThreshold   = 35.0;   // Start watering below this moisture (%)
const float targetMoisture = 55.0;   // Keep pulsing until this moisture (%)

const unsigned long pulseDuration  = 8000UL;     // One pulse: 8 seconds
const unsigned long soakTime       = 600000UL;   // Wait 10 minutes after each pulse
const int           maxPulsesPerCycle = 4;       // Then declare a fault

// ---------- Safety limits ----------
const unsigned long hardMaxPumpMs     = 15000UL;     // The pump may NEVER run longer than this
const unsigned long maxDailyWateringMs = 90000UL;    // Max total pump time per 24 hours
const unsigned long bootGraceMs       = 120000UL;    // No watering for 2 minutes after power-up
const int           badSamplesForFault = 3;

// ---------- Float switch ----------
const bool useFloatSwitch = false;        // Set to true if you have fitted one
const bool floatClosedMeansOk = true;     // Flip if your switch works the other way

// ---------- Timing ----------
const unsigned long sampleInterval = 5000;    // Measure the soil every 5 seconds
const unsigned long statusInterval = 10000;   // Print status every 10 seconds
const unsigned long longPressMs    = 2000;

// ---------- State machine ----------
enum State { MONITORING, WATERING, SOAKING, FAULT, PAUSED };
enum Fault { FAULT_NONE, FAULT_SENSOR, FAULT_NO_RESPONSE, FAULT_RESERVOIR, FAULT_PUMP_LIMIT };

State state = MONITORING;
Fault fault = FAULT_NONE;
unsigned long stateStart = 0;

// ---------- Variables ----------
int   latestRaw = 0;
float latestPct = 0;
int   badSamples = 0;

bool  pumpRunning = false;
unsigned long pumpOnSince = 0;

bool  cycleActive = false;
int   pulsesThisCycle = 0;

unsigned long dailyWateringMs = 0;
unsigned long dayStart = 0;

unsigned long lastSample = 0;
unsigned long lastStatus = 0;

// ---------- Names for printing ----------
const char* stateName(State s) {
  switch (s) {
    case MONITORING: return "MONITORING";
    case WATERING:   return "WATERING";
    case SOAKING:    return "SOAKING";
    case FAULT:      return "FAULT";
    case PAUSED:     return "PAUSED";
  }
  return "?";
}

const char* faultName(Fault f) {
  switch (f) {
    case FAULT_NONE:        return "none";
    case FAULT_SENSOR:      return "sensor reading invalid";
    case FAULT_NO_RESPONSE: return "soil not responding to watering (reservoir empty, tube blocked, or sensor misplaced?)";
    case FAULT_RESERVOIR:   return "reservoir nearly empty";
    case FAULT_PUMP_LIMIT:  return "pump ran longer than the hard limit";
  }
  return "?";
}

void changeState(State s) {
  state = s;
  stateStart = millis();
  Serial.printf("State -> %s\n", stateName(s));
}

// ---------- Pump control ----------
bool reservoirOk() {
  if (!useFloatSwitch) return true;
  bool closed = (digitalRead(floatPin) == LOW);
  return floatClosedMeansOk ? closed : !closed;
}

void pumpOff() {
  if (pumpRunning) {
    dailyWateringMs += millis() - pumpOnSince;   // Count the time it ran
  }
  digitalWrite(relayPin, RELAY_OFF);
  pumpRunning = false;
}

bool pumpOn() {
  if (!reservoirOk()) return false;
  digitalWrite(relayPin, RELAY_ON);
  pumpRunning = true;
  pumpOnSince = millis();
  return true;
}

void enterFault(Fault f) {
  pumpOff();
  fault = f;
  cycleActive = false;
  pulsesThisCycle = 0;
  Serial.printf("*** FAULT: %s ***\n", faultName(f));
  Serial.println("Pump is off. Long-press the button (or send 'r') to reset.");
  changeState(FAULT);
}

// ---------- Sensor ----------
int readRaw() {
  long total = 0;
  for (int i = 0; i < 16; i++) {
    total += analogRead(moisturePin);
    delay(2);
  }
  return total / 16;
}

float rawToPercent(int raw) {
  float pct = (float)(dryValue - raw) * 100.0f / (float)(dryValue - wetValue);
  return constrain(pct, 0.0f, 100.0f);
}

void takeSample() {
  latestRaw = readRaw();
  if (latestRaw >= minPlausible && latestRaw <= maxPlausible) {
    badSamples = 0;
    latestPct = rawToPercent(latestRaw);   // Only update with trustworthy readings
  } else {
    badSamples++;
    Serial.printf("Implausible sensor reading: %d (%d in a row)\n", latestRaw, badSamples);
  }
}

// ---------- Watering ----------
bool dailyLimitOk() {
  return (dailyWateringMs + pulseDuration) <= maxDailyWateringMs;
}

void startPulse(bool manual) {
  if (!manual) {
    pulsesThisCycle++;
    if (pulsesThisCycle > maxPulsesPerCycle) {
      enterFault(FAULT_NO_RESPONSE);
      return;
    }
  }

  if (!pumpOn()) {
    enterFault(FAULT_RESERVOIR);
    return;
  }

  Serial.printf("Pulse started (%s). Moisture %.0f%%. Pulse %d of %d.\n",
                manual ? "manual" : "automatic", latestPct, pulsesThisCycle, maxPulsesPerCycle);
  changeState(WATERING);
}

// ---------- Button and commands ----------
void onShortPress() {
  if (state == MONITORING || state == SOAKING) {
    if (!reservoirOk()) { enterFault(FAULT_RESERVOIR); return; }
    if (!dailyLimitOk()) { Serial.println("Manual watering refused: daily limit reached."); return; }
    cycleActive = false;      // A manual pulse does not start an automatic cycle
    startPulse(true);
  } else {
    Serial.printf("Manual watering ignored in state %s.\n", stateName(state));
  }
}

void onLongPress() {
  if (state == FAULT) {
    fault = FAULT_NONE;
    Serial.println("Fault reset.");
    changeState(MONITORING);
  } else if (state == PAUSED) {
    Serial.println("Resumed.");
    changeState(MONITORING);
  } else if (state == WATERING) {
    pumpOff();
    changeState(PAUSED);
    Serial.println("Paused (pump stopped).");
  } else {
    cycleActive = false;
    pulsesThisCycle = 0;
    changeState(PAUSED);
    Serial.println("Paused.");
  }
}

void printStatus() {
  Serial.printf("[%s] raw=%d moisture=%.0f%% pulses=%d daily=%lus/%lus reservoir=%s\n",
                stateName(state), latestRaw, latestPct, pulsesThisCycle,
                dailyWateringMs / 1000, maxDailyWateringMs / 1000,
                reservoirOk() ? "ok" : "LOW");
  if (state == FAULT) Serial.printf("   Fault: %s\n", faultName(fault));
}

void handleSerial() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == 's') printStatus();
    else if (c == 'w') onShortPress();
    else if (c == 'p' || c == 'r') onLongPress();
  }
}

void handleButton(unsigned long now) {
  static bool wasDown = false;
  static unsigned long downSince = 0;

  bool down = (digitalRead(buttonPin) == LOW);
  if (down && !wasDown) {
    wasDown = true;
    downSince = now;
  } else if (!down && wasDown) {
    wasDown = false;
    unsigned long held = now - downSince;
    if (held >= longPressMs) onLongPress();
    else if (held >= 50) onShortPress();
  }
}

// ---------- Status LED ----------
void updateLed(unsigned long now) {
  bool on = false;
  switch (state) {
    case MONITORING: on = (now % 5000) < 100; break;
    case WATERING:   on = true; break;
    case SOAKING:    on = ((now / 1000) % 2) == 0; break;
    case FAULT:      on = ((now / 150) % 2) == 0; break;
    case PAUSED: {
      unsigned long t = now % 2000;
      on = (t < 100) || (t > 300 && t < 400);
      break;
    }
  }
  digitalWrite(ledPin, on ? HIGH : LOW);
}

// ---------- Setup ----------
State lastReportedState = MONITORING;
bool lastPumpReported = false;

void publishFullStatus() {
  if (!mqtt.connected()) return;

  char buf[16];
  snprintf(buf, sizeof(buf), "%.0f", latestPct);
  mqtt.publish(TOPIC_MOISTURE, buf);
  mqtt.publish(TOPIC_STATE, stateName(state), true);
  mqtt.publish(TOPIC_FAULT, state == FAULT ? faultName(fault) : "none", true);
  mqtt.publish(TOPIC_PUMP, pumpRunning ? "ON" : "OFF");
}

// MQTT can only REQUEST actions. The controller's own rules still decide.
void onMessage(char *topic, byte *payload, unsigned int length) {
  String msg;
  for (unsigned int i = 0; i < length; i++) msg += (char)payload[i];
  msg.trim();
  msg.toLowerCase();
  Serial.printf("MQTT command: %s\n", msg.c_str());

  if (msg == "water")       onShortPress();
  else if (msg == "pause")  { if (state != PAUSED && state != FAULT) onLongPress(); }
  else if (msg == "resume") { if (state == PAUSED) onLongPress(); }
  else if (msg == "reset")  { if (state == FAULT) onLongPress(); }
}

bool connectMqtt() {
  if (!mqtt.connect(clientId.c_str(), MQTT_USER, MQTT_PASSWORD,
                    TOPIC_STATUS, 1, true, "offline")) {
    Serial.printf("MQTT connect failed (state %d)\n", mqtt.state());
    return false;
  }
  mqtt.publish(TOPIC_STATUS, "online", true);
  mqtt.subscribe(TOPIC_CMD);
  publishFullStatus();
  return true;
}

void networkTask(unsigned long now) {
  // RULE 1: never do slow network work while the pump is running
  if (pumpRunning) {
    if (mqtt.connected()) mqtt.loop();   // Receiving is quick; connecting is not
    return;
  }

  if (WiFi.status() != WL_CONNECTED) {
    if (now - lastReconnect >= reconnectInterval) {
      lastReconnect = now;
      WiFi.reconnect();
    }
    return;
  }

  if (!mqtt.connected()) {
    if (now - lastReconnect >= reconnectInterval) {
      lastReconnect = now;
      connectMqtt();
    }
    return;
  }

  mqtt.loop();

  // Report on a timer, and straight away when something important changes
  if (now - lastReport >= reportInterval ||
      state != lastReportedState || pumpRunning != lastPumpReported) {
    lastReport = now;
    lastReportedState = state;
    lastPumpReported = pumpRunning;
    publishFullStatus();
  }
}

void setup() {
  Serial.begin(115200);
  delay(500);

  // SAFE BOOT: pump off first
  digitalWrite(relayPin, RELAY_OFF);
  pinMode(relayPin, OUTPUT);

  pinMode(ledPin, OUTPUT);
  pinMode(buttonPin, INPUT_PULLUP);
  pinMode(floatPin, INPUT_PULLUP);

  Serial.println("Plant watering controller starting.");
  Serial.println("Commands: s=status  w=water now  p=pause/resume  r=reset fault");

  takeSample();
  printStatus();
    clientId = "esp32-garden-" + String((uint32_t)ESP.getEfuseMac(), HEX);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);   // Do NOT wait for it: the controller must not depend on Wi-Fi

  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(onMessage);
  mqtt.setKeepAlive(30);
  mqtt.setSocketTimeout(3);   // RULE 2: short network timeouts
changeState(MONITORING);
}

// ---------- Main loop ----------
void loop() {
  unsigned long now = millis();

  // LAYER 5: the hard pump limit, checked on EVERY pass, whatever the state
  if (pumpRunning && (now - pumpOnSince) > hardMaxPumpMs) {
    enterFault(FAULT_PUMP_LIMIT);
  }

  // The daily window restarts every 24 hours
  if (now - dayStart >= 86400000UL) {
    dayStart = now;
    dailyWateringMs = 0;
    Serial.println("New 24-hour period: daily watering counter reset.");
  }

  handleButton(now);
  handleSerial();

  // Measure the soil regularly
  if (now - lastSample >= sampleInterval) {
    lastSample = now;
    if (state != WATERING) takeSample();
  }

  switch (state) {

    case MONITORING:
      if (badSamples >= badSamplesForFault) {
        enterFault(FAULT_SENSOR);
      } else if (badSamples == 0 && now > bootGraceMs && latestPct < dryThreshold) {
        if (!reservoirOk()) {
          enterFault(FAULT_RESERVOIR);
        } else if (dailyLimitOk()) {
          cycleActive = true;
          pulsesThisCycle = 0;
          startPulse(false);
        }
        // If the daily limit is reached, wait quietly until the next period
      }
      break;

    case WATERING:
      if (!reservoirOk()) {
        pumpOff();
        enterFault(FAULT_RESERVOIR);
      } else if (now - stateStart >= pulseDuration) {
        pumpOff();
        Serial.println("Pulse finished. Soaking...");
        changeState(SOAKING);
      }
      break;

    case SOAKING:
      if (now - stateStart >= soakTime) {
        takeSample();   // A fresh reading after the soak

        if (badSamples >= badSamplesForFault) {
          enterFault(FAULT_SENSOR);
        } else if (cycleActive && latestPct < targetMoisture) {
          // Still too dry: another pulse, if allowed
          if (!reservoirOk()) {
            enterFault(FAULT_RESERVOIR);
          } else if (dailyLimitOk()) {
            startPulse(false);
          } else {
            Serial.println("Daily limit reached. Cycle ended early.");
            cycleActive = false;
            pulsesThisCycle = 0;
            changeState(MONITORING);
          }
        } else {
          Serial.printf("Soil is at %.0f%%. Watering cycle complete.\n", latestPct);
          cycleActive = false;
          pulsesThisCycle = 0;
          changeState(MONITORING);
        }
      }
      break;

    case FAULT:
      pumpOff();   // Make certain the pump stays off
      break;

    case PAUSED:
      pumpOff();
      break;
  }

    networkTask(now);
updateLed(now);

  if (now - lastStatus >= statusInterval) {
    lastStatus = now;
    printStatus();
  }
}
