/*
  Project 5, Stage 2: Simple Alarm
  The buzzer sounds whenever motion is detected.
*/

const int pirPin = 13;
const int buzzerPin = 26;
const int redLedPin = 16;

void setup() {
  Serial.begin(115200);
  pinMode(pirPin, INPUT);
  pinMode(buzzerPin, OUTPUT);
  pinMode(redLedPin, OUTPUT);

  Serial.println("Warming up for 30 seconds...");
  delay(30000);
  Serial.println("Alarm active.");
}

void loop() {
  if (digitalRead(pirPin) == HIGH) {
    digitalWrite(buzzerPin, HIGH);
    digitalWrite(redLedPin, HIGH);
  } else {
    digitalWrite(buzzerPin, LOW);
    digitalWrite(redLedPin, LOW);
  }
}
