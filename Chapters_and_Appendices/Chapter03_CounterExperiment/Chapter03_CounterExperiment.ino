/*
  Chapter 3: Counter Experiment
  Counts upward and comments on each number.
*/

int counter = 0;   // a global variable: remembered between loops

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("Counter experiment starting...");
}

void loop() {
  counter++;   // add 1 each time around

  Serial.print("Count = ");
  Serial.print(counter);

  if (counter % 2 == 0) {
    Serial.println("  (even)");
  } else {
    Serial.println("  (odd)");
  }

  if (counter == 10) {
    Serial.println("Reached 10, starting over!");
    counter = 0;
  }

  delay(1000);
}
