/*
  Project 2, Version 1: Hold to Light
  The LED glows only while the button is held down.
*/

const int buttonPin = 27;   // Button connected between GPIO 27 and GND
const int ledPin = 4;       // LED connected to GPIO 4 through a resistor

void setup() {
  Serial.begin(115200);
  pinMode(buttonPin, INPUT_PULLUP);   // Use the internal pull-up resistor
  pinMode(ledPin, OUTPUT);
}

void loop() {
  int buttonState = digitalRead(buttonPin);   // Read the button

  if (buttonState == LOW) {          // LOW means the button is pressed
    digitalWrite(ledPin, HIGH);      // Light the LED
  } else {
    digitalWrite(ledPin, LOW);       // Turn the LED off
  }
}
