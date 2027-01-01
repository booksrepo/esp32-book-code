/*
  Project 15: Automatic Pet Feeder
  Scheduled feeding with a servo, daily limits, a missed-feed policy,
  records saved across restarts, a manual long-press feed, and a web page.
  (ESP32 Arduino core 3.x)
*/

#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <time.h>
#include "config.h"

// ---------- Pins ----------
const int servoPin  = 18;
const int buttonPin = 27;
const int ledPin    = 2;

// ---------- Servo: set from your own servo test ----------
const int servoFreq = 50;
const int servoResolution = 14;
const int homeAngle = 10;     // Compartment under the hopper (fill)
const int dropAngle = 150;    // Compartment over the chute (drop)

// ---------- Feeding schedule: EDIT FOR YOUR PET ----------
struct FeedSlot { int hour; int minute; int portions; };
FeedSlot slots[] = {
  { 7, 30, 1},
  {13,  0, 1},
  {18, 30, 2},
};
const int NUM_SLOTS = sizeof(slots) / sizeof(slots[0]);   // At most 8

// ---------- Safeguards ----------
const int  maxFeedsPerDay       = 4;
const int  maxPortionsPerFeed   = 3;
const unsigned long minFeedGapMs = 30UL * 60UL * 1000UL;   // 30 minutes
const int  catchUpWindowMin     = 30;                      // Missed-feed window
const unsigned long longPressMs = 1500;                    // Hold the button to feed
const time_t MIN_VALID_TIME     = 1700000000;

// ---------- State ----------
WebServer server(80);
Preferences prefs;

long  fedDay = -1;          // Local day number for the records below
uint8_t fedMask = 0;        // Bit i set = slot i has been handled today
uint8_t feedsToday = 0;     // How many feedings have happened today
uint8_t missedMask = 0;     // Runtime only: slots we have already reported missed

bool hasFed = false;
unsigned long lastFeedMs = 0;
bool feeding = false;

unsigned long lastCheck = 0;
unsigned long lastWifiCheck = 0;

// ---------- The web page ----------
const char INDEX_HTML[] = R"rawliteral(
<!DOCTYPE html>
<html lang="en"><head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Pet Feeder</title>
<style>
  :root{--bg:#f2f4f7;--card:#fff;--text:#1c1f24;--muted:#6b7280;--accent:#2563eb;--bad:#dc2626}
  @media(prefers-color-scheme:dark){:root{--bg:#111418;--card:#1c2128;--text:#e6e8eb;--muted:#9aa3ad;--accent:#60a5fa;--bad:#f87171}}
  body{margin:0;min-height:100vh;display:flex;align-items:center;justify-content:center;
       background:var(--bg);color:var(--text);font-family:system-ui,sans-serif}
  .card{background:var(--card);padding:26px;border-radius:20px;width:min(90vw,360px);
        text-align:center;box-shadow:0 4px 24px rgba(0,0,0,.12)}
  h1{font-size:1.2rem;margin:0 0 14px}
  .big{font-size:2.2rem;font-weight:600}
  .row{color:var(--muted);margin:6px 0}
  #msg{min-height:1.3em;margin-top:10px;color:var(--bad)}
  button{width:100%;padding:14px;margin-top:14px;font-size:1.05rem;border:0;border-radius:12px;
         background:var(--accent);color:#fff;cursor:pointer}
  button:disabled{opacity:.5}
</style></head>
<body><div class="card">
  <h1>Pet Feeder</h1>
  <div id="time" class="big">--:--</div>
  <div id="clockwarn" class="row">&nbsp;</div>
  <div class="row">Fed today: <strong id="fed">-</strong></div>
  <div class="row">Next feeding: <strong id="next">-</strong></div>
  <div class="row">Last feeding: <strong id="last">-</strong></div>
  <button id="btn" onclick="feed()">Feed now (1 portion)</button>
  <div id="msg">&nbsp;</div>
</div>
<script>
  const $ = id => document.getElementById(id);
  function show(d) {
    $('time').textContent = d.timeValid ? d.time : '--:--';
    $('clockwarn').textContent = d.timeValid ? '\u00A0' : 'Clock not set: automatic feeding is paused';
    $('fed').textContent = d.fedToday + ' of ' + d.maxPerDay;
    $('next').textContent = d.next;
    $('last').textContent = d.lastAgoMin < 0 ? 'none since restart' : d.lastAgoMin + ' min ago';
  }
  async function call(url) {
    try {
      const r = await fetch(url, {
        method: url === '/api/feed' ? 'POST' : 'GET',
        headers: { 'X-Requested-With': 'feeder' },
        cache: 'no-store'
      });
      const d = await r.json();
      if (d.error) $('msg').textContent = d.error;
      else { $('msg').textContent = '\u00A0'; show(d); }
    } catch (e) { $('msg').textContent = 'Device not reachable'; }
  }
  function feed() {
    if (confirm('Dispense one portion now?')) call('/api/feed');
  }
  call('/api/status');
  setInterval(() => call('/api/status'), 5000);
</script>
</body></html>
)rawliteral";

// ---------- Servo ----------
void servoWriteAngle(int angle) {
  angle = constrain(angle, 0, 180);
  int pulseUs = map(angle, 0, 180, 500, 2400);
  ledcWrite(servoPin, (uint32_t)pulseUs * 16383UL / 20000UL);
}

void servoRelease() {
  ledcWrite(servoPin, 0);   // Stop the pulses: no jitter, no heat, no wasted current
}

void servoSweep(int from, int to, int stepDelayMs) {
  int step = (to >= from) ? 2 : -2;
  for (int a = from; (step > 0) ? (a <= to) : (a >= to); a += step) {
    servoWriteAngle(a);
    delay(stepDelayMs);
  }
  servoWriteAngle(to);
}

// One portion: fill, swing to drop, shake a little to clear the chute, return to fill
void dispenseOnePortion() {
  servoWriteAngle(homeAngle);
  delay(600);                                   // Let the compartment fill
  servoSweep(homeAngle, dropAngle, 12);
  delay(500);
  for (int i = 0; i < 3; i++) {                 // A small shake helps food fall out
    servoWriteAngle(dropAngle - 12);
    delay(150);
    servoWriteAngle(dropAngle);
    delay(150);
  }
  servoSweep(dropAngle, homeAngle, 12);
  delay(800);                                   // Refill
}

// ---------- Time helpers ----------
bool timeIsValid() { return time(nullptr) > MIN_VALID_TIME; }

long localUtcOffsetSeconds(time_t now) {
  struct tm utc;
  gmtime_r(&now, &utc);
  utc.tm_isdst = -1;
  return (long)(now - mktime(&utc));
}

// ---------- Saved records ----------
void saveRecords() {
  prefs.putLong("day", fedDay);
  prefs.putUChar("mask", fedMask);
  prefs.putUChar("count", feedsToday);
}

// Start a fresh set of records when the (local) day changes
void rolloverIfNewDay(long dayIndex) {
  if (dayIndex != fedDay) {
    fedDay = dayIndex;
    fedMask = 0;
    feedsToday = 0;
    missedMask = 0;
    saveRecords();
    Serial.println("New day: feeding records reset.");
  }
}

// ---------- THE ONE FUNCTION THAT FEEDS ----------
// Returns true if food was dispensed.
bool feed(int portions, const char *source) {
  unsigned long now = millis();

  if (feeding) { Serial.println("Feed refused: already feeding."); return false; }
  if (feedsToday >= maxFeedsPerDay) {
    Serial.printf("[%s] Feed refused: daily limit of %d reached.\n", source, maxFeedsPerDay);
    return false;
  }
  if (hasFed && (now - lastFeedMs) < minFeedGapMs) {
    Serial.printf("[%s] Feed refused: fed less than %lu minutes ago.\n", source, minFeedGapMs / 60000UL);
    return false;
  }

  portions = constrain(portions, 1, maxPortionsPerFeed);

  feeding = true;
  digitalWrite(ledPin, HIGH);
  Serial.printf("[%s] Feeding %d portion(s)...\n", source, portions);

  for (int i = 0; i < portions; i++) {
    dispenseOnePortion();
  }
  servoRelease();

  feeding = false;
  hasFed = true;
  lastFeedMs = millis();
  feedsToday++;
  saveRecords();                        // Record it BEFORE anything else can go wrong

  Serial.printf("Done. Feedings today: %d of %d.\n", feedsToday, maxFeedsPerDay);
  return true;
}

// ---------- The schedule check, once per second ----------
void checkSlots() {
  time_t now = time(nullptr);
  if (now < MIN_VALID_TIME) return;                 // No clock: no automatic feeding

  long localSeconds = (long)now + localUtcOffsetSeconds(now);
  long dayIndex = localSeconds / 86400;
  int minuteOfDay = (localSeconds % 86400) / 60;

  rolloverIfNewDay(dayIndex);

  for (int i = 0; i < NUM_SLOTS && i < 8; i++) {
    if (fedMask & (1 << i)) continue;               // Already handled today

    int slotMinute = slots[i].hour * 60 + slots[i].minute;

    if (minuteOfDay >= slotMinute && minuteOfDay <= slotMinute + catchUpWindowMin) {
      // Due now, or only slightly late (for example after a power cut)
      bool late = (minuteOfDay > slotMinute + 1);
      bool ok = feed(slots[i].portions, late ? "schedule (late)" : "schedule");
      fedMask |= (1 << i);                          // Handled, whether or not it was allowed
      saveRecords();
      if (!ok) Serial.printf("Slot %d skipped.\n", i + 1);
    } else if (minuteOfDay > slotMinute + catchUpWindowMin && !(missedMask & (1 << i))) {
      missedMask |= (1 << i);
      Serial.printf("Slot %d (%02d:%02d) was MISSED and will not be fed late.\n",
                    i + 1, slots[i].hour, slots[i].minute);
    }
  }
}

// ---------- Web ----------
String nextFeedText() {
  if (!timeIsValid()) return "unknown";
  time_t now = time(nullptr);
  long localSeconds = (long)now + localUtcOffsetSeconds(now);
  int minuteOfDay = (localSeconds % 86400) / 60;

  for (int i = 0; i < NUM_SLOTS; i++) {
    int slotMinute = slots[i].hour * 60 + slots[i].minute;
    if (slotMinute > minuteOfDay) {
      char buf[8];
      snprintf(buf, sizeof(buf), "%02d:%02d", slots[i].hour, slots[i].minute);
      return String(buf);
    }
  }
  char buf[24];
  snprintf(buf, sizeof(buf), "%02d:%02d tomorrow", slots[0].hour, slots[0].minute);
  return String(buf);
}

void handleStatus() {
  String timeText = "--:--";
  bool valid = timeIsValid();
  if (valid) {
    time_t now = time(nullptr);
    struct tm local;
    localtime_r(&now, &local);
    char buf[8];
    strftime(buf, sizeof(buf), "%H:%M", &local);
    timeText = buf;
  }

  long ago = hasFed ? (long)((millis() - lastFeedMs) / 60000UL) : -1;

  String j = "{\"timeValid\":" + String(valid ? "true" : "false");
  j += ",\"time\":\"" + timeText + "\"";
  j += ",\"fedToday\":" + String(feedsToday);
  j += ",\"maxPerDay\":" + String(maxFeedsPerDay);
  j += ",\"next\":\"" + nextFeedText() + "\"";
  j += ",\"lastAgoMin\":" + String(ago);
  j += "}";

  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", j);
}

void handleFeed() {
  // Only our own page's JavaScript can add this header (Chapter 7, Section 7.5)
  if (server.header("X-Requested-With") != "feeder") {
    server.send(403, "application/json", "{\"error\":\"Forbidden\"}");
    return;
  }
  if (feed(1, "web")) {
    handleStatus();
  } else {
    server.send(409, "application/json",
                "{\"error\":\"Not fed: the daily limit or minimum gap prevents it.\"}");
  }
}

// ---------- Button: a deliberate long press feeds one portion ----------
void handleButton(unsigned long now) {
  static bool wasDown = false;
  static unsigned long downSince = 0;
  static bool done = false;

  bool down = (digitalRead(buttonPin) == LOW);
  if (down && !wasDown) { wasDown = true; downSince = now; done = false; }
  if (down && wasDown && !done && (now - downSince) >= longPressMs) {
    done = true;
    feed(1, "button");
  }
  if (!down) wasDown = false;
}

// ---------- Setup and loop ----------
void setup() {
  Serial.begin(115200);
  delay(500);

  pinMode(ledPin, OUTPUT);
  pinMode(buttonPin, INPUT_PULLUP);

  // The servo starts with NO pulses, so it does not twitch at power-up
  ledcAttach(servoPin, servoFreq, servoResolution);
  servoRelease();

  // Load the feeding records saved before the restart
  prefs.begin("feeder", false);
  fedDay     = prefs.getLong("day", -1);
  fedMask    = prefs.getUChar("mask", 0);
  feedsToday = prefs.getUChar("count", 0);
  Serial.printf("Saved records: day %ld, slots handled mask 0x%02X, feedings %d\n",
                fedDay, fedMask, feedsToday);

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);        // Do not wait: the feeder must not depend on Wi-Fi
  configTzTime(TIMEZONE, "pool.ntp.org", "time.nist.gov");

  server.on("/", []() { server.send(200, "text/html", INDEX_HTML); });
  server.on("/api/status", handleStatus);
  server.on("/api/feed", HTTP_POST, handleFeed);
  static const char *headerKeys[] = {"X-Requested-With"};
  server.collectHeaders(headerKeys, 1);       // Without this, the header is not kept
  server.begin();

  Serial.println("Pet feeder ready. Waiting for the clock...");
}

void loop() {
  unsigned long now = millis();

  server.handleClient();
  handleButton(now);

  if (now - lastCheck >= 1000) {
    lastCheck = now;
    checkSlots();
  }

  // Status LED: fast blink = clock not set. Brief flash = all well.
  if (!feeding) {
    if (!timeIsValid()) digitalWrite(ledPin, (now / 200) % 2);
    else digitalWrite(ledPin, (now % 5000) < 80);
  }

  if (now - lastWifiCheck >= 10000) {
    lastWifiCheck = now;
    if (WiFi.status() != WL_CONNECTED) {
      WiFi.disconnect();
      WiFi.reconnect();
    }
  }
}
