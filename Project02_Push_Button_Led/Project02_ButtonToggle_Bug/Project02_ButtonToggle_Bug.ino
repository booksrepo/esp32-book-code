/*
  Project 2, Version 2: Toggle (with a bug)
  Each press should flip the LED, but contact bounce
  causes unreliable behavior.
*/

const int buttonPin = 27;
const int ledPin = 4;

bool ledState = false;       // Is the LED on?
int lastButtonState = HIGH;  // The button reading from the previous pass
int pressCount = 0;          // How many presses we have detected

void setup() {
  Serial.begin(115200);
  pinMode(buttonPin, INPUT_PULLUP);
  pinMode(ledPin, OUTPUT);
}

void loop() {
  int buttonState = digitalRead(buttonPin);

  // Detect the moment the button goes from not pressed (HIGH) to pressed (LOW)
  if (lastButtonState == HIGH && buttonState == LOW) {
    ledState = !ledState;                 // Flip the LED state
    digitalWrite(ledPin, ledState);
    pressCount++;
    Serial.print("Press detected! Count = ");
    Serial.println(pressCount);
  }

  lastButtonState = buttonState;   // Remember for the next pass
}
