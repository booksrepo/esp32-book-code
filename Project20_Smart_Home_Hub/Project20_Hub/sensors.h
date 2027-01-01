// sensors.h: reading and VALIDATING the sensors.
#pragma once
#include "DHT.h"

DHT dht(PIN_DHT, DHTTYPE);

float tempC = NAN;
float humPct = NAN;
const float SMOOTHING = 0.3;
int dhtFails = 0;

int  lightRaw = 2000;
int  lightBad = 0;
bool isDark = false;

volatile bool motionFlag = false;
unsigned long lastMotionMs = 0;
bool haveMotion = false;

void IRAM_ATTR onMotionIsr() { motionFlag = true; }   // Raise a flag. Nothing else.

void initSensors() {
  dht.begin();
  pinMode(PIN_PIR, INPUT);
  attachInterrupt(digitalPinToInterrupt(PIN_PIR), onMotionIsr, RISING);
}

void readTempHum() {
  float t = dht.readTemperature();
  float h = dht.readHumidity();

  if (isnan(t) || isnan(h)) {
    if (++dhtFails >= BAD_READS_FOR_FAULT) setFault(FAULT_DHT, true);
    return;
  }
  dhtFails = 0;
  setFault(FAULT_DHT, false);

  tempC = isnan(tempC) ? t : tempC + SMOOTHING * (t - tempC);   // Smooth the temperature
  humPct = h;
}

void readLight() {
  long total = 0;
  for (int i = 0; i < 8; i++) { total += analogRead(PIN_LDR); delay(1); }
  int raw = total / 8;

  if (raw < 30 || raw > 4060) {            // Shorted or disconnected: implausible
    if (++lightBad >= BAD_READS_FOR_FAULT) setFault(FAULT_LIGHT, true);
    return;
  }
  lightBad = 0;
  setFault(FAULT_LIGHT, false);
  lightRaw = raw;

  // Hysteresis, as in Project 6
  if (!isDark && raw < DARK_BELOW) isDark = true;
  else if (isDark && raw > LIGHT_ABOVE) isDark = false;
}
