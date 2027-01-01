/*
  Project 7, Stage 3: LED Controller
  A mobile-friendly web app that controls an LED without reloading.
  Reachable by name (http://esp32-led.local) as well as by IP address.
*/

#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include "config.h"

// ---------- Settings ----------
const int ledPin = 4;
const char* hostName = "esp32-led";             // Reachable at http://esp32-led.local
const unsigned long wifiCheckInterval = 10000;  // Check the connection every 10 s

// ---------- Objects and variables ----------
WebServer server(80);
bool ledOn = false;
unsigned long lastWifiCheck = 0;

// ---------- The web page (stored as one block of text) ----------
const char INDEX_HTML[] = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>ESP32 LED</title>
  <style>
    :root { --bg:#f2f4f7; --card:#ffffff; --text:#1c1f24; --muted:#6b7280; --accent:#2563eb; }
    @media (prefers-color-scheme: dark) {
      :root { --bg:#111418; --card:#1c2128; --text:#e6e8eb; --muted:#9aa3ad; --accent:#60a5fa; }
    }
    body { margin:0; min-height:100vh; display:flex; align-items:center; justify-content:center;
           background:var(--bg); color:var(--text); font-family:system-ui,sans-serif; }
    .card { background:var(--card); padding:32px 28px; border-radius:20px; width:min(88vw,340px);
            text-align:center; box-shadow:0 4px 24px rgba(0,0,0,.12); }
    h1 { font-size:1.3rem; margin:0 0 20px; }
    .bulb { width:96px; height:96px; border-radius:50%; margin:0 auto 18px;
            background:#9ca3af; transition:all .3s; }
    .bulb.on { background:#fde047; box-shadow:0 0 40px 10px rgba(253,224,71,.6); }
    #status { color:var(--muted); margin:0 0 22px; font-size:1.05rem; }
    button { width:100%; padding:16px; font-size:1.1rem; border:0; border-radius:12px;
             background:var(--accent); color:#fff; cursor:pointer; }
    button:active { transform:scale(.98); }
    button:disabled { opacity:.5; }
  </style>
</head>
<body>
  <div class="card">
    <h1>ESP32 LED Control</h1>
    <div id="bulb" class="bulb"></div>
    <p id="status">Connecting...</p>
    <button id="btn" onclick="toggle()" disabled>Please wait</button>
  </div>

  <script>
    let ledOn = false;

    function show(on) {
      ledOn = on;
      document.getElementById('bulb').className = 'bulb' + (on ? ' on' : '');
      document.getElementById('status').textContent = on ? 'The LED is ON' : 'The LED is OFF';
      const btn = document.getElementById('btn');
      btn.textContent = on ? 'Turn OFF' : 'Turn ON';
      btn.disabled = false;
    }

    function showOffline() {
      document.getElementById('status').textContent = 'Device not reachable';
      document.getElementById('btn').disabled = true;
    }

    async function refresh() {
      try {
        const response = await fetch('/api/state');
        const data = await response.json();
        show(data.led);
      } catch (error) {
        showOffline();
      }
    }

    async function toggle() {
      const wanted = ledOn ? 'off' : 'on';
      try {
        const response = await fetch('/api/led?state=' + wanted);
        const data = await response.json();
        show(data.led);
      } catch (error) {
        showOffline();
      }
    }

    refresh();
    setInterval(refresh, 2000);   // Stay in sync with other devices
  </script>
</body>
</html>
)rawliteral";

// ---------- Helpers ----------
void setLed(bool on) {
  ledOn = on;
  digitalWrite(ledPin, on ? HIGH : LOW);
  Serial.println(on ? "LED turned ON" : "LED turned OFF");
}

String stateJson() {
  return String("{\"led\":") + (ledOn ? "true" : "false") + "}";
}

// ---------- Route handlers ----------
void handleRoot() {
  server.send(200, "text/html", INDEX_HTML);
}

void handleState() {
  server.send(200, "application/json", stateJson());
}

void handleLed() {
  if (!server.hasArg("state")) {
    server.send(400, "application/json", "{\"error\":\"missing state\"}");
    return;
  }

  String wanted = server.arg("state");
  if (wanted == "on") {
    setLed(true);
  } else if (wanted == "off") {
    setLed(false);
  } else {
    server.send(400, "application/json", "{\"error\":\"state must be on or off\"}");
    return;
  }

  server.send(200, "application/json", stateJson());
}

void handleNotFound() {
  server.send(404, "text/plain", "404: Not found");
}

// ---------- Wi-Fi ----------
void connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(hostName);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  Serial.print("Connecting to Wi-Fi");
  unsigned long startTime = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - startTime < 20000) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("Connected! IP address: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("Could not connect. Will keep retrying.");
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(ledPin, OUTPUT);
  digitalWrite(ledPin, LOW);

  connectWiFi();

  // Make the device reachable by name
  if (MDNS.begin(hostName)) {
    Serial.print("Also reachable at: http://");
    Serial.print(hostName);
    Serial.println(".local");
  }

  server.on("/", handleRoot);
  server.on("/api/state", handleState);
  server.on("/api/led", handleLed);
  server.onNotFound(handleNotFound);
  server.begin();
  Serial.println("Web server started.");
}

void loop() {
  server.handleClient();

  // Every 10 seconds, make sure we are still connected
  unsigned long now = millis();
  if (now - lastWifiCheck >= wifiCheckInterval) {
    lastWifiCheck = now;
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("Wi-Fi lost. Reconnecting...");
      WiFi.disconnect();
      WiFi.reconnect();
    }
  }
}
