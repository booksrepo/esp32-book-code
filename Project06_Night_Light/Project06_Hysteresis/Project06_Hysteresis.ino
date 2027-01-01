/*
  Project 6, Stage 3: Hysteresis
  Uses TWO thresholds and a remembered state to stop flickering.
*/

const int ldrPin = 34;
const int ledPin = 4;

const int darkThreshold  = 1200;   // Below this: it becomes DARK
const int lightThreshold = 1800;   // Above this: it becomes LIGHT

const int numSamples = 16;

bool isDark = false;   // Remembers the current condition

int readLight() {
  long total = 0;
  for (int i = 0; i < numSamples; i++) {
    total += analogRead(ldrPin);
    delay(1);
  }
  return total / numSamples;
}

void setup() {
  Serial.begin(115200);
  pinMode(ledPin, OUTPUT);
}

void loop() {
  int lightLevel = readLight();

  // Hysteresis: change the state only when a threshold is clearly crossed
  if (!isDark && lightLevel < darkThreshold) {
    isDark = true;
    Serial.println("It got dark. Lamp ON.");
  } else if (isDark && lightLevel > lightThreshold) {
    isDark = false;
    Serial.println("It got light. Lamp OFF.");
  }

  digitalWrite(ledPin, isDark ? HIGH : LOW);

  Serial.print("Light: ");
  Serial.println(lightLevel);

  delay(200);
}
