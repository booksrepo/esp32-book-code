/*
  Project 2: Short Press vs. Long Press
  Short press toggles the LED. Long press (over 1 second) prints a message.
*/

const int buttonPin = 27;
const int ledPin = 4;
const unsigned long debounceDelay = 50;
const unsigned long longPressTime = 1000;   // 1 second

bool ledState = false;
int stableButtonState = HIGH;
int lastReading = HIGH;
unsigned long lastChangeTime = 0;
unsigned long pressStartTime = 0;

void setup() {
  Serial.begin(115200);
  pinMode(buttonPin, INPUT_PULLUP);
  pinMode(ledPin, OUTPUT);
}

void loop() {
  int reading = digitalRead(buttonPin);

  if (reading != lastReading) {
    lastChangeTime = millis();
  }

  if ((millis() - lastChangeTime) > debounceDelay) {
    if (reading != stableButtonState) {
      stableButtonState = reading;

      if (stableButtonState == LOW) {
        pressStartTime = millis();            // Button just went down
      } else {
        unsigned long heldFor = millis() - pressStartTime;   // Button released
        if (heldFor >= longPressTime) {
          Serial.println("Long press detected!");
        } else {
          ledState = !ledState;
          digitalWrite(ledPin, ledState);
          Serial.println("Short press: toggled LED");
        }
      }
    }
  }

  lastReading = reading;
}
