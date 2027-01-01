/*
  Project 17, Stage 1: Advertise
  Makes the ESP32 visible to Bluetooth scanners as "ESP32-Lamp".
*/

#include <BLEDevice.h>

void setup() {
  Serial.begin(115200);
  delay(1000);

  BLEDevice::init("ESP32-Lamp");                 // Start Bluetooth with this name

  BLEAdvertising *advertising = BLEDevice::getAdvertising();
  advertising->setScanResponse(true);            // Also answer when a scanner asks for more
  BLEDevice::startAdvertising();

  Serial.println("Advertising as ESP32-Lamp. Scan with your phone.");
}

void loop() {
  delay(1000);   // Nothing to do yet
}
