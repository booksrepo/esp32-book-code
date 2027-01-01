// outputs.h: the ONLY code that touches the relays.
#pragma once
#include <Preferences.h>

Preferences prefs;

enum OutMode : uint8_t { M_AUTO, M_ON, M_OFF };
const char *modeName(OutMode m) { return m == M_AUTO ? "auto" : (m == M_ON ? "on" : "off"); }

struct Output {
  const char *name;
  int pin;
  unsigned long minGapMs;
  bool on;
  bool hasSwitched;
  unsigned long lastSwitch;
  OutMode mode;
};

const int OUT_LAMP = 0, OUT_FAN = 1, NUM_OUT = 2;

Output outs[NUM_OUT] = {
  {"lamp", PIN_LAMP, LAMP_MIN_GAP_MS, false, false, 0, M_AUTO},
  {"fan",  PIN_FAN,  FAN_MIN_GAP_MS,  false, false, 0, M_AUTO},
};

void onOutputChanged(int index);   // Defined in comms.h

// THE ONE FUNCTION THAT SWITCHES A RELAY
bool setOutput(int i, bool on, const char *source) {
  Output &o = outs[i];
  if (o.on == on) return true;

  unsigned long now = millis();
  if (o.hasSwitched && (now - o.lastSwitch) < o.minGapMs) {
    Serial.printf("[%s] %s refused: switching too fast\n", source, o.name);
    return false;
  }

  o.on = on;
  o.hasSwitched = true;
  o.lastSwitch = now;
  digitalWrite(o.pin, on ? RELAY_ON : RELAY_OFF);

  logEvent(String(o.name) + (on ? " ON (" : " OFF (") + source + ")", false);
  onOutputChanged(i);
  return true;
}

// Rules may only act on outputs that are in AUTO mode
void requestAuto(int i, bool want) {
  if (outs[i].mode == M_AUTO) setOutput(i, want, "rule");
}

// A person (button, dashboard, MQTT) changes the mode
void setMode(int i, OutMode m, const char *source) {
  outs[i].mode = m;
  // Save it, but NEVER save "forced on": the hub does not power up into ON
  prefs.putUChar(i == OUT_LAMP ? "mlamp" : "mfan", (uint8_t)(m == M_ON ? M_AUTO : m));
  if (m == M_ON)  setOutput(i, true, source);
  if (m == M_OFF) setOutput(i, false, source);
  logEvent(String(outs[i].name) + " mode: " + modeName(m) + " (" + source + ")", false);
  onOutputChanged(i);
}

void initOutputs() {
  for (int i = 0; i < NUM_OUT; i++) {
    digitalWrite(outs[i].pin, RELAY_OFF);   // SAFE BOOT: off before the pin is an output
    pinMode(outs[i].pin, OUTPUT);
    uint8_t m = prefs.getUChar(i == OUT_LAMP ? "mlamp" : "mfan", M_AUTO);
    outs[i].mode = (m <= M_OFF) ? (OutMode)m : M_AUTO;
  }
}
