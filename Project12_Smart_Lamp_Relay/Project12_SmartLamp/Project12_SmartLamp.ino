/*
  Project 12: Smart Lamp Switch with Relay Control
  Controls a relay from a button, a web page, MQTT, and an auto-off timer.
  Every request goes through setRelay(), which enforces the safety rules.
*/

#include <WiFi.h>
#include <WebServer.h>
#include <PubSubClient.h>
#include <Preferences.h>
#include "config.h"

// ---------- Pins ----------
const int relayPin  = 26;   // Relay module IN
const int buttonPin = 27;   // Button to GND
const int ledPin    = 2;    // Built-in LED mirrors the relay

// ---------- Relay type: swap if your module is active-HIGH ----------
const int RELAY_ON  = LOW;
const int RELAY_OFF = HIGH;

// ---------- Behavior settings ----------
const bool restoreLastState = false;              // false = always start OFF (safest)
const unsigned long minSwitchInterval = 1000;     // Min time between switches (ms)
const unsigned long debounceDelay     = 50;
const unsigned long reconnectInterval = 5000;
const unsigned long wifiCheckInterval = 10000;

// ---------- MQTT topics ----------
#define BASE_TOPIC   "home/lamp"
#define TOPIC_STATUS BASE_TOPIC "/status"
#define TOPIC_STATE  BASE_TOPIC "/state"
#define TOPIC_SET    BASE_TOPIC "/set"

// ---------- The web page ----------
const char INDEX_HTML[] = R"rawliteral(
<!DOCTYPE html>
<html lang="en"><head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Smart Lamp</title>
<style>
  :root{--bg:#f2f4f7;--card:#fff;--text:#1c1f24;--muted:#6b7280;--accent:#2563eb}
  @media(prefers-color-scheme:dark){:root{--bg:#111418;--card:#1c2128;--text:#e6e8eb;--muted:#9aa3ad;--accent:#60a5fa}}
  body{margin:0;min-height:100vh;display:flex;align-items:center;justify-content:center;
       background:var(--bg);color:var(--text);font-family:system-ui,sans-serif}
  .card{background:var(--card);padding:28px;border-radius:20px;width:min(88vw,340px);
        text-align:center;box-shadow:0 4px 24px rgba(0,0,0,.12)}
  h1{font-size:1.2rem;margin:0 0 16px}
  .bulb{width:90px;height:90px;border-radius:50%;margin:0 auto 14px;background:#9ca3af;transition:.3s}
  .bulb.on{background:#fde047;box-shadow:0 0 40px 10px rgba(253,224,71,.6)}
  #info{color:var(--muted);min-height:1.3em;margin:0 0 6px}
  button{width:100%;padding:14px;margin-top:10px;font-size:1.05rem;border:0;border-radius:12px;
         background:var(--accent);color:#fff;cursor:pointer}
  button.alt{background:transparent;color:var(--accent);border:1px solid var(--accent)}
  button:disabled{opacity:.5}
</style></head>
<body><div class="card">
  <h1>Smart Lamp</h1>
  <div id="bulb" class="bulb"></div>
  <p id="status">Connecting...</p>
  <p id="info">&nbsp;</p>
  <button id="btn" onclick="toggle()" disabled>Please wait</button>
  <button class="alt" onclick="timer(30)">On for 30 minutes</button>
  <button class="alt" onclick="timer(60)">On for 1 hour</button>
</div>
<script>
  const $ = id => document.getElementById(id);
  let on = false;

  function show(d) {
    on = d.on;
    $('bulb').className = 'bulb' + (on ? ' on' : '');
    $('status').textContent = on ? 'The lamp is ON' : 'The lamp is OFF';
    $('info').textContent = d.timer > 0 ? 'Turns off in ' + Math.ceil(d.timer / 60) + ' min' : '\u00A0';
    const b = $('btn');
    b.textContent = on ? 'Turn OFF' : 'Turn ON';
    b.disabled = false;
  }

  async function call(url) {
    try {
      const r = await fetch(url, { cache: 'no-store' });
      const d = await r.json();
      if (r.ok) show(d); else $('info').textContent = d.error || 'Request refused';
    } catch (e) {
      $('status').textContent = 'Device not reachable';
      $('btn').disabled = true;
    }
  }

  function toggle() { call('/api/set?state=' + (on ? 'off' : 'on')); }
  function timer(m) { call('/api/timer?minutes=' + m); }

  call('/api/state');
  setInterval(() => call('/api/state'), 2000);
</script>
</body></html>
)rawliteral";

// ---------- Objects ----------
WebServer server(80);
WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);
Preferences prefs;

// ---------- State ----------
bool relayOn = false;
bool hasSwitched = false;
unsigned long lastSwitch = 0;

bool timerActive = false;
unsigned long lampTimerEnd = 0;

String clientId;
unsigned long lastReconnectAttempt = 0;
unsigned long lastWifiCheck = 0;

// ---------- Announce the state over MQTT ----------
void publishState() {
  if (mqtt.connected()) {
    mqtt.publish(TOPIC_STATE, relayOn ? "ON" : "OFF", true);   // Retained
  }
}

// ---------- THE ONE FUNCTION THAT CONTROLS THE RELAY ----------
// Returns true if the request was accepted, false if it was refused.
bool setRelay(bool on, const char *source) {
  unsigned long now = millis();

  // Already in the requested state: nothing to switch
  if (on == relayOn) {
    if (!on) timerActive = false;
    Serial.printf("[%s] already %s\n", source, on ? "ON" : "OFF");
    publishState();
    return true;
  }

  // Protect the relay from rapid switching
  if (hasSwitched && (now - lastSwitch) < minSwitchInterval) {
    Serial.printf("[%s] refused: switching too fast\n", source);
    return false;
  }

  relayOn = on;
  hasSwitched = true;
  lastSwitch = now;
  if (!on) timerActive = false;   // Turning off cancels any timer

  digitalWrite(relayPin, on ? RELAY_ON : RELAY_OFF);
  digitalWrite(ledPin, on ? HIGH : LOW);

  prefs.putBool("on", on);   // Remember across power cuts (written only on change)
  publishState();

  Serial.printf("[%s] relay %s\n", source, on ? "ON" : "OFF");
  return true;
}

// ---------- Web server ----------
String stateJson() {
  long remaining = 0;
  if (timerActive) {
    remaining = (long)(lampTimerEnd - millis()) / 1000;
    if (remaining < 0) remaining = 0;
  }
  return String("{\"on\":") + (relayOn ? "true" : "false") +
         ",\"timer\":" + String(remaining) + "}";
}

void sendError(int code, const char *message) {
  server.send(code, "application/json", String("{\"error\":\"") + message + "\"}");
}

void handleRoot() {
  server.send(200, "text/html", INDEX_HTML);
}

void handleState() {
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", stateJson());
}

void handleSet() {
  if (!server.hasArg("state")) { sendError(400, "missing state"); return; }

  String s = server.arg("state");
  s.toLowerCase();

  bool ok;
  if (s == "on")          ok = setRelay(true, "web");
  else if (s == "off")    ok = setRelay(false, "web");
  else if (s == "toggle") ok = setRelay(!relayOn, "web");
  else { sendError(400, "state must be on, off or toggle"); return; }

  if (!ok) { sendError(429, "Switching too fast. Try again in a moment."); return; }
  server.send(200, "application/json", stateJson());
}

void handleTimer() {
  int minutes = server.arg("minutes").toInt();
  if (minutes < 1 || minutes > 720) { sendError(400, "minutes must be 1 to 720"); return; }

  if (!setRelay(true, "web-timer")) { sendError(429, "Switching too fast. Try again in a moment."); return; }

  timerActive = true;
  lampTimerEnd = millis() + (unsigned long)minutes * 60000UL;
  Serial.printf("Auto-off timer set for %d minutes\n", minutes);
  server.send(200, "application/json", stateJson());
}

// ---------- MQTT ----------
void onMessage(char *topic, byte *payload, unsigned int length) {
  String message;
  for (unsigned int i = 0; i < length; i++) message += (char)payload[i];
  message.trim();
  message.toUpperCase();

  Serial.printf("MQTT [%s]: %s\n", topic, message.c_str());

  if (strcmp(topic, TOPIC_SET) == 0) {
    if (message == "ON")          setRelay(true, "mqtt");
    else if (message == "OFF")    setRelay(false, "mqtt");
    else if (message == "TOGGLE") setRelay(!relayOn, "mqtt");
    else Serial.println("Unknown MQTT command.");
  }
}

bool connectMqtt() {
  Serial.print("Connecting to MQTT...");
  bool ok = mqtt.connect(clientId.c_str(), MQTT_USER, MQTT_PASSWORD,
                         TOPIC_STATUS, 1, true, "offline");
  if (!ok) {
    Serial.printf(" failed (state %d)\n", mqtt.state());
    return false;
  }
  Serial.println(" connected.");
  mqtt.publish(TOPIC_STATUS, "online", true);
  publishState();
  mqtt.subscribe(TOPIC_SET);
  return true;
}

// ---------- Button (debounced, returns true once per press) ----------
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
    if (stableState == LOW) return true;
  }
  return false;
}

// ---------- Setup ----------
void setup() {
  Serial.begin(115200);
  delay(500);

  // SAFE BOOT: set the OFF level first, then make the pin an output
  digitalWrite(relayPin, RELAY_OFF);
  pinMode(relayPin, OUTPUT);
  pinMode(ledPin, OUTPUT);
  digitalWrite(ledPin, LOW);
  pinMode(buttonPin, INPUT_PULLUP);

  prefs.begin("lamp", false);
  bool lastState = prefs.getBool("on", false);

  // Apply the power-cut policy
  if (restoreLastState && lastState) {
    setRelay(true, "boot-restore");
  } else {
    prefs.putBool("on", false);
    Serial.println("Starting with the lamp OFF.");
  }

  clientId = "esp32-lamp-" + String((uint32_t)ESP.getEfuseMac(), HEX);

  // Try Wi-Fi, but never block forever: the button must work regardless
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Connecting to Wi-Fi");
  unsigned long startTime = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - startTime < 15000) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();
  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("Open http://");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("No Wi-Fi yet. The button still works. Will keep trying.");
  }

  server.on("/", handleRoot);
  server.on("/api/state", handleState);
  server.on("/api/set", handleSet);
  server.on("/api/timer", handleTimer);
  server.begin();

  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(onMessage);
  mqtt.setKeepAlive(30);
}

// ---------- Main loop ----------
void loop() {
  unsigned long now = millis();

  // 1. The physical button: always works
  if (buttonPressed()) {
    setRelay(!relayOn, "button");
  }

  // 2. Auto-off timer
  if (timerActive && (long)(now - lampTimerEnd) >= 0) {
    setRelay(false, "timer");
  }

  // 3. Web requests
  server.handleClient();

  // 4. MQTT
  if (WiFi.status() == WL_CONNECTED) {
    if (!mqtt.connected()) {
      if (now - lastReconnectAttempt >= reconnectInterval) {
        lastReconnectAttempt = now;
        connectMqtt();
      }
    } else {
      mqtt.loop();
    }
  }

  // 5. Keep Wi-Fi alive
  if (now - lastWifiCheck >= wifiCheckInterval) {
    lastWifiCheck = now;
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("Wi-Fi lost. Reconnecting...");
      WiFi.disconnect();
      WiFi.reconnect();
    }
  }
}
