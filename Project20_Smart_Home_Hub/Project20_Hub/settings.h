// settings.h: everything you might want to tune, in one place.
#pragma once
#include <Arduino.h>

// Set to false for Stage 2 (no network). Set to true for Stage 3.
const bool ENABLE_NETWORK = true;

// ---------- Pins ----------
const int PIN_DHT    = 4;
const int PIN_PIR    = 13;
const int PIN_LDR    = 34;
const int PIN_LAMP   = 26;
const int PIN_FAN    = 25;
const int PIN_BUTTON = 27;
const int PIN_LED    = 2;
#define DHTTYPE DHT22

// ---------- Relay type (swap if your module is active-HIGH) ----------
const int RELAY_ON  = LOW;
const int RELAY_OFF = HIGH;

// ---------- Rules ----------
const int   DARK_BELOW  = 1200;     // Calibrate as in Project 6
const int   LIGHT_ABOVE = 1800;
const float FAN_ON_C    = 28.0;
const float FAN_OFF_C   = 26.0;
const unsigned long MOTION_LAMP_MS = 120000UL;   // Lamp stays on this long after motion
const int NIGHT_START_HOUR = 22;
const int NIGHT_END_HOUR   = 6;
const unsigned long ALERT_COOLDOWN_MS = 60000UL;

// ---------- Protection ----------
const unsigned long LAMP_MIN_GAP_MS = 1000;
const unsigned long FAN_MIN_GAP_MS  = 5000;
const unsigned long WARMUP_MS       = 30000;     // PIR warm-up
const int           BAD_READS_FOR_FAULT = 3;

// ---------- Timing ----------
const unsigned long SENSOR_INTERVAL_MS = 2500;
const unsigned long RULES_INTERVAL_MS  = 1000;
const unsigned long LONG_PRESS_MS      = 2000;

// Any Unix time before this means "the clock is not set"
const time_t MIN_VALID_TIME = 1700000000;
