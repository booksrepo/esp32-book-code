/*
  Project 10: Motion Alerts on Your Phone
  A Telegram bot that sends motion alerts and accepts commands.
  Only the chat ID in config.h is allowed to give orders.
*/

#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include "config.h"

// ---------- Pins ----------
const int pirPin      = 13;   // PIR sensor output
const int lightPin    = 4;    // Remote-controlled LED
const int armedLedPin = 2;    // Built-in LED: lit when armed

// ---------- Settings ----------
const unsigned long warmUpTime        = 30000;   // Ignore the PIR for 30 s after boot
const unsigned long alertCooldown     = 60000UL; // At most one alert per minute
const unsigned long pollInterval      = 3000;    // Check for commands every 3 s
const unsigned long wifiCheckInterval = 10000;   // Check Wi-Fi every 10 s

// ---------- State ----------
volatile bool motionFlag = false;   // Set by the interrupt
bool armed = true;                  // Armed by default
bool lightOn = false;
bool hasAlerted = false;
bool haveMotion = false;

uint32_t lastUpdateId = 0;          // Highest Telegram update already handled

unsigned long lastAlert = 0;
unsigned long lastMotion = 0;
unsigned long lastPoll = 0;
unsigned long lastWifiCheck = 0;

// ---------- Interrupt: runs the instant the PIR goes HIGH ----------
void IRAM_ATTR onMotion() {
  motionFlag = true;   // Just raise a flag. Do the real work in loop().
}

// ---------- Small helpers ----------
String formatDuration(unsigned long totalSeconds) {
  unsigned long d = totalSeconds / 86400;
  unsigned long h = (totalSeconds % 86400) / 3600;
  unsigned long m = (totalSeconds % 3600) / 60;
  unsigned long s = totalSeconds % 60;

  String out;
  if (d) out += String(d) + "d ";
  if (d || h) out += String(h) + "h ";
  if (d || h || m) out += String(m) + "m ";
  out += String(s) + "s";
  return out;
}

void setArmed(bool value) {
  armed = value;
  digitalWrite(armedLedPin, armed ? HIGH : LOW);
  motionFlag = false;   // Forget any motion that happened before the change
}

void setLight(bool value) {
  lightOn = value;
  digitalWrite(lightPin, lightOn ? HIGH : LOW);
}

// ---------- Talking to Telegram ----------

// Send one request to the Telegram API. Returns true if HTTP 200.
bool telegramRequest(const char *method, const String &body, String &response) {
  if (WiFi.status() != WL_CONNECTED) return false;

  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient http;
  http.setConnectTimeout(8000);
  http.setTimeout(8000);

  String url = String("https://api.telegram.org/bot") + TELEGRAM_BOT_TOKEN + "/" + method;
  if (!http.begin(client, url)) return false;

  http.addHeader("Content-Type", "application/json");
  int httpCode = http.POST(body);
  response = http.getString();
  http.end();

  if (httpCode != 200) {
    Serial.printf("Telegram %s failed: HTTP %d\n", method, httpCode);
    Serial.println(response);
    return false;
  }
  return true;
}

// Send a message to the authorized chat, with up to 3 attempts.
bool sendMessage(const String &text, bool withKeyboard = false) {
  JsonDocument doc;
  doc["chat_id"] = TELEGRAM_CHAT_ID;
  doc["text"] = text;

  if (withKeyboard) {
    // A custom keyboard: buttons that send these exact texts when tapped
    JsonObject markup = doc["reply_markup"].to<JsonObject>();
    JsonArray keyboard = markup["keyboard"].to<JsonArray>();

    const char *row1[] = {"/status", "/arm", "/disarm"};
    const char *row2[] = {"/light on", "/light off"};

    JsonArray r1 = keyboard.add<JsonArray>();
    for (const char *label : row1) {
      r1.add<JsonObject>()["text"] = label;
    }
    JsonArray r2 = keyboard.add<JsonArray>();
    for (const char *label : row2) {
      r2.add<JsonObject>()["text"] = label;
    }
    markup["resize_keyboard"] = true;
  }

  String body;
  serializeJson(doc, body);

  String response;
  for (int attempt = 1; attempt <= 3; attempt++) {
    if (telegramRequest("sendMessage", body, response)) return true;
    delay(2000);
  }
  return false;
}

// ---------- Commands ----------
String statusText() {
  String s = "📋 Status\n";
  s += armed ? "Alarm: ARMED 🔒\n" : "Alarm: disarmed 🔓\n";
  s += lightOn ? "Light: on 💡\n" : "Light: off\n";

  if (haveMotion) {
    s += "Last motion: " + formatDuration((millis() - lastMotion) / 1000) + " ago\n";
  } else {
    s += "Last motion: none since boot\n";
  }

  s += "Wi-Fi signal: " + String(WiFi.RSSI()) + " dBm\n";
  s += "Uptime: " + formatDuration(millis() / 1000);
  return s;
}

const char *helpText =
  "Commands:\n"
  "/status - show the current status\n"
  "/arm - arm the motion alarm\n"
  "/disarm - disarm the alarm\n"
  "/light on - switch the light on\n"
  "/light off - switch the light off\n"
  "/help - show this message";

void handleCommand(String text) {
  text.trim();

  // Split "/light on" into a command and an argument
  String cmd = text;
  String arg = "";
  int space = text.indexOf(' ');
  if (space > 0) {
    cmd = text.substring(0, space);
    arg = text.substring(space + 1);
    arg.trim();
  }

  // Remove an optional "@botname" suffix, and ignore capital letters
  int at = cmd.indexOf('@');
  if (at > 0) cmd = cmd.substring(0, at);
  cmd.toLowerCase();
  arg.toLowerCase();

  Serial.println("Command: " + cmd + " " + arg);

  if (cmd == "/start" || cmd == "/help") {
    sendMessage(helpText, true);
  } else if (cmd == "/status") {
    sendMessage(statusText());
  } else if (cmd == "/arm") {
    setArmed(true);
    sendMessage("🔒 Alarm armed.");
  } else if (cmd == "/disarm") {
    setArmed(false);
    sendMessage("🔓 Alarm disarmed.");
  } else if (cmd == "/light") {
    if (arg == "on") {
      setLight(true);
      sendMessage("💡 Light is on.");
    } else if (arg == "off") {
      setLight(false);
      sendMessage("Light is off.");
    } else {
      sendMessage("Use /light on or /light off.");
    }
  } else {
    sendMessage("I do not know that command. Send /help.");
  }
}

// ---------- Receiving messages ----------

// At startup, skip any old messages that arrived while the ESP32 was off
void skipOldMessages() {
  JsonDocument req;
  req["offset"] = -1;   // -1 means "just the most recent update"
  req["limit"] = 1;

  String body, response;
  serializeJson(req, body);

  if (!telegramRequest("getUpdates", body, response)) return;

  JsonDocument doc;
  if (deserializeJson(doc, response)) return;

  JsonArray results = doc["result"].as<JsonArray>();
  if (results.size() > 0) {
    lastUpdateId = results[0]["update_id"].as<uint32_t>();
    Serial.printf("Skipped old messages up to update %lu\n", (unsigned long)lastUpdateId);
  }
}

// Ask Telegram for new messages, and handle each one
void pollTelegram() {
  JsonDocument req;
  req["offset"] = lastUpdateId + 1;
  req["timeout"] = 0;
  req["limit"] = 5;
  req["allowed_updates"].add("message");

  String body, response;
  serializeJson(req, body);

  if (!telegramRequest("getUpdates", body, response)) return;

  JsonDocument doc;
  DeserializationError error = deserializeJson(doc, response);
  if (error) {
    Serial.print("JSON error: ");
    Serial.println(error.c_str());
    return;
  }
  if (!doc["ok"].as<bool>()) return;

  for (JsonObject update : doc["result"].as<JsonArray>()) {
    lastUpdateId = update["update_id"].as<uint32_t>();   // Mark it as handled

    JsonObject message = update["message"];
    if (message.isNull()) continue;

    const char *text = message["text"];
    if (!text) continue;   // Not a text message (for example a photo)

    // AUTHORIZATION: only obey our own chat
    String chatId = message["chat"]["id"].as<String>();
    if (chatId != String(TELEGRAM_CHAT_ID)) {
      Serial.println("Ignored a message from an unauthorized chat: " + chatId);
      continue;
    }

    handleCommand(String(text));
  }
}

// ---------- Setup ----------
void setup() {
  Serial.begin(115200);
  delay(1000);

  pinMode(pirPin, INPUT);
  pinMode(lightPin, OUTPUT);
  pinMode(armedLedPin, OUTPUT);
  setLight(false);
  setArmed(true);

  attachInterrupt(digitalPinToInterrupt(pirPin), onMotion, RISING);

  Serial.print("Connecting to Wi-Fi");
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println(" connected.");

  skipOldMessages();
  sendMessage("✅ Motion alarm online. The PIR sensor is warming up for 30 seconds.\n"
              "Armed by default. Send /help for commands.", true);
}

// ---------- Main loop ----------
void loop() {
  unsigned long now = millis();

  // --- 1. Handle motion events caught by the interrupt ---
  if (motionFlag) {
    motionFlag = false;

    if (now < warmUpTime) {
      Serial.println("Motion ignored: PIR still warming up.");
    } else {
      lastMotion = now;
      haveMotion = true;
      Serial.println("Motion detected.");

      if (!armed) {
        Serial.println("(Disarmed: no alert sent.)");
      } else if (hasAlerted && now - lastAlert < alertCooldown) {
        Serial.println("(Cooldown: no alert sent.)");
      } else {
        hasAlerted = true;
        lastAlert = now;
        sendMessage("🚨 Motion detected!\n"
                    "Uptime: " + formatDuration(now / 1000) + "\n"
                    "Send /status for details, or /disarm to stop alerts.");
      }
    }
  }

  // --- 2. Check Telegram for commands ---
  if (now - lastPoll >= pollInterval) {
    lastPoll = now;
    pollTelegram();
  }

  // --- 3. Keep Wi-Fi alive ---
  if (now - lastWifiCheck >= wifiCheckInterval) {
    lastWifiCheck = now;
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("Wi-Fi lost. Reconnecting...");
      WiFi.disconnect();
      WiFi.reconnect();
    }
  }
}
