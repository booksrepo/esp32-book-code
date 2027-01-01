/*
  I2C Scanner
  Checks every I2C address and reports which devices respond.
*/

#include <Wire.h>

void setup() {
  Serial.begin(115200);
  Wire.begin(21, 22);   // SDA = GPIO 21, SCL = GPIO 22
  delay(1000);
  Serial.println("Scanning for I2C devices...");
}

void loop() {
  int devicesFound = 0;

  for (byte address = 1; address < 127; address++) {
    Wire.beginTransmission(address);
    byte error = Wire.endTransmission();

    if (error == 0) {   // 0 means a device acknowledged
      Serial.print("Device found at address 0x");
      if (address < 16) Serial.print("0");
      Serial.println(address, HEX);
      devicesFound++;
    }
  }

  if (devicesFound == 0) {
    Serial.println("No I2C devices found. Check wiring.");
  }

  Serial.println("Scan complete.\n");
  delay(5000);   // Scan again in 5 seconds
}
