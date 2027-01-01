/*
  Project 19, Stage 2: Lock Test
  Pulses the solenoid three times, with a hard limit on how long it can stay on.
*/

const int lockPin = 16;
const unsigned long pulseMs = 2000;          // Energize for 2 seconds
const unsigned long maxEnergizedMs = 5000;   // Absolute limit

void setup() {
  Serial.begin(115200);
  delay(1000);

  digitalWrite(lockPin, LOW);   // De-energized BEFORE the pin becomes an output
  pinMode(lockPin, OUTPUT);

  Serial.println("Lock test: three pulses, 6 seconds apart.");

  for (int i = 1; i <= 3; i++) {
    delay(6000);

    unsigned long pulse = min(pulseMs, maxEnergizedMs);   // Never exceed the hard limit
    Serial.printf("Pulse %d: energized for %lu ms\n", i, pulse);
    digitalWrite(lockPin, HIGH);
    delay(pulse);
    digitalWrite(lockPin, LOW);
    Serial.println("De-energized.");
  }

  Serial.println("Test complete. Check that the solenoid is NOT warm.");
}

void loop() {
  // Nothing here: the test runs once.
}
