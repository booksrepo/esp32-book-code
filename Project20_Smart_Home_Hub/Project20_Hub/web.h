// web.h: the local dashboard (layer 4), with a password on every route.
#pragma once
#include <WebServer.h>

WebServer server(80);

const char DASH_HTML[] = R"rawliteral(
<!DOCTYPE html>
<html lang="en"><head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Smart Home Hub</title>
<style>
  :root{--bg:#f2f4f7;--card:#fff;--text:#1c1f24;--muted:#6b7280;--accent:#2563eb;--bad:#dc2626;--line:#e5e7eb}
  @media(prefers-color-scheme:dark){:root{--bg:#111418;--card:#1c2128;--text:#e6e8eb;--muted:#9aa3ad;--accent:#60a5fa;--bad:#f87171;--line:#2d343d}}
  *{box-sizing:border-box}
  body{margin:0;padding:14px;background:var(--bg);color:var(--text);font-family:system-ui,sans-serif}
  .wrap{max-width:560px;margin:0 auto}
  .card{background:var(--card);border-radius:16px;padding:14px 16px;margin-bottom:12px;box-shadow:0 2px 12px rgba(0,0,0,.08)}
  .row{display:flex;justify-content:space-between;align-items:center;gap:8px}
  .big{font-size:2rem;font-weight:600}
  .muted{color:var(--muted);font-size:.85rem}
  .seg{display:flex;gap:6px;margin-top:8px}
  button{flex:1;font:inherit;padding:9px 0;border-radius:10px;border:1px solid var(--line);background:var(--card);color:var(--text);cursor:pointer}
  button.on{background:var(--accent);color:#fff;border-color:var(--accent)}
  #faults.bad{color:var(--bad);font-weight:600}
  #events{font-size:.78rem;color:var(--muted);line-height:1.5;margin:6px 0 0;padding-left:16px}
</style></head>
<body><div class="wrap">
  <div class="card">
    <div class="row"><div><div class="muted">Temperature</div><div id="temp" class="big">--</div></div>
    <div><div class="muted">Humidity</div><div id="hum" class="big">--</div></div></div>
    <div id="meta" class="muted" style="margin-top:6px">&nbsp;</div>
  </div>
  <div class="card"><div class="row"><strong>Lamp</strong><span id="lampState" class="muted"></span></div>
    <div class="seg" id="lampSeg"></div></div>
  <div class="card"><div class="row"><strong>Fan</strong><span id="fanState" class="muted"></span></div>
    <div class="seg" id="fanSeg"></div></div>
  <div class="card"><div class="row"><strong>Away mode</strong>
    <button id="awayBtn" style="flex:0 0 90px" onclick="toggleAway()">Off</button></div></div>
  <div class="card"><div class="muted">Faults</div><div id="faults">none</div>
    <ul id="events"></ul></div>
</div>
<script>
  const $ = id => document.getElementById(id);
  let away = false;
  const modes = ['auto','on','off'];

  function seg(el, out, mode) {
    $(el).innerHTML = modes.map(m =>
      '<button class="' + (m === mode ? 'on' : '') + '" onclick="setMode(\'' + out + '\',\'' + m + '\')">' + m.toUpperCase() + '</button>').join('');
  }
  async function call(url) {
    try {
      const r = await fetch(url, { cache: 'no-store' });
      const d = await r.json();
      $('temp').textContent = d.temp === null ? '--' : d.temp.toFixed(1) + '\u00B0C';
      $('hum').textContent = d.hum === null ? '--' : d.hum.toFixed(0) + '%';
      $('meta').textContent = d.time + '  |  Wi-Fi ' + d.rssi + ' dBm  |  light ' + d.light + (d.dark ? ' (dark)' : '');
      $('lampState').textContent = d.lamp.on ? 'ON' : 'off';
      $('fanState').textContent = d.fan.on ? 'ON' : 'off';
      seg('lampSeg', 'lamp', d.lamp.mode);
      seg('fanSeg', 'fan', d.fan.mode);
      away = d.away;
      $('awayBtn').textContent = away ? 'On' : 'Off';
      $('awayBtn').className = away ? 'on' : '';
      $('faults').textContent = d.faults;
      $('faults').className = d.faults === 'none' ? '' : 'bad';
      $('events').innerHTML = d.events.map(e => '<li>' + e.replace(/</g, '&lt;') + '</li>').join('');
    } catch (e) { $('meta').textContent = 'Hub not reachable'; }
  }
  function setMode(out, mode) { call('/api/mode?out=' + out + '&mode=' + mode); }
  function toggleAway() { call('/api/away?on=' + (away ? 0 : 1)); }
  call('/api/state');
  setInterval(() => call('/api/state'), 3000);
</script>
</body></html>
)rawliteral";

bool authOk() {
  if (!server.authenticate(WEB_USER, WEB_PASSWORD)) {
    server.requestAuthentication();
    return false;
  }
  return true;
}

void sendState() {
  JsonDocument d;
  if (isnan(tempC)) d["temp"] = nullptr; else d["temp"] = roundf(tempC * 10.0f) / 10.0f;
  if (isnan(humPct)) d["hum"] = nullptr; else d["hum"] = roundf(humPct);
  d["light"] = lightRaw;
  d["dark"] = isDark;
  d["away"] = awayMode;
  d["faults"] = faultList();
  d["time"] = timeStamp();
  d["rssi"] = WiFi.RSSI();
  d["lamp"]["on"] = outs[OUT_LAMP].on;  d["lamp"]["mode"] = modeName(outs[OUT_LAMP].mode);
  d["fan"]["on"]  = outs[OUT_FAN].on;   d["fan"]["mode"]  = modeName(outs[OUT_FAN].mode);

  JsonArray ev = d["events"].to<JsonArray>();
  for (int k = 0; k < evCount; k++) ev.add(events[(evPos - 1 - k + 10) % 10]);   // Newest first

  String out;
  serializeJson(d, out);
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", out);
}

void handleMode() {
  if (!authOk()) return;
  String which = server.arg("out"), m = server.arg("mode");
  int i = (which == "lamp") ? OUT_LAMP : (which == "fan") ? OUT_FAN : -1;
  OutMode mode;
  if (i < 0) { server.send(400, "application/json", "{\"error\":\"unknown output\"}"); return; }
  if (m == "auto") mode = M_AUTO; else if (m == "on") mode = M_ON; else if (m == "off") mode = M_OFF;
  else { server.send(400, "application/json", "{\"error\":\"unknown mode\"}"); return; }
  setMode(i, mode, "web");
  sendState();
}

void handleAway() {
  if (!authOk()) return;
  setAway(server.arg("on") == "1", "web");
  sendState();
}

void initWeb() {
  server.on("/", []() { if (authOk()) server.send(200, "text/html", DASH_HTML); });
  server.on("/api/state", []() { if (authOk()) sendState(); });
  server.on("/api/mode", handleMode);
  server.on("/api/away", handleAway);
  server.begin();
}
