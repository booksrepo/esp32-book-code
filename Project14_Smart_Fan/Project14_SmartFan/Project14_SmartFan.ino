/*
  Project 14: Temperature-Controlled Smart Fan
  Thermostat with AUTO/LOW/MEDIUM/HIGH/OFF modes, a button, a web dashboard,
  an adjustable setpoint, saved settings, and sensor-failure handling.
  (Written for ESP32 Arduino core 3.x)
*/

#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include "DHT.h"
#include "config.h"

// ---------- Pins ----------
#define DHTPIN 4
#define DHTTYPE DHT22
const int fanPin    = 16;
const int buttonPin = 27;
const int ledPin    = 2;

// ---------- PWM ----------
const int pwmFreq = 25000;
const int pwmResolution = 8;

// ---------- Thermostat settings ----------
const float hysteresisC = 2.0;
const float rampRangeC  = 6.0;
const int   minSpeedPct = 35;      // From your Stage 2 results
const int   failSafePct = 60;
const unsigned long kickStartMs = 1000;
const float minSetpoint = 15.0;
const float maxSetpoint = 40.0;

// ---------- Timing ----------
const unsigned long sensorInterval = 2500;
const unsigned long debounceDelay  = 50;
const unsigned long wifiCheckInterval = 10000;

// ---------- Modes ----------
enum Mode { MODE_AUTO, MODE_LOW, MODE_MED, MODE_HIGH, MODE_OFF };
const int NUM_MODES = 5;
const char* modeNames[] = {"auto", "low", "med", "high", "off"};

// ---------- State ----------
Mode mode = MODE_AUTO;
float setpointC = 28.0;

float smoothedTemp = NAN;
float humidity = NAN;
const float alpha = 0.3;
int failedReads = 0;
bool sensorFault = false;

bool autoActive = false;     // Hysteresis state for AUTO mode
int  currentPct = 0;
bool kicking = false;
unsigned long kickUntil = 0;
unsigned long lastStep = 0;
unsigned long lastSensor = 0;
unsigned long lastWifiCheck = 0;

DHT dht(DHTPIN, DHTTYPE);
WebServer server(80);
Preferences prefs;

// ---------- The web page ----------
const char INDEX_HTML[] = R"rawliteral(
<!DOCTYPE html>
<html lang="en"><head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Smart Fan</title>
<style>
  :root{--bg:#f2f4f7;--card:#fff;--text:#1c1f24;--muted:#6b7280;--line:#e5e7eb;--accent:#2563eb;--bad:#dc2626}
  @media(prefers-color-scheme:dark){:root{--bg:#111418;--card:#1c2128;--text:#e6e8eb;--muted:#9aa3ad;--line:#2d343d;--accent:#60a5fa;--bad:#f87171}}
  *{box-sizing:border-box}
  body{margin:0;padding:16px;background:var(--bg);color:var(--text);font-family:system-ui,sans-serif}
  .wrap{max-width:420px;margin:0 auto}
  .card{background:var(--card);border-radius:18px;padding:18px;margin-bottom:12px;box-shadow:0 2px 12px rgba(0,0,0,.08)}
  .label{color:var(--muted);font-size:.85rem}
  .big{font-size:2.6rem;font-weight:600;line-height:1.1}
  .bar{height:12px;background:var(--line);border-radius:6px;overflow:hidden;margin-top:8px}
  .fill{height:100%;width:0;background:var(--accent);transition:width .4s}
  .modes{display:grid;grid-template-columns:repeat(5,1fr);gap:6px;margin-top:10px}
  button{font:inherit;border:1px solid var(--line);background:var(--card);color:var(--text);
         padding:11px 0;border-radius:10px;cursor:pointer}
  button.on{background:var(--accent);color:#fff;border-color:var(--accent)}
  .row{display:flex;align-items:center;justify-content:space-between;gap:10px}
  .row button{width:48px;font-size:1.3rem}
  #warn{color:var(--bad);font-size:.9rem;min-height:1.2em;margin-top:6px}
</style></head>
<body><div class="wrap">
  <div class="card">
    <div class="label">Temperature</div>
    <div id="temp" class="big">--</div>
    <div id="hum" class="label">&nbsp;</div>
    <div id="warn">&nbsp;</div>
  </div>
  <div class="card">
    <div class="row"><span class="label">Fan speed</span><strong id="fan">0%</strong></div>
    <div class="bar"><div id="fill" class="fill"></div></div>
    <div class="modes" id="modes"></div>
  </div>
  <div class="card">
    <div class="label">AUTO starts the fan at</div>
    <div class="row">
      <button onclick="adjust(-0.5)">&minus;</button>
      <span id="sp" class="big" style="font-size:2rem">--</span>
      <button onclick="adjust(0.5)">+</button>
    </div>
  </div>
</div>
<script>
  const $ = id => document.getElementById(id);
  const names = [['auto','Auto'],['low','Low'],['med','Med'],['high','High'],['off','Off']];
  let setpoint = 28;

  $('modes').innerHTML = names.map(n =>
    '<button id="m_' + n[0] + '" onclick="setMode(\'' + n[0] + '\')">' + n[1] + '</button>').join('');

  function show(d) {
    $('temp').textContent = d.temp === null ? '--' : d.temp.toFixed(1) + '\u00B0C';
    $('hum').textContent = d.hum === null ? '\u00A0' : 'Humidity ' + d.hum.toFixed(0) + ' %';
    $('warn').textContent = d.sensorOk ? '\u00A0' : 'Sensor problem: fan is running at a safe speed';
    $('fan').textContent = d.fan + '%';
    $('fill').style.width = d.fan + '%';
    $('sp').textContent = d.setpoint.toFixed(1) + '\u00B0C';
    setpoint = d.setpoint;
    names.forEach(n => $('m_' + n[0]).className = (n[0] === d.mode) ? 'on' : '');
  }

  async function call(url) {
    try {
      const r = await fetch(url, { cache: 'no-store' });
      show(await r.json());
    } catch (e) {
      $('warn').textContent = 'Device not reachable';
    }
  }

  function setMode(m) { call('/api/mode?m=' + m); }
  function adjust(delta) { call('/api/setpoint?value=' + (setpoint + delta)); }

  call('/api/state');
  setInterval(() => call('/api/state'), 2000);
</script>
</body></html>
)rawliteral";

// ---------- Fan output ----------
void writeDuty(int percent) {
  ledcWrite(fanPin, map(constrain(percent, 0, 100), 0, 100, 0, 255));
}

// ---------- Control logic: ONE function decides the target speed ----------
int computeTargetPct() {
  switch (mode) {
    case MODE_OFF:  return 0;
    case MODE_LOW:  return 40;
    case MODE_MED:  return 70;
    case MODE_HIGH: return 100;
    case MODE_AUTO: break;
  }

  // AUTO mode
  if (sensorFault || isnan(smoothedTemp)) return failSafePct;

  if (!autoActive && smoothedTemp >= setpointC) {
    autoActive = true;
  } else if (autoActive && smoothedTemp <= setpointC - hysteresisC) {
    autoActive = false;
  }
  if (!autoActive) return 0;

  float fraction = constrain((smoothedTemp - setpointC) / rampRangeC, 0.0f, 1.0f);
  return minSpeedPct + (int)(fraction * (100 - minSpeedPct) + 0.5f);
}

void updateFan(int targetPct, unsigned long now) {
  if (targetPct <= 0) {
    currentPct = 0;
    kicking = false;
    writeDuty(0);
    return;
  }

  if (currentPct == 0) {
    currentPct = targetPct;
    kicking = true;
    kickUntil = now + kickStartMs;
  } else if (now - lastStep >= 100) {
    lastStep = now;
    if (currentPct < targetPct) currentPct = min(currentPct + 5, targetPct);
    else if (currentPct > targetPct) currentPct = max(currentPct - 5, targetPct);
  }

  if (kicking && (long)(now - kickUntil) >= 0) kicking = false;
  writeDuty(kicking ? 100 : currentPct);
}

// ---------- Settings ----------
void setMode(Mode m, const char *source) {
  mode = m;
  autoActive = false;                       // Re-evaluate AUTO from scratch
  prefs.putUChar("mode", (uint8_t)mode);
  Serial.printf("[%s] mode -> %s\n", source, modeNames[mode]);
}

void setSetpoint(float value, const char *source) {
  setpointC = constrain(value, minSetpoint, maxSetpoint);
  setpointC = roundf(setpointC * 2.0f) / 2.0f;   // Keep to 0.5 degree steps
  prefs.putFloat("sp", setpointC);
  Serial.printf("[%s] setpoint -> %.1f C\n", source, setpointC);
}

// ---------- Sensor ----------
void readSensor() {
  float t = dht.readTemperature();
  float h = dht.readHumidity();

  if (isnan(t)) {
    failedReads++;
    Serial.printf("Sensor read failed (%d in a row)\n", failedReads);
    if (failedReads >= 3) sensorFault = true;
    return;
  }

  failedReads = 0;
  sensorFault = false;
  if (!isnan(h)) humidity = h;

  if (isnan(smoothedTemp)) smoothedTemp = t;
  else smoothedTemp = smoothedTemp + alpha * (t - smoothedTemp);
}

// ---------- Web ----------
String stateJson() {
  String j = "{\"temp\":";
  j += isnan(smoothedTemp) ? "null" : String(smoothedTemp, 1);
  j += ",\"hum\":";
  j += isnan(humidity) ? "null" : String(humidity, 0);
  j += ",\"fan\":" + String(currentPct);
  j += ",\"mode\":\"" + String(modeNames[mode]) + "\"";
  j += ",\"setpoint\":" + String(setpointC, 1);
  j += ",\"sensorOk\":" + String(sensorFault ? "false" : "true");
  j += "}";
  return j;
}

void sendState() {
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", stateJson());
}

void handleMode() {
  String m = server.arg("m");
  m.toLowerCase();
  for (int i = 0; i < NUM_MODES; i++) {
    if (m == modeNames[i]) {
      setMode((Mode)i, "web");
      sendState();
      return;
    }
  }
  server.send(400, "application/json", "{\"error\":\"unknown mode\"}");
}

void handleSetpoint() {
  if (!server.hasArg("value")) {
    server.send(400, "application/json", "{\"error\":\"missing value\"}");
    return;
  }
  setSetpoint(server.arg("value").toFloat(), "web");
  sendState();
}

// ---------- Button ----------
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

  ledcAttach(fanPin, pwmFreq, pwmResolution);
  ledcWrite(fanPin, 0);                  // Fan off at boot

  pinMode(buttonPin, INPUT_PULLUP);
  pinMode(ledPin, OUTPUT);
  dht.begin();

  prefs.begin("fan", false);
  mode = (Mode)constrain((int)prefs.getUChar("mode", MODE_AUTO), 0, NUM_MODES - 1);
  setpointC = constrain(prefs.getFloat("sp", 28.0f), minSetpoint, maxSetpoint);
  Serial.printf("Loaded settings: mode %s, setpoint %.1f C\n", modeNames[mode], setpointC);

  // Never block forever on Wi-Fi: the button and thermostat must work regardless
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
    Serial.println("No Wi-Fi yet. The thermostat and button still work.");
  }

  server.on("/", []() { server.send(200, "text/html", INDEX_HTML); });
  server.on("/api/state", sendState);
  server.on("/api/mode", handleMode);
  server.on("/api/setpoint", handleSetpoint);
  server.begin();
}

// ---------- Main loop ----------
void loop() {
  unsigned long now = millis();

  // 1. Button: next mode
  if (buttonPressed()) {
    setMode((Mode)(((int)mode + 1) % NUM_MODES), "button");
  }

  // 2. Sensor
  if (now - lastSensor >= sensorInterval) {
    lastSensor = now;
    readSensor();
  }

  // 3. Decide and drive the fan
  updateFan(computeTargetPct(), now);

  // 4. Status LED: on while the fan runs, blinking if the sensor has failed
  if (sensorFault) digitalWrite(ledPin, (now / 250) % 2);
  else digitalWrite(ledPin, currentPct > 0 ? HIGH : LOW);

  // 5. Web
  server.handleClient();

  // 6. Wi-Fi watchdog
  if (now - lastWifiCheck >= wifiCheckInterval) {
    lastWifiCheck = now;
    if (WiFi.status() != WL_CONNECTED) {
      WiFi.disconnect();
      WiFi.reconnect();
    }
  }
}
