/*
  Chapter 6, Stage 2: OTA from a Web Page
  Serves a password-protected page where you upload a compiled .bin file.
*/

#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>
#include "config.h"

const char *FIRMWARE_VERSION = "1.0.0";
const char *WEB_USER = "admin";                 // Uses OTA_PASSWORD from config.h as the password
const int ledPin = 2;

WebServer server(80);
bool uploadAuthorized = false;
bool updateOk = false;

const char UPLOAD_PAGE[] = R"rawliteral(
<!DOCTYPE html><html><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Firmware update</title></head>
<body style="font-family:system-ui,sans-serif;max-width:420px;margin:30px auto;padding:0 14px">
<h2>Firmware update</h2>
<p>Choose the <code>.ino.bin</code> file (<strong>not</strong> the <code>.merged.bin</code>).</p>
<form method="POST" action="/update" enctype="multipart/form-data">
  <input type="file" name="firmware" accept=".bin" required>
  <p><input type="submit" value="Upload and install"></p>
</form>
</body></html>
)rawliteral";

bool authorized() {
  return server.authenticate(WEB_USER, OTA_PASSWORD);
}

// Called while the file is arriving, piece by piece
void handleUpload() {
  HTTPUpload &upload = server.upload();

  if (upload.status == UPLOAD_FILE_START) {
    uploadAuthorized = authorized();                 // Check the password BEFORE touching flash
    updateOk = false;
    if (!uploadAuthorized) return;

    digitalWrite(ledPin, LOW);                       // Safe state: switch outputs off here
    Serial.printf("Update starting: %s\n", upload.filename.c_str());
    if (!Update.begin(UPDATE_SIZE_UNKNOWN)) Update.printError(Serial);

  } else if (upload.status == UPLOAD_FILE_WRITE) {
    if (!uploadAuthorized) return;
    if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
      Update.printError(Serial);
    }

  } else if (upload.status == UPLOAD_FILE_END) {
    if (!uploadAuthorized) return;
    if (Update.end(true)) {                          // true = finalize and check the image
      Serial.printf("Update complete: %u bytes\n", upload.totalSize);
      updateOk = true;
    } else {
      Update.printError(Serial);
    }

  } else if (upload.status == UPLOAD_FILE_ABORTED) {
    if (uploadAuthorized) Update.abort();
    Serial.println("Update aborted.");
  }
}

void setup() {
  Serial.begin(115200);
  delay(500);
  pinMode(ledPin, OUTPUT);

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) { delay(500); Serial.print("."); }
  Serial.printf("\nVersion %s at http://%s/\n", FIRMWARE_VERSION, WiFi.localIP().toString().c_str());

  server.on("/", HTTP_GET, []() {
    if (!authorized()) return server.requestAuthentication();
    server.send(200, "text/html",
      String("<h2>Running version ") + FIRMWARE_VERSION + "</h2><p><a href='/update'>Update firmware</a></p>");
  });

  server.on("/update", HTTP_GET, []() {
    if (!authorized()) return server.requestAuthentication();
    server.send(200, "text/html", UPLOAD_PAGE);
  });

  // The first function runs when the upload has finished. The second handles the data.
  server.on("/update", HTTP_POST, []() {
    if (!uploadAuthorized) {
      server.send(401, "text/plain", "Not authorized");
      return;
    }
    server.sendHeader("Connection", "close");
    server.send(200, "text/plain", updateOk ? "Update OK. Restarting..." : "Update FAILED. The old version is still running.");
    delay(500);
    if (updateOk) ESP.restart();
  }, handleUpload);

  server.begin();
}

void loop() {
  server.handleClient();
  digitalWrite(ledPin, (millis() / 1000) % 2);       // 1-second blink
}
