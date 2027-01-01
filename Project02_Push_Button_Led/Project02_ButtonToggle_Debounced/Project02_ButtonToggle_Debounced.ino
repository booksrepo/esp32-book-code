/*
  Project 2, Version 3: Debounced Toggle Switch
  Each press flips the LED on or off, reliably.
*/

const int buttonPin = 27;
const int ledPin = 4;
const unsigned long debounceDelay = 50;   // Milliseconds the signal must be stable

bool ledState = false;                    // Is the LED on?
int stableButtonState = HIGH;             // The last confirmed button state
int lastReading = HIGH;                   // The reading from the previous pass
unsigned long lastChangeTime = 0;         // When the reading last changed
int pressCount = 0;

void setup() {
  Serial.begin(115200);
  pinMode(buttonPin, INPUT_PULLUP);
  pinMode(ledPin, OUTPUT);
  digitalWrite(ledPin, LOW);
}

void loop() {
  int reading = digitalRead(buttonPin);

  // If the reading changed, restart the debounce timer
  if (reading != lastReading) {
    lastChangeTime = millis();
  }

  // If the reading has been stable for longer than the debounce delay...
  if ((millis() - lastChangeTime) > debounceDelay) {

    // ...and it is different from the confirmed state, accept it
    if (reading != stableButtonState) {
      stableButtonState = reading;

      // Act only when the button has been pressed (went LOW)
      if (stableButtonState == LOW) {
        ledState = !ledState;
        digitalWrite(ledPin, ledState);
        pressCount++;
        Serial.print("Press ");
        Serial.print(pressCount);
        Serial.print(": LED is now ");
        Serial.println(ledState ? "ON" : "OFF");
      }
    }
  }

  lastReading = reading;   // Remember for the next pass
}
