/*
  Project 14, Stage 3: Thermostat
  Fan speed follows the temperature, with hysteresis, smoothing,
  speed ramping, and a kick-start. (ESP32 Arduino core 3.x)
*/

#include "DHT.h"

#define DHTPIN 4
#define DHTTYPE DHT22

// ---------- Fan ----------
const int fanPin = 16;
const int pwmFreq = 25000;
const int pwmResolution = 8;

// ---------- Thermostat settings: TUNE THESE ----------
const float setpointC     = 28.0;   // Fan starts at this temperature
const float hysteresisC   = 2.0;    // Fan stops at (setpoint - hysteresis)
const float rampRangeC    = 6.0;    // Full speed at (setpoint + rampRange)
const int   minSpeedPct   = 35;     // From your Stage 2 results
const int   failSafePct   = 60;     // Speed if the sensor fails
const unsigned long kickStartMs = 1000;

// ---------- Timing ----------
const unsigned long sensorInterval = 2500;
const unsigned long reportInterval = 5000;

// ---------- Variables ----------
DHT dht(DHTPIN, DHTTYPE);

float smoothedTemp = NAN;
const float alpha = 0.3;          // Smoothing: weight of each new reading
int failedReads = 0;
bool sensorFault = false;

bool fanActive = false;           // The hysteresis state
int  currentPct = 0;              // What the fan is doing now
bool kicking = false;
unsigned long kickUntil = 0;

unsigned long lastSensor = 0;
unsigned long lastReport = 0;
unsigned long lastStep = 0;

void writeDuty(int percent) {
  ledcWrite(fanPin, map(constrain(percent, 0, 100), 0, 100, 0, 255));
}

// Decide the speed the fan SHOULD be running at
int computeTargetPct() {
  if (sensorFault) return failSafePct;

  // Hysteresis: decide whether the fan runs at all
  if (!fanActive && smoothedTemp >= setpointC) {
    fanActive = true;
  } else if (fanActive && smoothedTemp <= setpointC - hysteresisC) {
    fanActive = false;
  }
  if (!fanActive) return 0;

  // Proportional ramp: decide how fast
  float fraction = (smoothedTemp - setpointC) / rampRangeC;
  fraction = constrain(fraction, 0.0f, 1.0f);
  return minSpeedPct + (int)(fraction * (100 - minSpeedPct) + 0.5f);
}

// Move the fan toward the target gently, with a kick-start from standstill
void updateFan(int targetPct, unsigned long now) {
  if (targetPct <= 0) {
    currentPct = 0;
    kicking = false;
    writeDuty(0);
    return;
  }

  if (currentPct == 0) {          // Starting from standstill
    currentPct = targetPct;
    kicking = true;
    kickUntil = now + kickStartMs;
  } else if (now - lastStep >= 100) {   // Ramp: at most 5 points per 100 ms
    lastStep = now;
    if (currentPct < targetPct) currentPct = min(currentPct + 5, targetPct);
    else if (currentPct > targetPct) currentPct = max(currentPct - 5, targetPct);
  }

  if (kicking && (long)(now - kickUntil) >= 0) kicking = false;

  writeDuty(kicking ? 100 : currentPct);
}

void readSensor() {
  float t = dht.readTemperature();

  if (isnan(t)) {
    failedReads++;
    Serial.printf("Sensor read failed (%d in a row)\n", failedReads);
    if (failedReads >= 3) sensorFault = true;
    return;
  }

  failedReads = 0;
  sensorFault = false;

  // Exponential moving average
  if (isnan(smoothedTemp)) smoothedTemp = t;
  else smoothedTemp = smoothedTemp + alpha * (t - smoothedTemp);
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  ledcAttach(fanPin, pwmFreq, pwmResolution);
  ledcWrite(fanPin, 0);
  dht.begin();

  Serial.printf("Thermostat: on at %.1f C, off at %.1f C, full speed at %.1f C\n",
                setpointC, setpointC - hysteresisC, setpointC + rampRangeC);
}

void loop() {
  unsigned long now = millis();

  if (now - lastSensor >= sensorInterval) {
    lastSensor = now;
    readSensor();
  }

  int target = 0;
  if (!isnan(smoothedTemp) || sensorFault) {
    target = computeTargetPct();
  } else {
    target = failSafePct;   // No reading yet: use the safe speed
  }
  updateFan(target, now);

  if (now - lastReport >= reportInterval) {
    lastReport = now;
    Serial.printf("Temp %.1f C | target %d%% | fan %d%%%s%s\n",
                  smoothedTemp, target, currentPct,
                  kicking ? " (kick-start)" : "",
                  sensorFault ? " | SENSOR FAULT" : "");
  }
}
