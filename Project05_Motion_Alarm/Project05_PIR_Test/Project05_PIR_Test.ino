/*
  Project 5, Stage 1: PIR Test
  Reports motion events on the Serial Monitor.
*/

const int pirPin = 13;
const int warmUpSeconds = 30;

int lastState = LOW;

void setup() {
  Serial.begin(115200);
  pinMode(pirPin, INPUT);

  Serial.println("PIR warming up. Please keep still...");
  for (int i = warmUpSeconds; i > 0; i--) {
    Serial.print(i);
    Serial.print(" ");
    delay(1000);
  }
  Serial.println();
  Serial.println("Ready!");
}

void loop() {
  int state = digitalRead(pirPin);

  if (state != lastState) {   // Only report when the state changes
    if (state == HIGH) {
      Serial.println("Motion DETECTED");
    } else {
      Serial.println("Motion ended");
    }
    lastState = state;
  }
}
