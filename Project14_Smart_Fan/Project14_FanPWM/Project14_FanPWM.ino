/*
  Project 14, Stage 2: Fan PWM Explorer
  Type a number from 0 to 100 in the Serial Monitor to set the fan speed.
  (Written for ESP32 Arduino core 3.x)
*/

const int fanPin = 16;
const int pwmFreq = 25000;     // 25 kHz: above human hearing
const int pwmResolution = 8;   // 0 to 255

void setFanPercent(int percent) {
  percent = constrain(percent, 0, 100);
  int duty = map(percent, 0, 100, 0, 255);
  ledcWrite(fanPin, duty);
  Serial.printf("Fan set to %d%% (duty %d of 255)\n", percent, duty);
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  ledcAttach(fanPin, pwmFreq, pwmResolution);
  ledcWrite(fanPin, 0);

  Serial.println("Type a speed from 0 to 100 and press Enter.");
  Serial.println("(Set the Serial Monitor line ending to Newline.)");
}

void loop() {
  if (Serial.available()) {
    String line = Serial.readStringUntil('\n');
    line.trim();

    if (line.length() > 0 && isDigit(line[0])) {
      setFanPercent(line.toInt());
    } else if (line.length() > 0) {
      Serial.println("Please type a number from 0 to 100.");
    }
  }
}
