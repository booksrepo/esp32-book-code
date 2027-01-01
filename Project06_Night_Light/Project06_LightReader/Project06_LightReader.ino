/*
  Project 6, Stage 1: Light Reader
  Prints the raw light level so you can choose your thresholds.
  Higher number = brighter.
*/

const int ldrPin = 34;

void setup() {
  Serial.begin(115200);
}

void loop() {
  int lightLevel = analogRead(ldrPin);   // 0 (dark) to 4095 (bright)

  Serial.print("Light level: ");
  Serial.println(lightLevel);

  delay(300);
}
