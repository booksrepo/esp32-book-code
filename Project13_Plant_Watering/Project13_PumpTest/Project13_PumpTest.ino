/*
  Project 13, Stage 2: Pump Test
  Runs the pump for a fixed time so you can measure the water delivered.
*/

const int relayPin = 26;
const int RELAY_ON  = LOW;    // Active-LOW module. Swap if yours is active-HIGH
const int RELAY_OFF = HIGH;

const unsigned long testDuration = 5000;   // Run the pump for 5 seconds

void setup() {
  Serial.begin(115200);
  delay(1000);

  digitalWrite(relayPin, RELAY_OFF);   // Safe boot: pump off
  pinMode(relayPin, OUTPUT);

  Serial.println("Place the tube outlet over a measuring cup.");
  Serial.println("The pump will start in 10 seconds...");
  delay(10000);

  Serial.println("PUMP ON");
  digitalWrite(relayPin, RELAY_ON);
  delay(testDuration);
  digitalWrite(relayPin, RELAY_OFF);
  Serial.println("PUMP OFF. Measure the water collected.");
}

void loop() {
  // Nothing here: the test runs once.
}
