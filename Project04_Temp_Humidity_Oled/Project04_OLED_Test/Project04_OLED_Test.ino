/*
  Project 4, Stage 3: OLED Test
  Displays a simple message on the SSD1306 OLED.
*/

#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1          // No reset pin on most modules
#define SCREEN_ADDRESS 0x3C    // Use the address your scanner found

Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

void setup() {
  Serial.begin(115200);
  Wire.begin(21, 22);

  if (!display.begin(SSD1306_SWITCHCAPVCC, SCREEN_ADDRESS)) {
    Serial.println("OLED not found! Check wiring and address.");
    while (true) {
      delay(1000);   // Stop here forever
    }
  }

  display.clearDisplay();               // Wipe the screen buffer
  display.setTextSize(2);               // Text size multiplier
  display.setTextColor(SSD1306_WHITE);  // Draw white pixels
  display.setCursor(0, 0);              // Top-left corner
  display.println("Hello,");
  display.println("ESP32!");
  display.display();                    // Send the buffer to the screen
}

void loop() {
  // Nothing to do here
}
