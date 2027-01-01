/*
  Chapter 3: Hello, ESP32
  Prints a greeting and basic chip information
  to the Serial Monitor.
*/

void setup() {
  Serial.begin(115200);   // Start serial communication at 115200 baud
  delay(1000);            // Give the Serial Monitor a moment to connect

  Serial.println();
  Serial.println("Hello, ESP32!");
  Serial.println("--------------------");

  Serial.print("Chip model:    ");
  Serial.println(ESP.getChipModel());

  Serial.print("CPU speed:     ");
  Serial.print(ESP.getCpuFreqMHz());
  Serial.println(" MHz");

  Serial.print("Flash size:    ");
  Serial.print(ESP.getFlashChipSize() / (1024 * 1024));
  Serial.println(" MB");

  Serial.print("Free memory:   ");
  Serial.print(ESP.getFreeHeap());
  Serial.println(" bytes");

  Serial.println("--------------------");
}

void loop() {
  Serial.println("I am alive!");
  delay(2000);   // Wait 2 seconds
}
