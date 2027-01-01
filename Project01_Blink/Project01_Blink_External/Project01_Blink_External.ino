/*
  Project 1: Blink (External LED)
  Blinks an LED connected to GPIO 4 through a 220 ohm resistor.
*/

const int ledPin = 4;        // GPIO pin connected to the LED
const int onTime = 1000;     // How long the LED stays on (milliseconds)
const int offTime = 1000;    // How long the LED stays off (milliseconds)

void setup() {
  Serial.begin(115200);
  pinMode(ledPin, OUTPUT);
  Serial.println("Blink project started.");
}

void loop() {
  digitalWrite(ledPin, HIGH);
  Serial.println("LED ON");
  delay(onTime);

  digitalWrite(ledPin, LOW);
  Serial.println("LED OFF");
  delay(offTime);
}
