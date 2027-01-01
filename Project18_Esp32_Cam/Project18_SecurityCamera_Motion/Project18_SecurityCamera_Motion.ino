/*
  Project 18: Security Camera (ESP32-CAM, AI-Thinker)
  A password-protected camera page with live view (from snapshots),
  JPEG snapshots, flash control, and a resolution selector.
*/

#include "esp_camera.h"
#include <WiFi.h>
#include <WebServer.h>
#include "config.h"

// ---------- AI-Thinker ESP32-CAM camera pins ----------
#define PWDN_GPIO_NUM     32
#define RESET_GPIO_NUM    -1
#define XCLK_GPIO_NUM      0
#define SIOD_GPIO_NUM     26
#define SIOC_GPIO_NUM     27
#define Y9_GPIO_NUM       35
#define Y8_GPIO_NUM       34
#define Y7_GPIO_NUM       39
#define Y6_GPIO_NUM       36
#define Y5_GPIO_NUM       21
#define Y4_GPIO_NUM       19
#define Y3_GPIO_NUM       18
#define Y2_GPIO_NUM        5
#define VSYNC_GPIO_NUM    25
#define HREF_GPIO_NUM     23
#define PCLK_GPIO_NUM     22

// ---------- Other pins ----------
const int flashPin     = 4;    // Very bright white LED (HIGH = on)
const int statusLedPin = 33;   // Small red LED (LOW = on)

// ---------- Settings ----------
const unsigned long flashMaxMs   = 30000;   // The flash turns itself off after 30 s
const unsigned long viewLightMs  = 5000;    // Red light stays on 5 s after a viewer's request
const unsigned long wifiCheckInterval = 10000;

// ---------- State ----------
WebServer server(80);
#include <WiFiClientSecure.h>

const int pirPin = 13;
const unsigned long warmUpMs = 30000;
const unsigned long cooldownMs = 60000UL;

volatile bool motionFlag = false;
bool armed = true;
bool hasAlerted = false;
unsigned long lastAlert = 0;

void IRAM_ATTR onMotion() {
  motionFlag = true;   // Only raise a flag. The real work happens in loop().
}
bool flashIsOn = false;
unsigned long flashOffAt = 0;
unsigned long lastViewMs = 0;
String currentRes = "vga";
unsigned long lastWifiCheck = 0;

// ---------- The page ----------
const char INDEX_HTML[] = R"rawliteral(
<!DOCTYPE html>
<html lang="en"><head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Camera</title>
<style>
  :root{--bg:#f2f4f7;--card:#fff;--text:#1c1f24;--muted:#6b7280;--accent:#2563eb;--line:#e5e7eb}
  @media(prefers-color-scheme:dark){:root{--bg:#111418;--card:#1c2128;--text:#e6e8eb;--muted:#9aa3ad;--accent:#60a5fa;--line:#2d343d}}
  *{box-sizing:border-box}
  body{margin:0;padding:14px;background:var(--bg);color:var(--text);font-family:system-ui,sans-serif}
  .wrap{max-width:720px;margin:0 auto}
  .card{background:var(--card);border-radius:16px;padding:12px;box-shadow:0 2px 12px rgba(0,0,0,.08);margin-bottom:12px}
  img{width:100%;display:block;border-radius:10px;background:#000;min-height:120px}
  .row{display:flex;gap:8px;flex-wrap:wrap;margin-top:10px}
  button,select,a.btn{font:inherit;padding:10px 14px;border-radius:10px;border:1px solid var(--line);
    background:var(--card);color:var(--text);cursor:pointer;text-decoration:none}
  button.on{background:var(--accent);color:#fff;border-color:var(--accent)}
  #status{color:var(--muted);font-size:.85rem;margin-top:8px}
</style></head>
<body><div class="wrap">
  <div class="card">
    <img id="view" alt="Live view">
    <div class="row">
      <button id="flashBtn" onclick="toggleFlash()">Flash</button>
      <select id="res" onchange="setRes(this.value)">
        <option value="qvga">320 x 240</option>
        <option value="vga" selected>640 x 480</option>
        <option value="svga">800 x 600</option>
        <option value="xga">1024 x 768</option>
      </select>
      <a class="btn" href="/capture" download="snapshot.jpg">Save snapshot</a>
    </div>
    <div id="status">&nbsp;</div>
  </div>
</div>
<script>
  const $ = id => document.getElementById(id);
  const img = $('view');
  let flash = false;

  function next() {
    if (document.hidden) { setTimeout(next, 1000); return; }   // Do not watch when the tab is hidden
    img.src = '/capture?t=' + Date.now();
  }
  img.onload = () => setTimeout(next, 200);
  img.onerror = () => setTimeout(next, 2000);

  async function api(url) {
    try {
      const r = await fetch(url, { cache: 'no-store' });
      const d = await r.json();
      flash = d.flash;
      $('flashBtn').className = flash ? 'on' : '';
      $('res').value = d.res;
      $('status').textContent = 'Wi-Fi ' + d.rssi + ' dBm  |  Free memory ' + Math.round(d.heap / 1024) + ' KB';
    } catch (e) { $('status').textContent = 'Camera not reachable'; }
  }
  function toggleFlash() { api('/api/flash?on=' + (flash ? 0 : 1)); }
  function setRes(v) { api('/api/res?size=' + v); }

  api('/api/status');
  setInterval(() => api('/api/status'), 5000);
  next();
</script>
</body></html>
)rawliteral";

// ---------- Camera ----------
bool initCamera() {
  camera_config_t config;
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer   = LEDC_TIMER_0;
  config.pin_d0 = Y2_GPIO_NUM;
  config.pin_d1 = Y3_GPIO_NUM;
  config.pin_d2 = Y4_GPIO_NUM;
  config.pin_d3 = Y5_GPIO_NUM;
  config.pin_d4 = Y6_GPIO_NUM;
  config.pin_d5 = Y7_GPIO_NUM;
  config.pin_d6 = Y8_GPIO_NUM;
  config.pin_d7 = Y9_GPIO_NUM;
  config.pin_xclk  = XCLK_GPIO_NUM;
  config.pin_pclk  = PCLK_GPIO_NUM;
  config.pin_vsync = VSYNC_GPIO_NUM;
  config.pin_href  = HREF_GPIO_NUM;
  config.pin_sccb_sda = SIOD_GPIO_NUM;   // Older board packages call these pin_sscb_sda / pin_sscb_scl
  config.pin_sccb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn  = PWDN_GPIO_NUM;
  config.pin_reset = RESET_GPIO_NUM;
  config.xclk_freq_hz = 20000000;
  config.pixel_format = PIXFORMAT_JPEG;

  if (psramFound()) {
    config.frame_size   = FRAMESIZE_VGA;
    config.jpeg_quality = 12;
    config.fb_count     = 2;
    config.fb_location  = CAMERA_FB_IN_PSRAM;
    config.grab_mode    = CAMERA_GRAB_LATEST;   // Always give me the newest frame
  } else {
    config.frame_size   = FRAMESIZE_QVGA;       // Without PSRAM, stay small
    config.jpeg_quality = 15;
    config.fb_count     = 1;
    config.fb_location  = CAMERA_FB_IN_DRAM;
    config.grab_mode    = CAMERA_GRAB_WHEN_EMPTY;
  }

  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("Camera init failed with error 0x%x\n", err);
    return false;
  }
  return true;
}

// Map a name to a frame size. Returns false if the name is unknown.
bool sizeFromName(const String &name, framesize_t &out) {
  if (name == "qvga")      out = FRAMESIZE_QVGA;
  else if (name == "vga")  out = FRAMESIZE_VGA;
  else if (name == "svga") out = FRAMESIZE_SVGA;
  else if (name == "xga")  out = FRAMESIZE_XGA;
  else return false;
  return true;
}

// ---------- Security ----------
bool requireAuth() {
  if (!server.authenticate(WEB_USER, WEB_PASSWORD)) {
    server.requestAuthentication();
    return false;
  }
  return true;
}

// ---------- Flash ----------
void setFlash(bool on) {
  flashIsOn = on;
  digitalWrite(flashPin, on ? HIGH : LOW);
  flashOffAt = on ? millis() + flashMaxMs : 0;
}

// ---------- Handlers ----------
String statusJson() {
  String j = "{\"flash\":" + String(flashIsOn ? "true" : "false");
  j += ",\"res\":\"" + currentRes + "\"";
  j += ",\"rssi\":" + String(WiFi.RSSI());
  j += ",\"heap\":" + String(ESP.getFreeHeap());
  j += "}";
  return j;
}

void handleRoot() {
  if (!requireAuth()) return;
  server.send(200, "text/html", INDEX_HTML);
}

void handleCapture() {
  if (!requireAuth()) return;

  lastViewMs = millis();   // Someone is looking: light the red LED

  camera_fb_t *fb = esp_camera_fb_get();
  if (!fb) {
    server.send(500, "text/plain", "Camera capture failed");
    return;
  }

  server.sendHeader("Cache-Control", "no-store");
  server.setContentLength(fb->len);
  server.send(200, "image/jpeg", "");
  server.sendContent((const char *)fb->buf, fb->len);

  esp_camera_fb_return(fb);   // ALWAYS give the buffer back
}

void handleStatus() {
  if (!requireAuth()) return;
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", statusJson());
}

void handleFlash() {
  if (!requireAuth()) return;
  setFlash(server.arg("on") == "1");
  server.send(200, "application/json", statusJson());
}

void handleRes() {
  if (!requireAuth()) return;
  String name = server.arg("size");
  name.toLowerCase();

  framesize_t size;
  if (!sizeFromName(name, size)) {
    server.send(400, "application/json", "{\"error\":\"unknown size\"}");
    return;
  }

  sensor_t *sensor = esp_camera_sensor_get();
  if (sensor) sensor->set_framesize(sensor, size);
  currentRes = name;
  server.send(200, "application/json", statusJson());
}

// ---------- Setup ----------
// Sends the current picture to Telegram. Returns true on success.
bool sendPhotoToTelegram(const String &caption) {
  camera_fb_t *fb = esp_camera_fb_get();
  if (!fb) {
    Serial.println("Photo failed: no frame.");
    return false;
  }

  WiFiClientSecure client;
  client.setInsecure();      // Encrypts, but does not verify the server (see Project 9)
  client.setTimeout(10);

  bool ok = false;
  if (client.connect("api.telegram.org", 443)) {
    const String boundary = "----ESP32CamBoundary";

    String head = "--" + boundary + "\r\n"
                  "Content-Disposition: form-data; name=\"chat_id\"\r\n\r\n" +
                  String(TELEGRAM_CHAT_ID) + "\r\n"
                  "--" + boundary + "\r\n"
                  "Content-Disposition: form-data; name=\"caption\"\r\n\r\n" +
                  caption + "\r\n"
                  "--" + boundary + "\r\n"
                  "Content-Disposition: form-data; name=\"photo\"; filename=\"motion.jpg\"\r\n"
                  "Content-Type: image/jpeg\r\n\r\n";
    String tail = "\r\n--" + boundary + "--\r\n";

    size_t totalLength = head.length() + fb->len + tail.length();

    client.printf("POST /bot%s/sendPhoto HTTP/1.1\r\n", TELEGRAM_BOT_TOKEN);
    client.print("Host: api.telegram.org\r\n");
    client.printf("Content-Length: %u\r\n", (unsigned)totalLength);
    client.printf("Content-Type: multipart/form-data; boundary=%s\r\n", boundary.c_str());
    client.print("Connection: close\r\n\r\n");

    client.print(head);
    size_t sent = 0;
    while (sent < fb->len) {                       // Send the JPEG in small pieces
      size_t chunk = fb->len - sent;
      if (chunk > 1024) chunk = 1024;
      client.write(fb->buf + sent, chunk);
      sent += chunk;
    }
    client.print(tail);

    // Read the first line of the reply, for example "HTTP/1.1 200 OK"
    unsigned long start = millis();
    String statusLine;
    while (millis() - start < 10000) {
      if (client.available()) {
        statusLine = client.readStringUntil('\n');
        break;
      }
      delay(10);
    }
    ok = statusLine.indexOf("200") > 0;
    Serial.println("Telegram reply: " + statusLine);
    client.stop();
  } else {
    Serial.println("Could not reach Telegram.");
  }

  esp_camera_fb_return(fb);   // Always give the buffer back
  return ok;
}

void handleArm() {
  if (!requireAuth()) return;
  armed = (server.arg("on") == "1");
  motionFlag = false;
  Serial.println(armed ? "Armed." : "Disarmed.");
  server.send(200, "application/json", String("{\"armed\":") + (armed ? "true" : "false") + "}");
}

void setup() {
  Serial.begin(115200);
  delay(500);

  pinMode(flashPin, OUTPUT);
  digitalWrite(flashPin, LOW);
  pinMode(statusLedPin, OUTPUT);
  digitalWrite(statusLedPin, HIGH);   // Off (active LOW)

  if (!initCamera()) {
    Serial.println("Camera failed. Check the ribbon cable, the camera model, and the power. Restarting in 10 s.");
    delay(10000);
    ESP.restart();
  }

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Connecting to Wi-Fi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();
  Serial.print("Camera ready: http://");
  Serial.println(WiFi.localIP());

  server.on("/", handleRoot);
  server.on("/capture", handleCapture);
  server.on("/api/status", handleStatus);
  server.on("/api/flash", handleFlash);
  server.on("/api/res", handleRes);
  server.on("/api/arm", handleArm);

  pinMode(pirPin, INPUT);
  attachInterrupt(digitalPinToInterrupt(pirPin), onMotion, RISING);
  server.begin();
}

// ---------- Loop ----------
void loop() {
  unsigned long now = millis();

  server.handleClient();
  // Motion detected: take a photo and send it
  if (motionFlag) {
    motionFlag = false;

    if (now < warmUpMs) {
      Serial.println("Motion ignored: PIR warming up.");
    } else if (!armed) {
      Serial.println("Motion noted, but disarmed.");
    } else if (hasAlerted && now - lastAlert < cooldownMs) {
      Serial.println("Motion noted, but in cooldown.");
    } else {
      hasAlerted = true;
      lastAlert = now;
      Serial.println("Motion! Sending photo...");

      bool sent = sendPhotoToTelegram("Motion detected");
      if (!sent) sent = sendPhotoToTelegram("Motion detected (retry)");
      Serial.println(sent ? "Photo sent." : "Photo could NOT be sent.");
    }
  }


  // The flash turns itself off: it is hot and hungry
  if (flashIsOn && (long)(now - flashOffAt) >= 0) {
    setFlash(false);
    Serial.println("Flash switched off automatically.");
  }

  // The red light shows that the camera is being watched
  digitalWrite(statusLedPin, (now - lastViewMs) < viewLightMs ? LOW : HIGH);

  // Keep Wi-Fi alive
  if (now - lastWifiCheck >= wifiCheckInterval) {
    lastWifiCheck = now;
    if (WiFi.status() != WL_CONNECTED) {
      WiFi.disconnect();
      WiFi.reconnect();
    }
  }
}
