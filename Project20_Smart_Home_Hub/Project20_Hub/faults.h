// faults.h: the fault register. One byte says what is wrong right now.
#pragma once

void logEvent(const String &text, bool alert);   // Defined in comms.h

enum : uint8_t {
  FAULT_DHT   = 1 << 0,
  FAULT_LIGHT = 1 << 1,
  FAULT_WIFI  = 1 << 2,
  FAULT_MQTT  = 1 << 3,
  FAULT_TIME  = 1 << 4
};

uint8_t faultBits = 0;

const char *faultText(uint8_t bit) {
  switch (bit) {
    case FAULT_DHT:   return "temperature sensor";
    case FAULT_LIGHT: return "light sensor";
    case FAULT_WIFI:  return "Wi-Fi";
    case FAULT_MQTT:  return "MQTT broker";
    case FAULT_TIME:  return "clock (NTP)";
  }
  return "unknown";
}

// Raise or clear a fault. Only CHANGES are logged and alerted.
void setFault(uint8_t bit, bool active) {
  bool was = (faultBits & bit) != 0;
  if (active && !was) {
    faultBits |= bit;
    logEvent(String("FAULT: ") + faultText(bit), true);
  } else if (!active && was) {
    faultBits &= ~bit;
    logEvent(String("Recovered: ") + faultText(bit), true);
  }
}

String faultList() {
  String s;
  for (uint8_t b = 1; b <= FAULT_TIME; b <<= 1) {
    if (faultBits & b) {
      if (s.length()) s += ", ";
      s += faultText(b);
    }
  }
  return s.length() ? s : String("none");
}
