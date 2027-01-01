/*
  Project 3, Stage 2: Dimmable Lamp
  A potentiometer controls the brightness of an LED using PWM.
  (Written for ESP32 Arduino core 3.x)
*/

const int potPin = 34;       // Potentiometer wiper
const int ledPin = 4;        // LED through a 220 ohm resistor

const int pwmFreq = 5000;    // PWM frequency in Hz
const int pwmResolution = 8; // 8-bit resolution: values 0 to 255

void setup() {
  Serial.begin(115200);

  // Attach the LED pin to a PWM channel
  ledcAttach(ledPin, pwmFreq, pwmResolution);
}

void loop() {
  int potValue = analogRead(potPin);                 // 0 to 4095
  int brightness = map(potValue, 0, 4095, 0, 255);   // 0 to 255

  ledcWrite(ledPin, brightness);                     // Set the LED brightness

  Serial.print("Pot: ");
  Serial.print(potValue);
  Serial.print("   Brightness: ");
  Serial.println(brightness);

  delay(50);
}
