/*
  Project 3: Breathing LED
  Fades an LED smoothly up and down. (Core 3.x)
*/

const int ledPin = 4;
const int pwmFreq = 5000;
const int pwmResolution = 8;

void setup() {
  ledcAttach(ledPin, pwmFreq, pwmResolution);
}

void loop() {
  // Fade up
  for (int duty = 0; duty <= 255; duty++) {
    ledcWrite(ledPin, duty);
    delay(8);
  }

  // Fade down
  for (int duty = 255; duty >= 0; duty--) {
    ledcWrite(ledPin, duty);
    delay(8);
  }
}
