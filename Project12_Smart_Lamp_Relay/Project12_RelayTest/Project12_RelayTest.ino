/*
  Project 12, Stage 1: Relay Test
  Clicks the relay on and off a few times, slowly,
  so you can discover whether your module is active-LOW or active-HIGH.
*/

const int relayPin = 26;

// Active-LOW module (most common). Swap these if yours is active-HIGH.
const int RELAY_ON  = LOW;
const int RELAY_OFF = HIGH;

void setup() {
  Serial.begin(115200);
  delay(1000);

  // Set the "off" level BEFORE making the pin an output,
  // so the relay does not click when the pin is configured.
  digitalWrite(relayPin, RELAY_OFF);
  pinMode(relayPin, OUTPUT);

  Serial.println("Relay test: 3 on-off cycles, 3 seconds apart.");

  for (int i = 1; i <= 3; i++) {
    Serial.printf("Cycle %d: ON\n", i);
    digitalWrite(relayPin, RELAY_ON);
    delay(3000);

    Serial.printf("Cycle %d: OFF\n", i);
    digitalWrite(relayPin, RELAY_OFF);
    delay(3000);
  }

  Serial.println("Test complete.");
}

void loop() {
  // Nothing here: the test runs once.
}
