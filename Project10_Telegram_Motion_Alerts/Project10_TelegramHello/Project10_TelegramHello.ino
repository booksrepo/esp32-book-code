/*
  Project 10, Stage 2: Telegram Hello
  Connects to Wi-Fi and sends one message to your Telegram chat.
*/

#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include "config.h"

// Send a text message to our chat. Returns true on success.
bool sendMessage(const String &text) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("No Wi-Fi.");
    return false;
  }

  // Build the JSON body: {"chat_id":"...","text":"..."}
  JsonDocument doc;
  doc["chat_id"] = TELEGRAM_CHAT_ID;
  doc["text"] = text;

  String body;
  serializeJson(doc, body);

  WiFiClientSecure client;
  client.setInsecure();   // Encrypts, but does not verify the server (see Project 9)

  HTTPClient http;
  http.setConnectTimeout(8000);
  http.setTimeout(8000);

  String url = String("https://api.telegram.org/bot") + TELEGRAM_BOT_TOKEN + "/sendMessage";
  if (!http.begin(client, url)) {
    Serial.println("Could not start the HTTP request.");
    return false;
  }

  http.addHeader("Content-Type", "application/json");
  int httpCode = http.POST(body);
  String response = http.getString();
  http.end();

  Serial.printf("HTTP status: %d\n", httpCode);
  if (httpCode != 200) {
    Serial.println(response);   // Telegram explains the problem in the reply
  }
  return httpCode == 200;
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.print("Connecting to Wi-Fi");
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println(" connected.");

  if (sendMessage("👋 Hello from my ESP32!")) {
    Serial.println("Message sent. Check your phone.");
  } else {
    Serial.println("Message failed.");
  }
}

void loop() {
  // Nothing here: this sketch sends one message.
}
