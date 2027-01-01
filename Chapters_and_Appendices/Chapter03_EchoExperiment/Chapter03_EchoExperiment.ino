/*
  Chapter 3: Echo Experiment
  Type a message in the Serial Monitor and the ESP32 repeats it.
*/

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("Type something and press Enter:");
}

void loop() {
  if (Serial.available() > 0) {
    String message = Serial.readStringUntil('\n');
    message.trim();   // remove stray spaces and line endings

    if (message == "hello") {
      Serial.println("Hello to you too!");
    } else {
      Serial.print("You said: ");
      Serial.println(message);
    }
  }
}
