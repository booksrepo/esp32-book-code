/*
  Project 6: Automatic Night Light
  - Turns on in the dark, with hysteresis to prevent flicker
  - Fades smoothly, and glows brighter as the room gets darker
  - A button cycles through AUTO, FORCE_ON and FORCE_OFF modes
  (Written for ESP32 Arduino core 3.x)
*/

// ---------- Pins ----------
const int ldrPin    = 34;   // Voltage divider output
const int ledPin    = 4;    // LED through a 220 ohm resistor
const int buttonPin = 27;   // Mode button (to GND)

// ---------- Settings (adjust using your own calibration) ----------
const int darkThreshold  = 1200;   // Below this: it becomes dark
const int lightThreshold = 1800;   // Above this: it becomes light

const int minBrightness = 40;      // Dimmest glow when it is only just dark
const int maxBrightness = 255;     // Brightest glow when it is very dark

const unsigned long fadeInterval = 10;   // Update the fade every 10 ms
const int fadeStep = 2;                  // Brightness change per update

const int numSamples = 16;
const unsigned long debounceDelay = 50;

// ---------- PWM ----------
const int pwmFreq = 5000;
const int pwmResolution = 8;

// ---------- Modes ----------
enum Mode { AUTO, FORCE_ON, FORCE_OFF };
Mode mode = AUTO;

// ---------- Variables ----------
bool isDark = false;
int currentBrightness = 0;             // What the LED is doing now (0 to 255)
unsigned long lastFadeTime = 0;
unsigned long lastReportTime = 0;

// Average several readings to reduce noise
int readLight() {
  long total = 0;
  for (int i = 0; i < numSamples; i++) {
    total += analogRead(ldrPin);
    delay(1);
  }
  return total / numSamples;
}

// Debounced button: returns true once per press
bool buttonPressed() {
  static int lastReading = HIGH;
  static int stableState = HIGH;
  static unsigned long lastChange = 0;

  int reading = digitalRead(buttonPin);
  if (reading != lastReading) {
    lastChange = millis();
    lastReading = reading;
  }

  if ((millis() - lastChange) > debounceDelay && reading != stableState) {
    stableState = reading;
    if (stableState == LOW) {
      return true;
    }
  }
  return false;
}

const char* modeName(Mode m) {
  switch (m) {
    case AUTO:      return "AUTO";
    case FORCE_ON:  return "FORCE ON";
    case FORCE_OFF: return "FORCE OFF";
  }
  return "?";
}

void setup() {
  Serial.begin(115200);
  pinMode(buttonPin, INPUT_PULLUP);
  ledcAttach(ledPin, pwmFreq, pwmResolution);
  ledcWrite(ledPin, 0);

  Serial.println("Night light ready.");
  Serial.print("Mode: ");
  Serial.println(modeName(mode));
}

void loop() {
  unsigned long now = millis();

  // --- 1. Button: cycle through the modes ---
  if (buttonPressed()) {
    mode = (Mode)((mode + 1) % 3);
    Serial.print("Mode: ");
    Serial.println(modeName(mode));
  }

  // --- 2. Read the light and update the dark/light state (hysteresis) ---
  int lightLevel = readLight();

  if (!isDark && lightLevel < darkThreshold) {
    isDark = true;
  } else if (isDark && lightLevel > lightThreshold) {
    isDark = false;
  }

  // --- 3. Decide the target brightness ---
  int targetBrightness = 0;

  switch (mode) {
    case AUTO:
      if (isDark) {
        // Darker room = brighter lamp
        int level = constrain(lightLevel, 0, darkThreshold);
        targetBrightness = map(level, 0, darkThreshold, maxBrightness, minBrightness);
      }
      break;
    case FORCE_ON:
      targetBrightness = maxBrightness;
      break;
    case FORCE_OFF:
      targetBrightness = 0;
      break;
  }

  // --- 4. Fade smoothly toward the target ---
  if (now - lastFadeTime >= fadeInterval) {
    lastFadeTime = now;

    if (currentBrightness < targetBrightness) {
      currentBrightness = min(currentBrightness + fadeStep, targetBrightness);
    } else if (currentBrightness > targetBrightness) {
      currentBrightness = max(currentBrightness - fadeStep, targetBrightness);
    }

    // Square the value so the fade looks even to the eye (see Project 3)
    int duty = (currentBrightness * currentBrightness) / 255;
    ledcWrite(ledPin, duty);
  }

  // --- 5. Report to the Serial Monitor twice a second ---
  if (now - lastReportTime >= 500) {
    lastReportTime = now;
    Serial.print("Light: ");
    Serial.print(lightLevel);
    Serial.print("   Dark: ");
    Serial.print(isDark ? "yes" : "no");
    Serial.print("   Target: ");
    Serial.print(targetBrightness);
    Serial.print("   Current: ");
    Serial.println(currentBrightness);
  }
}
