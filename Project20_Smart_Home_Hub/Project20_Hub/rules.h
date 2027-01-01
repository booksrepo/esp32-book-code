// rules.h: the automation logic (layer 3). It runs with or without a network.
#pragma once
#include <time.h>

void publishMotion();    // Defined in comms.h
void publishStates();    // Defined in comms.h

bool awayMode = false;
bool fanWanted = false;
bool awayAlerted = false;
unsigned long lastAwayAlert = 0;

// The local hour (0..23), or -1 if the clock is not set
int localHour() {
  time_t now = time(nullptr);
  if (now < MIN_VALID_TIME) return -1;
  struct tm t;
  localtime_r(&now, &t);
  return t.tm_hour;
}

// Is it night? With no clock, answer "yes" and let darkness decide.
bool nightNow() {
  int h = localHour();
  if (h < 0) return true;
  return (h >= NIGHT_START_HOUR || h < NIGHT_END_HOUR);
}

void setAway(bool on, const char *source) {
  awayMode = on;
  awayAlerted = false;
  prefs.putBool("away", on);
  logEvent(String("Away mode ") + (on ? "ON" : "OFF") + " (" + source + ")", true);
  publishStates();
}

// Called once for each motion event (after the PIR warm-up)
void onMotionEvent(unsigned long now) {
  if (awayMode && (!awayAlerted || now - lastAwayAlert > ALERT_COOLDOWN_MS)) {
    awayAlerted = true;
    lastAwayAlert = now;
    logEvent("AWAY MODE: motion detected!", true);
  }
  publishMotion();
}

void evaluateRules(unsigned long now) {
  // ----- R1 and R3: the lamp -----
  bool recentMotion = haveMotion && (now - lastMotionMs) < MOTION_LAMP_MS;
  bool darkEnough = (faultBits & FAULT_LIGHT) ? true : isDark;   // Sensor fault: ignore darkness
  bool lampWant = recentMotion && (awayMode || (darkEnough && nightNow()));
  requestAuto(OUT_LAMP, lampWant);

  // ----- R2: the fan, with hysteresis -----
  if (faultBits & FAULT_DHT) {
    fanWanted = true;                         // FAIL SAFE: this fan cools, so run it
  } else if (!isnan(tempC)) {
    if (!fanWanted && tempC >= FAN_ON_C) fanWanted = true;
    else if (fanWanted && tempC <= FAN_OFF_C) fanWanted = false;
  }
  requestAuto(OUT_FAN, fanWanted);
}
