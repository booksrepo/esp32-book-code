/*
  Project 15: Servo Test
  Sweeps a hobby servo slowly. (ESP32 Arduino core 3.x)
*/

const int servoPin = 18;
const int servoFreq = 50;          // 50 Hz = one pulse every 20 ms
const int servoResolution = 14;    // 14 bits: 0 to 16383

void servoWriteAngle(int angle) {
  angle = constrain(angle, 0, 180);
  int pulseUs = map(angle, 0, 180, 500, 2400);   // Adjust if your servo differs
  uint32_t duty = (uint32_t)pulseUs * 16383UL / 20000UL;
  ledcWrite(servoPin, duty);
}

void setup() {
  Serial.begin(115200);
  ledcAttach(servoPin, servoFreq, servoResolution);
  servoWriteAngle(0);
  delay(1000);
}

void loop() {
  for (int a = 0; a <= 180; a += 5) {
    servoWriteAngle(a);
    Serial.printf("Angle %d\n", a);
    delay(150);
  }
  for (int a = 180; a >= 0; a -= 5) {
    servoWriteAngle(a);
    Serial.printf("Angle %d\n", a);
    delay(150);
  }
}
