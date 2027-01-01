/*
  Project 3, Stage 1: Read the Potentiometer
  Prints the raw analog value and voltage to the Serial Monitor.
*/

const int potPin = 34;   // Potentiometer wiper connected to GPIO 34

void setup() {
  Serial.begin(115200);
}

void loop() {
  int rawValue = analogRead(potPin);              // 0 to 4095
  float voltage = rawValue * (3.3 / 4095.0);      // Convert to volts

  Serial.print("Raw: ");
  Serial.print(rawValue);
  Serial.print("   Voltage: ");
  Serial.print(voltage, 2);                       // 2 decimal places
  Serial.println(" V");

  delay(200);
}
