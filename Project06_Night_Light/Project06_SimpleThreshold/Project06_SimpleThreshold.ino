/*
  Project 6, Stage 2: Simple Threshold
  Turns the LED on when it is dark, using ONE threshold.
  Watch what happens near the threshold.
*/

const int ldrPin = 34;
const int ledPin = 4;

const int threshold = 1500;   // Replace with a value from your own calibration

void setup() {
  Serial.begin(115200);
  pinMode(ledPin, OUTPUT);
}

void loop() {
  int lightLevel = analogRead(ldrPin);

  if (lightLevel < threshold) {
    digitalWrite(ledPin, HIGH);   // Dark: lamp on
  } else {
    digitalWrite(ledPin, LOW);    // Bright: lamp off
  }

  Serial.println(lightLevel);
  delay(100);
}
