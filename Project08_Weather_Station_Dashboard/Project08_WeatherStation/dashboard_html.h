// dashboard_html.h: the dashboard web page, stored as text.

const char DASHBOARD_HTML[] = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>ESP32 Weather Station</title>
<style>
  :root {
    --bg:#f2f4f7; --card:#ffffff; --text:#1c1f24; --muted:#6b7280; --line:#e5e7eb;
    --temp:#ea580c; --hum:#2563eb; --ok:#16a34a; --bad:#dc2626;
  }
  @media (prefers-color-scheme: dark) {
    :root {
      --bg:#111418; --card:#1c2128; --text:#e6e8eb; --muted:#9aa3ad; --line:#2d343d;
      --temp:#fb923c; --hum:#60a5fa; --ok:#4ade80; --bad:#f87171;
    }
  }
  * { box-sizing:border-box; }
  body { margin:0; padding:16px; background:var(--bg); color:var(--text);
         font-family:system-ui,sans-serif; }
  .wrap { max-width:760px; margin:0 auto; }
  header { display:flex; justify-content:space-between; align-items:center;
           gap:10px; margin-bottom:14px; }
  h1 { font-size:1.25rem; margin:0; }
  .controls { display:flex; gap:8px; align-items:center; }
  .pill { font-size:.8rem; padding:5px 11px; border-radius:99px; background:var(--card);
          color:var(--muted); border:1px solid var(--line); }
  .pill.ok { color:var(--ok); }
  .pill.bad { color:var(--bad); }
  button { font:inherit; font-size:.85rem; padding:5px 12px; border-radius:99px;
           border:1px solid var(--line); background:var(--card); color:var(--text);
           cursor:pointer; }
  .grid { display:grid; grid-template-columns:1fr 1fr; gap:12px; }
  .card { background:var(--card); border-radius:16px; padding:16px 18px;
          box-shadow:0 2px 12px rgba(0,0,0,.08); }
  .wide { grid-column:1 / -1; }
  .label { color:var(--muted); font-size:.85rem; }
  .value { font-size:2.6rem; font-weight:600; line-height:1.1; margin:4px 0; }
  .sub { color:var(--muted); font-size:.85rem; min-height:1.2em; }
  .temp { color:var(--temp); }
  .hum { color:var(--hum); }
  .legend { display:flex; gap:16px; font-size:.85rem; color:var(--muted); margin-bottom:8px; }
  .dot { display:inline-block; width:10px; height:10px; border-radius:50%; margin-right:6px; }
  canvas { width:100%; height:240px; display:block; }
  footer { text-align:center; color:var(--muted); font-size:.8rem; margin-top:14px; }
  @media (max-width:480px) { .value { font-size:2.1rem; } }
</style>
</head>
<body>
<div class="wrap">

  <header>
    <h1>Weather Station</h1>
    <div class="controls">
      <button id="unitBtn" onclick="toggleUnit()">&deg;C</button>
      <span id="pill" class="pill">Connecting...</span>
    </div>
  </header>

  <div class="grid">
    <div class="card">
      <div class="label">Temperature</div>
      <div id="tVal" class="value temp">--</div>
      <div id="tSub" class="sub">&nbsp;</div>
    </div>

    <div class="card">
      <div class="label">Humidity</div>
      <div id="hVal" class="value hum">--</div>
      <div id="hSub" class="sub">&nbsp;</div>
    </div>

    <div class="card wide">
      <div class="label">Conditions</div>
      <div id="comfort" style="font-size:1.4rem;font-weight:600;margin:4px 0">--</div>
      <div id="feels" class="sub">&nbsp;</div>
    </div>

    <div class="card wide">
      <div class="label" style="margin-bottom:8px">History (last 24 hours)</div>
      <div class="legend">
        <span><span class="dot" style="background:var(--temp)"></span>Temperature</span>
        <span><span class="dot" style="background:var(--hum)"></span>Humidity</span>
      </div>
      <canvas id="chart"></canvas>
    </div>
  </div>

  <footer id="foot">&nbsp;</footer>
</div>

<script>
  const deg = '\u00B0';
  const S = { unit:'C', cur:null, hist:null, online:false };

  try { S.unit = localStorage.getItem('unit') || 'C'; } catch (e) {}

  const $ = id => document.getElementById(id);
  const conv = c => S.unit === 'F' ? c * 9 / 5 + 32 : c;
  const fmt = c => conv(c).toFixed(1);

  function toggleUnit() {
    S.unit = S.unit === 'C' ? 'F' : 'C';
    try { localStorage.setItem('unit', S.unit); } catch (e) {}
    render();
    drawChart();
  }

  function uptimeText(s) {
    const d = Math.floor(s / 86400);
    const h = Math.floor((s % 86400) / 3600);
    const m = Math.floor((s % 3600) / 60);
    return (d ? d + 'd ' : '') + (h ? h + 'h ' : '') + m + 'm';
  }

  function comfort(t, h) {
    if (t >= 20 && t <= 26 && h >= 30 && h <= 60) return 'Comfortable';
    const parts = [];
    if (t < 20) parts.push('cool'); else if (t > 26) parts.push('warm');
    if (h < 30) parts.push('dry'); else if (h > 60) parts.push('humid');
    const text = parts.join(' and ');
    return text.charAt(0).toUpperCase() + text.slice(1);
  }

  function render() {
    $('unitBtn').textContent = deg + S.unit;
    const c = S.cur;
    const pill = $('pill');

    if (!S.online) {
      pill.textContent = 'Offline';
      pill.className = 'pill bad';
    }
    if (!c) return;

    if (S.online) {
      pill.textContent = c.valid ? 'Live' : 'Sensor error';
      pill.className = c.valid ? 'pill ok' : 'pill bad';
    }

    if (c.valid) {
      $('tVal').textContent = fmt(c.temp) + deg + S.unit;
      $('hVal').textContent = c.hum.toFixed(1) + ' %';
      $('comfort').textContent = comfort(c.temp, c.hum);
      $('feels').textContent = 'Feels like ' + fmt(c.feels) + deg + S.unit;
    } else {
      $('tVal').textContent = '--';
      $('hVal').textContent = '--';
      $('comfort').textContent = 'No sensor data';
      $('feels').textContent = 'Check the sensor wiring';
    }

    $('tSub').textContent = (c.min !== undefined)
      ? 'Low ' + fmt(c.min) + '  /  High ' + fmt(c.max) : '\u00A0';

    $('foot').textContent = 'Wi-Fi ' + c.rssi + ' dBm  \u2022  Up ' +
      uptimeText(c.uptime) + '  \u2022  Free memory ' + Math.round(c.heap / 1024) + ' KB';
  }

  async function loadCurrent() {
    try {
      const response = await fetch('/api/current', { cache: 'no-store' });
      S.cur = await response.json();
      S.online = true;
    } catch (e) {
      S.online = false;
    }
    render();
  }

  async function loadHistory() {
    try {
      const response = await fetch('/api/history', { cache: 'no-store' });
      S.hist = await response.json();
      drawChart();
    } catch (e) {}
  }

  function drawChart() {
    const canvas = $('chart');
    const dpr = window.devicePixelRatio || 1;
    const w = canvas.clientWidth;
    const h = canvas.clientHeight;
    canvas.width = w * dpr;
    canvas.height = h * dpr;

    const g = canvas.getContext('2d');
    g.scale(dpr, dpr);
    g.clearRect(0, 0, w, h);

    const css = getComputedStyle(document.documentElement);
    const col = name => css.getPropertyValue(name).trim();
    const H = S.hist;

    const temps = H ? H.temp.filter(v => v !== null).map(conv) : [];
    if (!H || H.count < 2 || temps.length < 2) {
      g.fillStyle = col('--muted');
      g.font = '14px system-ui, sans-serif';
      g.textAlign = 'center';
      const mins = H ? Math.round(H.interval / 60) : 5;
      g.fillText('Collecting data... (one point every ' + mins + ' min)', w / 2, h / 2);
      return;
    }

    const padL = 44, padR = 40, padT = 12, padB = 26;
    const pw = w - padL - padR;
    const ph = h - padT - padB;
    const n = H.temp.length;

    let tMin = Math.min(...temps);
    let tMax = Math.max(...temps);
    if (tMax - tMin < 2) {
      const mid = (tMax + tMin) / 2;
      tMin = mid - 1;
      tMax = mid + 1;
    }
    const tPad = (tMax - tMin) * 0.1;
    tMin -= tPad;
    tMax += tPad;

    const x = i => padL + pw * (i / (n - 1));
    const yT = v => padT + ph * (1 - (conv(v) - tMin) / (tMax - tMin));
    const yH = v => padT + ph * (1 - v / 100);

    // Grid lines and axis labels
    g.font = '11px system-ui, sans-serif';
    g.lineWidth = 1;
    for (let k = 0; k <= 4; k++) {
      const y = padT + ph * (k / 4);
      g.strokeStyle = col('--line');
      g.beginPath(); g.moveTo(padL, y); g.lineTo(w - padR, y); g.stroke();

      g.fillStyle = col('--temp');
      g.textAlign = 'right';
      g.fillText((tMax - (tMax - tMin) * k / 4).toFixed(0), padL - 6, y + 4);

      g.fillStyle = col('--hum');
      g.textAlign = 'left';
      g.fillText((100 - 25 * k) + '%', w - padR + 6, y + 4);
    }

    // Time labels
    const totalMin = Math.round((n - 1) * H.interval / 60);
    const label = totalMin >= 120 ? Math.round(totalMin / 60) + ' h ago' : totalMin + ' min ago';
    g.fillStyle = col('--muted');
    g.textAlign = 'left';
    g.fillText(label, padL, h - 6);
    g.textAlign = 'right';
    g.fillText('now', w - padR, h - 6);

    // Draw one data series, leaving gaps where readings are missing
    function plot(series, yFn, color) {
      g.strokeStyle = color;
      g.lineWidth = 2;
      g.lineJoin = 'round';
      g.beginPath();
      let drawing = false;
      for (let i = 0; i < series.length; i++) {
        if (series[i] === null) { drawing = false; continue; }
        const px = x(i), py = yFn(series[i]);
        if (!drawing) { g.moveTo(px, py); drawing = true; }
        else g.lineTo(px, py);
      }
      g.stroke();
    }

    plot(H.hum, yH, col('--hum'));
    plot(H.temp, yT, col('--temp'));
  }

  window.addEventListener('resize', drawChart);
  window.matchMedia('(prefers-color-scheme: dark)').addEventListener('change', drawChart);

  loadCurrent();
  loadHistory();
  setInterval(loadCurrent, 5000);      // Live values every 5 seconds
  setInterval(loadHistory, 60000);     // Chart every minute
</script>
</body>
</html>
)rawliteral";
