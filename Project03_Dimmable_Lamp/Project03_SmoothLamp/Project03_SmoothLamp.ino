/*
  Project 3, Stage 3: Smooth Dimmable Lamp
  Adds averaging (to remove jitter) and a brightness curve
  (so the dimming looks natural to the eye).
  (Written for ESP32 Arduino core 3.x)
*/

const int potPin = 34;
const int ledPin = 4;

const int pwmFreq = 5000;
const int pwmResolution = 8;

const int numSamples = 16;   // How many readings to average

void setup() {
  Serial.begin(115200);
  ledcAttach(ledPin, pwmFreq, pwmResolution);
}

// Read the pot several times and return the average
int readPotAveraged() {
  long total = 0;
  for (int i = 0; i < numSamples; i++) {
    total += analogRead(potPin);
    delay(1);
  }
  return total / numSamples;
}

void loop() {
  int potValue = readPotAveraged();                  // Smoothed 0 to 4095

  // Convert to a straight 0-255 level, then apply the brightness curve
  int level = map(potValue, 0, 4095, 0, 255);
  int brightness = (level * level) / 255;            // Squaring gives a natural curve

  ledcWrite(ledPin, brightness);

  int percent = map(level, 0, 255, 0, 100);
  Serial.print("Lamp brightness: ");
  Serial.print(percent);
  Serial.println(" %");

  delay(20);
}
