/*
  Project 1: Non-Blocking Blink
  Blinks an LED using millis() instead of delay().
*/

const int ledPin = 4;
const unsigned long interval = 1000;   // Time between changes (ms)

unsigned long previousMillis = 0;      // When we last changed the LED
bool ledState = false;                 // Is the LED currently on?

void setup() {
  pinMode(ledPin, OUTPUT);
}

void loop() {
  unsigned long currentMillis = millis();

  if (currentMillis - previousMillis >= interval) {
    previousMillis = currentMillis;   // Remember when this change happened
    ledState = !ledState;             // Flip the state
    digitalWrite(ledPin, ledState);
  }

  // Other code could go here and would run constantly,
  // because nothing is waiting.
}
