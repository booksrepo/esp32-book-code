/*
  Project 14, Stage 1: Fan On/Off Test
  Switches the fan fully on and off through the MOSFET.
*/

const int fanPin = 16;

void setup() {
  Serial.begin(115200);
  delay(1000);

  pinMode(fanPin, OUTPUT);
  digitalWrite(fanPin, LOW);

  Serial.println("Fan test: three on/off cycles.");

  for (int i = 1; i <= 3; i++) {
    Serial.printf("Cycle %d: fan ON\n", i);
    digitalWrite(fanPin, HIGH);
    delay(4000);

    Serial.printf("Cycle %d: fan OFF\n", i);
    digitalWrite(fanPin, LOW);
    delay(3000);
  }

  Serial.println("Test complete.");
}

void loop() {
  // Nothing here: the test runs once.
}
