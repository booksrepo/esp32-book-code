/*
  Project 19: RFID Access Controller
  Card list in flash, master-card enrollment, exit button, door sensor,
  lockout, reader health check, logging, and Telegram alerts.

  Designed for LOW-RISK uses (cabinets, sheds, workshops).
  A UID-only RFID lock can be cloned. Never use it as the only lock on a
  home entrance, and never on a door that someone may need to escape through.
*/

#include <SPI.h>
#include <MFRC522.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <time.h>
#include "config.h"

// ---------- Pins ----------
const int SS_PIN = 5, RST_PIN = 22, SCK_PIN = 18, MISO_PIN = 19, MOSI_PIN = 23;
const int lockPin    = 16;   // MOSFET gate: HIGH energizes the solenoid
const int exitPin    = 26;   // Exit button to GND
const int doorPin    = 14;   // Reed switch to GND: LOW = door closed
const int buzzerPin  = 25;
const int greenLed   = 4;
const int redLed     = 17;

// ---------- Settings ----------
const unsigned long unlockMs         = 5000;     // How long the lock stays open
const unsigned long maxEnergizedMs   = 10000;    // HARD LIMIT: the solenoid never stays on longer
const unsigned long enrollWindowMs   = 10000;
const unsigned long sameCardIgnoreMs = 2000;
const unsigned long readerCheckMs    = 10000;
const unsigned long doorOpenWarnMs   = 60000;
const unsigned long authorizedOpenMs = 15000;    // Door may open this long after an unlock
const int           lockoutAttempts  = 5;        // Refused cards...
const unsigned long lockoutWindowMs  = 60000;    // ...within this time...
const unsigned long lockoutLengthMs  = 30000;    // ...cause this long a lockout
const bool          notifyOnGrant    = true;     // Send a message for every successful entry
const time_t        MIN_VALID_TIME   = 1700000000;

// ---------- Cards stored in flash ----------
const int MAX_CARDS = 20;
struct Card { uint8_t len; uint8_t uid[10]; };
Card cards[MAX_CARDS];
int numCards = 0;

// ---------- Objects ----------
MFRC522 reader(SS_PIN, RST_PIN);
Preferences prefs;

// ---------- State ----------
bool lockEnergized = false;
unsigned long energizedSince = 0;
unsigned long relockAt = 0;
unsigned long authorizedUntil = 0;
bool everUnlocked = false;

bool enrollMode = false;
unsigned long enrollUntil = 0;

unsigned long lockoutUntil = 0;
unsigned long denyTimes[lockoutAttempts];
int denyPos = 0, denyCount = 0;

String lastCardId = "";
unsigned long lastCardMs = 0;

bool doorOpen = false;
unsigned long doorOpenedAt = 0;
bool openWarned = false;

bool readerFault = false;
unsigned long lastReaderCheck = 0;
unsigned long lastWifiCheck = 0;

// ---------- Helpers ----------
String timeStamp() {
  time_t now = time(nullptr);
  if (now < MIN_VALID_TIME) return "up " + String(millis() / 1000) + "s";
  struct tm t;
  localtime_r(&now, &t);
  char buf[24];
  strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &t);
  return String(buf);
}

String uidToString(const uint8_t *uid, uint8_t len) {
  String s;
  for (uint8_t i = 0; i < len; i++) {
    if (i) s += ":";
    char b[4];
    snprintf(b, sizeof(b), "%02X", uid[i]);
    s += b;
  }
  return s;
}

void beep(int times, int onMs, int offMs) {
  for (int i = 0; i < times; i++) {
    digitalWrite(buzzerPin, HIGH);
    delay(onMs);
    digitalWrite(buzzerPin, LOW);
    if (i < times - 1) delay(offMs);
  }
}

// ---------- Telegram (outgoing alerts only) ----------
bool sendTelegram(const String &text) {
  if (WiFi.status() != WL_CONNECTED) return false;

  JsonDocument doc;
  doc["chat_id"] = TELEGRAM_CHAT_ID;
  doc["text"] = text;
  String body;
  serializeJson(doc, body);

  WiFiClientSecure client;
  client.setInsecure();   // Encrypts, but does not verify the server (see Project 9)

  HTTPClient http;
  http.setConnectTimeout(5000);
  http.setTimeout(5000);
  String url = String("https://api.telegram.org/bot") + TELEGRAM_BOT_TOKEN + "/sendMessage";
  if (!http.begin(client, url)) return false;
  http.addHeader("Content-Type", "application/json");
  int code = http.POST(body);
  http.end();
  return code == 200;
}

// Log to the Serial Monitor, and optionally alert the phone
void logEvent(const String &text, bool alert) {
  String line = timeStamp() + "  " + text;
  Serial.println(line);
  if (alert) sendTelegram(line);
}

// ---------- Card list ----------
void saveCards() {
  prefs.putUChar("n", (uint8_t)numCards);
  prefs.putBytes("cards", cards, sizeof(cards));
}

void loadCards() {
  numCards = prefs.getUChar("n", 0);
  if (numCards > MAX_CARDS) numCards = 0;   // Corrupt data: start empty
  if (numCards > 0) prefs.getBytes("cards", cards, sizeof(cards));
}

int findCard(const uint8_t *uid, uint8_t len) {
  for (int i = 0; i < numCards; i++) {
    if (cards[i].len == len && memcmp(cards[i].uid, uid, len) == 0) return i;
  }
  return -1;
}

bool isMaster(const uint8_t *uid, uint8_t len) {
  return len == MASTER_UID_LEN && memcmp(uid, MASTER_UID, len) == 0;
}

bool addCard(const uint8_t *uid, uint8_t len) {
  if (numCards >= MAX_CARDS || len > 10) return false;
  cards[numCards].len = len;
  memcpy(cards[numCards].uid, uid, len);
  numCards++;
  saveCards();
  return true;
}

void removeCard(int index) {
  for (int i = index; i < numCards - 1; i++) cards[i] = cards[i + 1];
  numCards--;
  saveCards();
}

void printCards() {
  Serial.printf("%d card(s) stored:\n", numCards);
  for (int i = 0; i < numCards; i++) {
    Serial.printf("  %2d: %s\n", i + 1, uidToString(cards[i].uid, cards[i].len).c_str());
  }
}

// ---------- The lock ----------
void energizeLock(bool on) {
  digitalWrite(lockPin, on ? HIGH : LOW);
  lockEnergized = on;
  if (on) energizedSince = millis();
}

// The ONE function that opens the lock
void unlockFor(unsigned long ms) {
  if (ms > maxEnergizedMs) ms = maxEnergizedMs;
  energizeLock(true);
  relockAt = millis() + ms;
  authorizedUntil = millis() + ms + authorizedOpenMs;
  everUnlocked = true;
}

// ---------- Failed attempts ----------
void recordDenied(unsigned long now) {
  denyTimes[denyPos] = now;
  denyPos = (denyPos + 1) % lockoutAttempts;
  if (denyCount < lockoutAttempts) denyCount++;

  // denyTimes[denyPos] is now the OLDEST of the last N refusals
  if (denyCount == lockoutAttempts && (now - denyTimes[denyPos]) < lockoutWindowMs) {
    lockoutUntil = now + lockoutLengthMs;
    denyCount = 0;
    logEvent("LOCKOUT: too many refused cards. Reader ignored for 30 s.", true);
  }
}

// ---------- Handling a presented card ----------
void handleCard(const uint8_t *uid, uint8_t len) {
  unsigned long now = millis();
  String id = uidToString(uid, len);

  if (now < lockoutUntil) {
    Serial.println("Card ignored: lockout active.");
    return;
  }

  // 1. The master card toggles enroll mode
  if (isMaster(uid, len)) {
    if (enrollMode) {
      enrollMode = false;
      logEvent("Enroll mode cancelled.", false);
      beep(1, 100, 0);
    } else {
      enrollMode = true;
      enrollUntil = now + enrollWindowMs;
      logEvent("Enroll mode: present a card to ADD it, or a listed card to REMOVE it.", true);
      beep(2, 100, 100);
    }
    return;
  }

  // 2. In enroll mode, add or remove the presented card
  if (enrollMode) {
    enrollMode = false;
    int idx = findCard(uid, len);
    if (idx >= 0) {
      removeCard(idx);
      logEvent("Card REMOVED: " + id, true);
      beep(2, 80, 80);
    } else if (addCard(uid, len)) {
      logEvent("Card ADDED: " + id, true);
      beep(1, 500, 0);
    } else {
      logEvent("Could not add card (list full?): " + id, true);
      beep(3, 80, 80);
    }
    return;
  }

  // 3. Normal access
  if (findCard(uid, len) >= 0) {
    unlockFor(unlockMs);                         // OPEN FIRST...
    digitalWrite(greenLed, HIGH);
    beep(1, 150, 0);
    logEvent("Access GRANTED: " + id, notifyOnGrant);   // ...REPORT AFTER
    digitalWrite(greenLed, LOW);
    denyCount = 0;
  } else {
    digitalWrite(redLed, HIGH);
    beep(3, 100, 100);
    digitalWrite(redLed, LOW);
    logEvent("Access DENIED, unknown card: " + id, true);
    recordDenied(now);
  }
}

// ---------- Reader health ----------
void checkReader() {
  byte version = reader.PCD_ReadRegister(MFRC522::VersionReg);
  bool healthy = (version != 0x00 && version != 0xFF);

  if (!healthy && !readerFault) {
    readerFault = true;
    logEvent("READER FAULT: the RFID reader is not responding. Exit button still works.", true);
  } else if (healthy && readerFault) {
    readerFault = false;
    logEvent("Reader recovered.", true);
  }

  if (!healthy) reader.PCD_Init();   // Try to bring it back
}

// ---------- Door sensor ----------
void checkDoor(unsigned long now) {
  static bool lastRaw = false;
  static unsigned long changedAt = 0;
  static bool initialized = false;

  bool raw = (digitalRead(doorPin) == HIGH);   // HIGH = contacts apart = door open

  if (!initialized) {
    initialized = true;
    lastRaw = raw;
    doorOpen = raw;
    return;
  }
  if (raw != lastRaw) { lastRaw = raw; changedAt = now; }

  // Accept a change only after it has been stable for 100 ms
  if (raw != doorOpen && (now - changedAt) > 100) {
    doorOpen = raw;
    if (doorOpen) {
      doorOpenedAt = now;
      openWarned = false;
      bool authorized = everUnlocked && (long)(authorizedUntil - now) > 0;
      if (authorized) {
        logEvent("Door opened.", false);
      } else {
        logEvent("ALERT: door OPENED WITHOUT AUTHORIZATION (forced or bypassed)!", true);
        beep(5, 150, 100);
      }
    } else {
      logEvent("Door closed.", false);
    }
  }

  if (doorOpen && !openWarned && (now - doorOpenedAt) > doorOpenWarnMs) {
    openWarned = true;
    logEvent("Door has been left open for over a minute.", true);
  }
}

// ---------- Exit button ----------
void checkExitButton(unsigned long now) {
  static bool wasDown = false;
  static unsigned long downSince = 0;

  bool down = (digitalRead(exitPin) == LOW);
  if (down && !wasDown) {
    wasDown = true;
    downSince = now;
  } else if (!down && wasDown) {
    wasDown = false;
    if (now - downSince >= 50) {
      unlockFor(unlockMs);
      logEvent("Exit button: unlocked from inside.", false);
    }
  }
}

// ---------- Setup ----------
void setup() {
  Serial.begin(115200);
  delay(500);

  // SAFE BOOT: the lock is de-energized before the pin becomes an output
  digitalWrite(lockPin, LOW);
  pinMode(lockPin, OUTPUT);

  pinMode(buzzerPin, OUTPUT);
  pinMode(greenLed, OUTPUT);
  pinMode(redLed, OUTPUT);
  pinMode(exitPin, INPUT_PULLUP);
  pinMode(doorPin, INPUT_PULLUP);

  prefs.begin("access", false);
  loadCards();

  SPI.begin(SCK_PIN, MISO_PIN, MOSI_PIN, SS_PIN);
  reader.PCD_Init();
  delay(50);
  reader.PCD_DumpVersionToSerial();

  // Wi-Fi and time start in the background: the lock must not wait for them
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  configTzTime(TIMEZONE, "pool.ntp.org", "time.nist.gov");

  Serial.println("Access controller ready. Send 'l' to list the stored cards.");
  printCards();
  logEvent("Controller started.", false);
}

// ---------- Main loop ----------
void loop() {
  unsigned long now = millis();

  // 1. The lock: close it when its time is up, and NEVER exceed the hard limit
  if (lockEnergized) {
    if ((long)(now - relockAt) >= 0 || (now - energizedSince) > maxEnergizedMs) {
      energizeLock(false);
    }
  }

  // 2. The exit button works whatever else is wrong
  checkExitButton(now);

  // 3. The door sensor
  checkDoor(now);

  // 4. Enroll mode times out
  if (enrollMode && (long)(now - enrollUntil) >= 0) {
    enrollMode = false;
    logEvent("Enroll mode timed out.", false);
  }

  // 5. Read a card
  if (!readerFault && reader.PICC_IsNewCardPresent() && reader.PICC_ReadCardSerial()) {
    String id = uidToString(reader.uid.uidByte, reader.uid.size);
    bool repeat = (id == lastCardId) && (now - lastCardMs < sameCardIgnoreMs);
    if (!repeat) {
      lastCardId = id;
      lastCardMs = now;
      handleCard(reader.uid.uidByte, reader.uid.size);
    }
    reader.PICC_HaltA();
    reader.PCD_StopCrypto1();
  }

  // 6. Reader health check
  if (now - lastReaderCheck >= readerCheckMs) {
    lastReaderCheck = now;
    checkReader();
  }

  // 7. Indicator LEDs
  if (now < lockoutUntil)      digitalWrite(redLed, HIGH);
  else if (readerFault)        digitalWrite(redLed, (now / 300) % 2);
  else                         digitalWrite(redLed, LOW);
  if (enrollMode)              digitalWrite(greenLed, (now / 150) % 2);
  else if (!lockEnergized)     digitalWrite(greenLed, LOW);
  else                         digitalWrite(greenLed, HIGH);

  // 8. Serial command
  while (Serial.available()) {
    char c = Serial.read();
    if (c == 'l') printCards();
  }

  // 9. Wi-Fi watchdog
  if (now - lastWifiCheck >= 10000) {
    lastWifiCheck = now;
    if (WiFi.status() != WL_CONNECTED) {
      WiFi.disconnect();
      WiFi.reconnect();
    }
  }
}
