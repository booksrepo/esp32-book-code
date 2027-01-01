/*
  Project 7, Stage 2: Simple Web Server
  Serves a page with ON and OFF links that control an LED.
*/

#include <WiFi.h>
#include <WebServer.h>
#include "config.h"

const int ledPin = 4;
bool ledOn = false;

WebServer server(80);   // A web server listening on port 80 (standard HTTP)

// Build and send the main page
void handleRoot() {
  String html = "<!DOCTYPE html><html><head>";
  html += "<meta name='viewport' content='width=device-width, initial-scale=1'>";
  html += "<title>ESP32 LED</title></head><body style='font-family:sans-serif;text-align:center'>";
  html += "<h1>ESP32 LED Control</h1>";
  html += "<p>The LED is <strong>";
  html += ledOn ? "ON" : "OFF";
  html += "</strong></p>";
  html += "<p><a href='/on'>Turn ON</a></p>";
  html += "<p><a href='/off'>Turn OFF</a></p>";
  html += "</body></html>";

  server.send(200, "text/html", html);
}

void handleOn() {
  ledOn = true;
  digitalWrite(ledPin, HIGH);
  Serial.println("LED turned ON");
  server.sendHeader("Location", "/");   // Send the browser back to the main page
  server.send(303);
}

void handleOff() {
  ledOn = false;
  digitalWrite(ledPin, LOW);
  Serial.println("LED turned OFF");
  server.sendHeader("Location", "/");
  server.send(303);
}

void handleNotFound() {
  server.send(404, "text/plain", "404: Not found");
}

void setup() {
  Serial.begin(115200);
  pinMode(ledPin, OUTPUT);
  digitalWrite(ledPin, LOW);

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Connecting");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();
  Serial.print("Connected! Open this address in your browser: http://");
  Serial.println(WiFi.localIP());

  // Define the routes
  server.on("/", handleRoot);
  server.on("/on", handleOn);
  server.on("/off", handleOff);
  server.onNotFound(handleNotFound);

  server.begin();
  Serial.println("Web server started.");
}

void loop() {
  server.handleClient();   // Check for incoming requests
}
