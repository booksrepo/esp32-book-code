/*
  Project 13, Stage 1: Sensor Calibration
  Prints the averaged raw reading of the soil moisture sensor.
*/

const int moisturePin = 34;

int readRaw() {
  long total = 0;
  for (int i = 0; i < 16; i++) {
    total += analogRead(moisturePin);
    delay(2);
  }
  return total / 16;
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("Soil sensor calibration. Higher number = drier.");
}

void loop() {
  Serial.print("Raw reading: ");
  Serial.println(readRaw());
  delay(500);
}
