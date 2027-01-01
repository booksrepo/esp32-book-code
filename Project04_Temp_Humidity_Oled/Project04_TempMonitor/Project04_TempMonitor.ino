/*
  Project 4: Temperature and Humidity Monitor
  Shows live DHT22 readings on an SSD1306 OLED, with min/max temperature.
*/

#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include "DHT.h"

// ---------- Settings ----------
#define DHTPIN 4
#define DHTTYPE DHT22

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1
#define SCREEN_ADDRESS 0x3C

const unsigned long readInterval = 2000;   // Read the sensor every 2 seconds

// ---------- Objects ----------
DHT dht(DHTPIN, DHTTYPE);
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// ---------- Variables ----------
unsigned long lastReadTime = 0;
float minTemp = 1000;     // Start high so the first reading becomes the minimum
float maxTemp = -1000;    // Start low so the first reading becomes the maximum

// Draw a small degree circle after the cursor, then the letter C
void printCelsius() {
  int x = display.getCursorX() + 3;
  int y = display.getCursorY() + 2;
  display.drawCircle(x, y, 2, SSD1306_WHITE);
  display.setCursor(x + 5, display.getCursorY());
  display.print("C");
}

void showError() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("Sensor error!");
  display.println();
  display.println("Check the DHT22");
  display.println("wiring.");
  display.display();
}

void showReadings(float temperature, float humidity) {
  display.clearDisplay();

  // Title
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.print("Temp & Humidity");

  // Temperature
  display.setTextSize(2);
  display.setCursor(0, 14);
  display.print(temperature, 1);
  printCelsius();

  // Humidity
  display.setTextSize(2);
  display.setCursor(0, 36);
  display.print(humidity, 1);
  display.print(" %");

  // Minimum and maximum
  display.setTextSize(1);
  display.setCursor(0, 56);
  display.print("Lo ");
  display.print(minTemp, 1);
  display.print("  Hi ");
  display.print(maxTemp, 1);

  display.display();
}

void setup() {
  Serial.begin(115200);
  Wire.begin(21, 22);
  dht.begin();

  if (!display.begin(SSD1306_SWITCHCAPVCC, SCREEN_ADDRESS)) {
    Serial.println("OLED not found! Check wiring and address.");
    while (true) {
      delay(1000);
    }
  }

  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("Starting...");
  display.display();
}

void loop() {
  unsigned long now = millis();

  if (now - lastReadTime >= readInterval) {
    lastReadTime = now;

    float humidity = dht.readHumidity();
    float temperature = dht.readTemperature();

    if (isnan(humidity) || isnan(temperature)) {
      Serial.println("Sensor read failed.");
      showError();
      return;
    }

    // Track the minimum and maximum
    if (temperature < minTemp) minTemp = temperature;
    if (temperature > maxTemp) maxTemp = temperature;

    Serial.printf("Temp: %.1f C   Humidity: %.1f %%\n", temperature, humidity);
    showReadings(temperature, humidity);
  }

  // Other tasks could run here without being blocked
}
