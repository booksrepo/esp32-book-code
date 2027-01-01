/*
  Project 15, Stage 2: Schedule Engine
  Fixed-time and sunrise/sunset events control a lamp.
  After a restart, the lamp takes the state the schedule says it should have NOW.
*/

#include <WiFi.h>
#include <time.h>
#include <math.h>
#include "config.h"

const int lampPin = 4;                       // LED (or a relay from Project 12)
const time_t MIN_VALID_TIME = 1700000000;    // Any time before this means "clock not set"

// ---------- Days of the week as bits (0 = Sunday) ----------
const uint8_t SUN = 1 << 0, MON = 1 << 1, TUE = 1 << 2, WED = 1 << 3,
              THU = 1 << 4, FRI = 1 << 5, SAT = 1 << 6;
const uint8_t WEEKDAYS = MON | TUE | WED | THU | FRI;
const uint8_t EVERYDAY = 0x7F;

// ---------- The schedule ----------
enum Trigger { AT_TIME, AT_SUNRISE, AT_SUNSET };

struct Event {
  const char *name;
  uint8_t days;       // Which days it applies to
  Trigger trigger;    // Fixed time, or relative to sunrise/sunset
  int minutes;        // AT_TIME: minutes after midnight. Sun events: offset in minutes
  bool lampOn;        // The state this event sets
};

Event events[] = {
  {"Evening on",  EVERYDAY, AT_SUNSET,  -15,        true },
  {"Night off",   EVERYDAY, AT_TIME,    23 * 60,    false},
  {"Early on",    WEEKDAYS, AT_TIME,    5 * 60 + 45, true },
  {"Morning off", EVERYDAY, AT_SUNRISE, +15,        false},
};
const int NUM_EVENTS = sizeof(events) / sizeof(events[0]);

// ---------- Sunrise and sunset (Almanac for Computers algorithm) ----------
static double degToRad(double d) { return d * PI / 180.0; }
static double radToDeg(double r) { return r * 180.0 / PI; }
static double normDeg(double d) {
  while (d < 0) d += 360.0;
  while (d >= 360.0) d -= 360.0;
  return d;
}

// Returns minutes after local midnight, or -1 if the sun does not rise or set that day
int sunEventMinutes(int dayOfYear, double lat, double lon, double utcOffsetHours, bool sunrise) {
  const double zenith = 90.833;   // Sun's upper edge on the horizon, with refraction

  double lngHour = lon / 15.0;
  double t = dayOfYear + (((sunrise ? 6.0 : 18.0) - lngHour) / 24.0);

  double M = (0.9856 * t) - 3.289;   // Sun's mean anomaly
  double L = normDeg(M + 1.916 * sin(degToRad(M)) + 0.020 * sin(degToRad(2 * M)) + 282.634);

  double RA = normDeg(radToDeg(atan(0.91764 * tan(degToRad(L)))));
  double Lquadrant  = floor(L / 90.0) * 90.0;
  double RAquadrant = floor(RA / 90.0) * 90.0;
  RA = (RA + (Lquadrant - RAquadrant)) / 15.0;   // In hours

  double sinDec = 0.39782 * sin(degToRad(L));
  double cosDec = cos(asin(sinDec));

  double cosH = (cos(degToRad(zenith)) - (sinDec * sin(degToRad(lat)))) /
                (cosDec * cos(degToRad(lat)));
  if (cosH > 1.0 || cosH < -1.0) return -1;   // Sun never rises, or never sets

  double H = sunrise ? 360.0 - radToDeg(acos(cosH)) : radToDeg(acos(cosH));
  H /= 15.0;

  double T = H + RA - (0.06571 * t) - 6.622;
  double UT = fmod(T - lngHour, 24.0);
  if (UT < 0) UT += 24.0;

  double local = fmod(UT + utcOffsetHours, 24.0);
  if (local < 0) local += 24.0;

  return ((int)(local * 60.0 + 0.5)) % 1440;
}

// ---------- Time helpers ----------
bool timeIsValid() { return time(nullptr) > MIN_VALID_TIME; }

// How far local time is from UTC right now, in seconds (includes daylight saving)
long localUtcOffsetSeconds(time_t now) {
  struct tm utc;
  gmtime_r(&now, &utc);
  utc.tm_isdst = -1;
  time_t asLocal = mktime(&utc);   // Treats the UTC fields as if they were local time
  return (long)(now - asLocal);
}

String hhmm(int minutes) {
  if (minutes < 0) return "--:--";
  char buf[8];
  snprintf(buf, sizeof(buf), "%02d:%02d", minutes / 60, minutes % 60);
  return String(buf);
}

// ---------- Resolving events ----------
// The minute of the given local day (0..1439) at which an event fires, or -1
int eventMinuteOn(const Event &e, long dayIndex, double utcOffsetHours) {
  time_t dayStart = (time_t)dayIndex * 86400;   // Treat the local day as a UTC day
  struct tm d;
  gmtime_r(&dayStart, &d);

  if (!(e.days & (1 << d.tm_wday))) return -1;   // Not today

  int base;
  switch (e.trigger) {
    case AT_TIME:
      return (e.minutes >= 0 && e.minutes < 1440) ? e.minutes : -1;
    case AT_SUNRISE:
      base = sunEventMinutes(d.tm_yday + 1, LATITUDE, LONGITUDE, utcOffsetHours, true);
      break;
    case AT_SUNSET:
    default:
      base = sunEventMinutes(d.tm_yday + 1, LATITUDE, LONGITUDE, utcOffsetHours, false);
      break;
  }
  if (base < 0) return -1;

  int m = base + e.minutes;
  return (m >= 0 && m < 1440) ? m : -1;   // Ignore offsets that cross midnight
}

// What state should the lamp be in at this moment? -1 means "no event found"
int desiredLampState(long absMinute, double utcOffsetHours) {
  long today = absMinute / 1440;
  int bestState = -1;
  long bestTime = -1;

  for (long day = today - 1; day <= today; day++) {          // Yesterday and today
    for (int i = 0; i < NUM_EVENTS; i++) {
      int m = eventMinuteOn(events[i], day, utcOffsetHours);
      if (m < 0) continue;
      long when = day * 1440 + m;
      if (when <= absMinute && when > bestTime) {
        bestTime = when;
        bestState = events[i].lampOn ? 1 : 0;
      }
    }
  }
  return bestState;
}

// ---------- The lamp ----------
bool lampOn = false;

void setLamp(bool on, const char *why) {
  lampOn = on;
  digitalWrite(lampPin, on ? HIGH : LOW);
  Serial.printf("Lamp %s  (%s)\n", on ? "ON" : "OFF", why);
}

// ---------- Printing today's plan ----------
void printToday(long absMinute, double utcOffsetHours) {
  long day = absMinute / 1440;
  time_t dayStart = (time_t)day * 86400;
  struct tm d;
  gmtime_r(&dayStart, &d);

  int rise = sunEventMinutes(d.tm_yday + 1, LATITUDE, LONGITUDE, utcOffsetHours, true);
  int set  = sunEventMinutes(d.tm_yday + 1, LATITUDE, LONGITUDE, utcOffsetHours, false);

  Serial.println("------ Today's plan ------");
  Serial.printf("Sunrise %s   Sunset %s\n", hhmm(rise).c_str(), hhmm(set).c_str());
  for (int i = 0; i < NUM_EVENTS; i++) {
    int m = eventMinuteOn(events[i], day, utcOffsetHours);
    Serial.printf("  %-12s %s  -> lamp %s\n", events[i].name, hhmm(m).c_str(),
                  events[i].lampOn ? "ON" : "OFF");
  }
  Serial.println("--------------------------");
}

// ---------- The engine ----------
long lastAbsMinute = -1;   // The last minute we have processed

void checkSchedule() {
  time_t now = time(nullptr);
  if (now < MIN_VALID_TIME) return;   // Clock not set: do nothing

  long offset = localUtcOffsetSeconds(now);
  double offsetHours = offset / 3600.0;
  long absMinute = (now + offset) / 60;   // Minutes since 1970, in LOCAL time

  // First valid time, or the clock jumped: do not fire events. Just catch up the lamp.
  if (lastAbsMinute < 0 || absMinute < lastAbsMinute || absMinute - lastAbsMinute > 5) {
    bool firstTime = (lastAbsMinute < 0);
    lastAbsMinute = absMinute;

    printToday(absMinute, offsetHours);
    int state = desiredLampState(absMinute, offsetHours);
    if (state >= 0) setLamp(state == 1, firstTime ? "state at startup" : "state after clock change");
    return;
  }

  // Process every minute that has passed since the last check, exactly once
  while (lastAbsMinute < absMinute) {
    lastAbsMinute++;
    long day = lastAbsMinute / 1440;
    int minuteOfDay = lastAbsMinute % 1440;

    if (minuteOfDay == 0) printToday(lastAbsMinute, offsetHours);   // New day

    for (int i = 0; i < NUM_EVENTS; i++) {
      if (eventMinuteOn(events[i], day, offsetHours) == minuteOfDay) {
        setLamp(events[i].lampOn, events[i].name);
      }
    }
  }
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  pinMode(lampPin, OUTPUT);
  digitalWrite(lampPin, LOW);

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);   // Do not block: the schedule starts when the time arrives
  configTzTime(TIMEZONE, "pool.ntp.org", "time.nist.gov");
  Serial.println("Waiting for the time...");
}

void loop() {
  static unsigned long lastCheck = 0;
  unsigned long now = millis();

  if (now - lastCheck >= 1000) {
    lastCheck = now;
    checkSchedule();
  }
}
