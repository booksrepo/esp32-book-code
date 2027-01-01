/*
  Project 20: Smart Home Hub (capstone)
  Layers 0 to 3 (sensors, outputs, supervision, rules) run on their own.
  The network (layer 4) is added on top, and may fail without harming them.
*/

#include "config.h"
#include "settings.h"
#include "faults.h"
#include "outputs.h"
#include "sensors.h"
#include "rules.h"
#include "comms.h"
#include "web.h"   // Added in Stage 3

#include <esp_system.h>

unsigned long lastSensor = 0;
unsigned long lastRules  = 0;

String resetReasonText() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON:   return "power on";
    case ESP_RST_SW:        return "software restart";
    case ESP_RST_PANIC:     return "CRASH (panic)";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:       return "WATCHDOG";
    case ESP_RST_BROWNOUT:  return "BROWNOUT (power problem)";
    case ESP_RST_DEEPSLEEP: return "wake from deep sleep";
    default:                return "other";
  }
}

bool unexpectedReset() {
  esp_reset_reason_t r = esp_reset_reason();
  return r == ESP_RST_PANIC || r == ESP_RST_INT_WDT || r == ESP_RST_TASK_WDT ||
         r == ESP_RST_WDT || r == ESP_RST_BROWNOUT;
}

// ---------- The local button ----------
// Short press: cycle the lamp AUTO -> ON -> OFF -> AUTO.   Long press: toggle away mode.
void handleButton(unsigned long now) {
  static bool wasDown = false, longDone = false;
  static unsigned long downSince = 0;

  bool down = (digitalRead(PIN_BUTTON) == LOW);
  if (down && !wasDown) {
    wasDown = true; longDone = false; downSince = now;
  } else if (down && wasDown && !longDone && (now - downSince) >= LONG_PRESS_MS) {
    longDone = true;
    setAway(!awayMode, "button");
  } else if (!down && wasDown) {
    wasDown = false;
    if (!longDone && (now - downSince) >= 50) {
      OutMode next = (OutMode)((outs[OUT_LAMP].mode + 1) % 3);
      setMode(OUT_LAMP, next, "button");
    }
  }
}

// ---------- The status LED ----------
void statusLed(unsigned long now) {
  bool on;
  if (faultBits)      on = ((now / 150) % 2) == 0;                      // Fast blink: a fault
  else if (awayMode)  { unsigned long t = now % 2000; on = (t < 100) || (t > 300 && t < 400); }  // Double blink: away
  else                on = (now % 4000) < 80;                           // Heartbeat
  digitalWrite(PIN_LED, on ? HIGH : LOW);
}

void setup() {
  Serial.begin(115200);
  delay(500);

  prefs.begin("hub", false);
  initOutputs();                         // Relays safe and off FIRST
  initSensors();
  pinMode(PIN_BUTTON, INPUT_PULLUP);
  pinMode(PIN_LED, OUTPUT);
  awayMode = prefs.getBool("away", false);

  if (ENABLE_NETWORK) { initNetwork(); initWeb(); } //  // Added in Stage 3

  logEvent("Hub started. Reset reason: " + resetReasonText() +
           (unexpectedReset() ? "  <<< UNEXPECTED RESTART" : ""), unexpectedReset());
}

void loop() {
  unsigned long now = millis();

  handleButton(now);                     // Local control comes first

  if (motionFlag) {                      // Motion, from the interrupt
    motionFlag = false;
    if (now > WARMUP_MS) {
      lastMotionMs = now;
      haveMotion = true;
      onMotionEvent(now);
    }
  }

  if (now - lastSensor >= SENSOR_INTERVAL_MS) {
    lastSensor = now;
    readTempHum();
    readLight();
  }

  if (now - lastRules >= RULES_INTERVAL_MS) {
    lastRules = now;
    evaluateRules(now);
  }

  if (ENABLE_NETWORK) { networkLoop(now); server.handleClient(); } //   // Added in Stage 3

  statusLed(now);

  // A Serial status line every 10 seconds
  static unsigned long lastPrint = 0;
  if (now - lastPrint >= 10000) {
    lastPrint = now;
    Serial.printf("T=%.1fC H=%.0f%% light=%d dark=%d lamp=%s(%s) fan=%s(%s) away=%d faults=%s\n",
                  tempC, humPct, lightRaw, isDark,
                  outs[0].on ? "ON" : "off", modeName(outs[0].mode),
                  outs[1].on ? "ON" : "off", modeName(outs[1].mode),
                  awayMode, faultList().c_str());
  }
}
