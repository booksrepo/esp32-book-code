/*
  Project 1: Blink
  Blinks the built-in LED once per second.
*/

const int ledPin = 2;   // The built-in LED is on GPIO 2

void setup() {
  pinMode(ledPin, OUTPUT);   // Set the LED pin as an output
}

void loop() {
  digitalWrite(ledPin, HIGH);   // Turn the LED on
  delay(1000);                  // Wait one second
  digitalWrite(ledPin, LOW);    // Turn the LED off
  delay(1000);                  // Wait one second
}
