/*
  Project 4, Stage 1: DHT22 Test
  Reads temperature and humidity and prints them to the Serial Monitor.
*/

#include "DHT.h"

#define DHTPIN 4          // The pin connected to the DHT22 data line
#define DHTTYPE DHT22     // Change to DHT11 if you have the cheaper sensor

DHT dht(DHTPIN, DHTTYPE);

void setup() {
  Serial.begin(115200);
  Serial.println("DHT22 test starting...");
  dht.begin();
}

void loop() {
  delay(2000);   // The DHT22 can only be read every 2 seconds

  float humidity = dht.readHumidity();
  float temperature = dht.readTemperature();   // Celsius by default

  // Check whether the sensor responded properly
  if (isnan(humidity) || isnan(temperature)) {
    Serial.println("Failed to read from the DHT sensor! Check wiring.");
    return;   // Skip the rest of this pass
  }

  float heatIndex = dht.computeHeatIndex(temperature, humidity, false);

  Serial.print("Temperature: ");
  Serial.print(temperature, 1);
  Serial.print(" °C   Humidity: ");
  Serial.print(humidity, 1);
  Serial.print(" %   Feels like: ");
  Serial.print(heatIndex, 1);
  Serial.println(" °C");
}
