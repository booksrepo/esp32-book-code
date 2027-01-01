/*
  Project 5, Stage 3: Motion-Activated Alarm System
  A state machine with four states: DISARMED, ARMING, ARMED, ALARM.
  Button arms and disarms. PIR detects motion. Buzzer and LEDs respond.
*/

// ---------- Pins ----------
const int pirPin    = 13;   // PIR sensor output
const int buzzerPin = 26;   // Active buzzer
const int buttonPin = 27;   // Arm/disarm button (to GND)
const int greenLed  = 4;    // Armed status LED
const int redLed    = 16;   // Alarm LED

// ---------- Settings ----------
const unsigned long warmUpTime     = 30000;   // PIR warm-up: 30 seconds
const unsigned long armingDelay    = 10000;   // Exit delay: 10 seconds
const unsigned long alarmDuration  = 20000;   // Alarm sounds for 20 seconds
const unsigned long debounceDelay  = 50;      // Button debounce: 50 ms

// Set these the other way round if your buzzer module is active-LOW
const int BUZZER_ON  = HIGH;
const int BUZZER_OFF = LOW;

// ---------- States ----------
enum State { DISARMED, ARMING, ARMED, ALARM };
State currentState = DISARMED;
unsigned long stateStartTime = 0;   // When we entered the current state

// ---------- Helper: name of a state, for printing ----------
const char* stateName(State s) {
  switch (s) {
    case DISARMED: return "DISARMED";
    case ARMING:   return "ARMING";
    case ARMED:    return "ARMED";
    case ALARM:    return "ALARM";
  }
  return "UNKNOWN";
}

// ---------- Helper: short confirmation beeps ----------
void beep(int times) {
  for (int i = 0; i < times; i++) {
    digitalWrite(buzzerPin, BUZZER_ON);
    delay(80);
    digitalWrite(buzzerPin, BUZZER_OFF);
    delay(80);
  }
}

// ---------- Helper: change state ----------
void changeState(State newState) {
  currentState = newState;
  stateStartTime = millis();

  Serial.print("State -> ");
  Serial.println(stateName(newState));

  // Actions that happen once, when entering a state
  switch (newState) {
    case DISARMED:
      digitalWrite(buzzerPin, BUZZER_OFF);
      digitalWrite(greenLed, LOW);
      digitalWrite(redLed, LOW);
      beep(2);   // Two beeps: disarmed
      break;
    case ARMING:
      digitalWrite(redLed, LOW);
      beep(1);   // One beep: arming started
      break;
    case ARMED:
      digitalWrite(greenLed, HIGH);
      digitalWrite(redLed, LOW);
      digitalWrite(buzzerPin, BUZZER_OFF);
      break;
    case ALARM:
      digitalWrite(greenLed, LOW);
      break;
  }
}

// ---------- Helper: debounced button press (returns true once per press) ----------
bool buttonPressed() {
  static int lastReading = HIGH;
  static int stableState = HIGH;
  static unsigned long lastChange = 0;

  int reading = digitalRead(buttonPin);
  if (reading != lastReading) {
    lastChange = millis();
    lastReading = reading;
  }

  if ((millis() - lastChange) > debounceDelay && reading != stableState) {
    stableState = reading;
    if (stableState == LOW) {
      return true;   // A new press
    }
  }
  return false;
}

void setup() {
  Serial.begin(115200);

  pinMode(pirPin, INPUT);
  pinMode(buzzerPin, OUTPUT);
  pinMode(buttonPin, INPUT_PULLUP);
  pinMode(greenLed, OUTPUT);
  pinMode(redLed, OUTPUT);

  digitalWrite(buzzerPin, BUZZER_OFF);

  Serial.println("Motion alarm starting.");
  Serial.println("PIR warming up for 30 seconds...");
  changeState(DISARMED);
}

void loop() {
  unsigned long now = millis();

  // --- Button: arm or disarm ---
  if (buttonPressed()) {
    if (now < warmUpTime) {
      Serial.println("PIR is still warming up. Please wait.");
    } else if (currentState == DISARMED) {
      changeState(ARMING);
    } else {
      changeState(DISARMED);
    }
  }

  // --- Behavior in each state ---
  switch (currentState) {

    case DISARMED:
      // Show a slow "heartbeat" on the green LED during warm-up only
      if (now < warmUpTime) {
        digitalWrite(greenLed, (now / 500) % 2);
      } else {
        digitalWrite(greenLed, LOW);
      }
      break;

    case ARMING:
      // Blink the green LED quickly during the exit delay
      digitalWrite(greenLed, (now / 200) % 2);
      if (now - stateStartTime >= armingDelay) {
        changeState(ARMED);
      }
      break;

    case ARMED:
      // Watch for motion
      if (digitalRead(pirPin) == HIGH) {
        Serial.println("MOTION DETECTED!");
        changeState(ALARM);
      }
      break;

    case ALARM: {
      // Pulse the buzzer and flash the red LED together
      bool pulse = (now / 200) % 2;
      digitalWrite(buzzerPin, pulse ? BUZZER_ON : BUZZER_OFF);
      digitalWrite(redLed, pulse);

      // After the alarm duration, go back to watching
      if (now - stateStartTime >= alarmDuration) {
        Serial.println("Alarm timed out. Re-arming.");
        changeState(ARMED);
      }
      break;
    }
  }
}
