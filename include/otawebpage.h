#pragma once
#include <pgmspace.h>

const char OTA_PAGE_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>Holiday Countdown</title>
  <style>
    body { font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, sans-serif; background: #111; color: #eee; margin: 0; padding: 14px; }
    .tabs { display: flex; max-width: 420px; margin: 0 auto 14px auto; background: #1c1c1e; padding: 4px; border-radius: 10px; border: 1px solid #2c2c2e; }
    .tab-btn { flex: 1; margin: 0; padding: 10px 6px; background: transparent; color: #aaa; border: none; border-radius: 8px; font-size: 14px; font-weight: 600; cursor: pointer; }
    .tab-btn.active { background: #00acc1; color: #fff; }
    .tab-btn:hover:not(.active) { background: #2c2c2e; color: #fff; }
    .tab-panel { display: none; }
    .tab-panel.active { display: block; }
    .card { background: #1c1c1e; max-width: 420px; margin: 0 auto 12px auto; padding: 16px 18px; border-radius: 12px; box-shadow: 0 4px 12px rgba(0,0,0,0.45); border: 1px solid #28282b; }
    .save-card { padding: 12px 18px; }
    h2 { color: #4dd0e1; margin: 0 0 10px 0; font-size: 15px; text-transform: uppercase; letter-spacing: 0.7px; }
    h3 { color: #4dd0e1; margin: 18px 0 8px 0; font-size: 13px; text-transform: uppercase; letter-spacing: 0.6px; }
    label.field { display: block; text-align: left; font-size: 12px; color: #aaa; margin: 10px 0 4px 0; }
    .row-2 { display: grid; grid-template-columns: 1fr 1fr; gap: 10px; margin-top: 10px; }
    .row-2 .field { margin-top: 0; }
    input[type=text], input[type=date], input[type=time] {
      width: 100%; box-sizing: border-box; padding: 9px 10px; border-radius: 8px;
      border: 1px solid #333; background: #2c2c2e; color: #fff; font-size: 15px;
    }
    .grid { display: grid; grid-template-columns: 1fr 1fr; gap: 8px; text-align: left; }
    .chk { background: #2c2c2e; padding: 9px 10px; border-radius: 8px; display: flex; align-items: center; gap: 8px; font-size: 13px; cursor: pointer; }
    input[type=checkbox] { width: 17px; height: 17px; accent-color: #00acc1; flex-shrink: 0; }
    button { width: 100%; margin-top: 14px; background: #00acc1; color: #fff; border: none; padding: 11px; font-size: 15px; font-weight: bold; border-radius: 8px; cursor: pointer; }
    button:hover { background: #00838f; }
    .save-btn { margin-top: 0; background: #00acc1; font-size: 16px; padding: 12px; }
    .danger-btn { margin-top: 10px; background: #c62828; font-size: 13px; padding: 10px; }
    .danger-btn:hover { background: #b71c1c; }
    .mini-reset { width: auto; margin: 0; padding: 4px 10px; font-size: 11px; background: #c62828; border-radius: 6px; }
    .mini-reset:hover { background: #b71c1c; }
    .test-grid { display: grid; grid-template-columns: 1fr 1fr; gap: 8px; }
    .test-btn { margin-top: 0; padding: 10px 8px; font-size: 13px; font-weight: 600; line-height: 1.25; }
    .test-btn:hover { filter: brightness(0.9); }
    .ota-btn { background: #37474f; }
    .ota-btn:hover { background: #455a64; }
    input[type=file] {
      display: block; width: 100%; box-sizing: border-box;
      padding: 12px; margin: 10px 0;
      background: #2c2c2e; border: 1px solid #444; border-radius: 8px;
      color: #eee; font-size: 16px;
    }
    input[type=file]::file-selector-button {
      background: #00acc1; color: #fff; border: none;
      padding: 8px 14px; margin-right: 12px;
      border-radius: 6px; font-size: 15px; font-weight: bold;
    }
    #progWrap { display: none; margin-top: 14px; background: #2c2c2e; border-radius: 8px; overflow: hidden; height: 22px; }
    #progBar { width: 0%; height: 100%; background: #00acc1; transition: width 0.2s; }
    #otaStatus, #testStatus { font-size: 12px; color: #aaa; margin-top: 8px; text-align: center; min-height: 16px; }
    .info-row { display: flex; justify-content: space-between; padding: 7px 0; border-bottom: 1px solid #2c2c2e; font-size: 13px; }
    .info-row:last-child { border-bottom: none; }
    .info-k { color: #aaa; }
    .info-v { color: #fff; font-weight: 600; font-family: ui-monospace, SFMono-Regular, Menlo, monospace; text-align: right; }
    .mem-bar-bg { width: 100%; height: 9px; background: #2c2c2e; border-radius: 5px; overflow: hidden; margin: 5px 0 10px 0; }
    .mem-bar-fill { height: 100%; background: #00acc1; width: 0%; transition: width 0.3s; }
    .spark-box { background: #141416; border: 1px solid #2c2c2e; border-radius: 8px; padding: 8px 10px; margin: 8px 0 12px 0; }
    .spark-hdr { display: flex; justify-content: space-between; align-items: center; font-size: 12px; color: #aaa; margin-bottom: 4px; }
    .spark-svg { width: 100%; height: 44px; display: block; }
    .info-actions { display: flex; gap: 10px; margin-top: 16px; align-items: stretch; }
    .info-actions button { margin-top: 0; flex: 1; }
    .info-actions .chk { flex: 1; justify-content: center; }
  </style>
</head>
<body>
  <div class="tabs">
    <button type="button" class="tab-btn active" data-tab="settingsTab">Settings</button>
    <button type="button" class="tab-btn" data-tab="screenTab">Screen</button>
    <button type="button" class="tab-btn" data-tab="updateTab">Update</button>
    <button type="button" class="tab-btn" data-tab="infoTab">Info</button>
  </div>
  <div id="settingsTab" class="tab-panel active">
    <form method="POST" action="/save">
      <div class="card">
        <h2>Holiday Settings</h2>
        <label class="field" style="margin-top:0">Destination</label>
        <input type="text" id="fWhere" name="where" maxlength="20" required>
        <div class="row-2">
          <div>
            <label class="field">Departure Date</label>
            <input type="date" id="fDate" name="date" required>
          </div>
          <div>
            <label class="field">Departure Time (UK)</label>
            <input type="time" id="fTime" name="time" required>
          </div>
        </div>
        <label class="chk" style="margin-top:10px;"><input type="checkbox" id="cIsl1h" name="isl1h" value="1">Resort Time +1h</label>
      </div>

      <div class="card">
        <h2>You</h2>
        <div class="row-2" style="margin-top:0">
          <div>
            <label class="field">Home City</label>
            <input type="text" id="fHomeWhere" name="homewhere" maxlength="20" required>
          </div>
          <div>
            <label class="field">Birthday</label>
            <input type="date" id="fBday" name="bday">
          </div>
        </div>
      </div>

      <div class="card">
        <h2>Options</h2>
        <div class="grid">
          <label class="chk"><input type="checkbox" id="cSsaver" name="screensaver" value="1">Screensaver</label>
          <label class="chk"><input type="checkbox" id="cDim" name="dim" value="1">Auto-Dim</label>
          <label class="chk"><input type="checkbox" id="cBdayen" name="birthday.celebrate" value="1">Birthday</label>
        </div>
      </div>

      <div class="card save-card">
        <button type="submit" class="save-btn">Save &amp; Restart</button>
      </div>
    </form>

    <div class="card">
      <h2>Test &amp; Live Views</h2>
      <div class="test-grid">
        <button type="button" class="test-btn" id="testBdayBtn" style="background:#6a1b9a;">Preview Birthday</button>
        <button type="button" class="test-btn" id="testSsaverBtn" style="background:#00695c;">Preview Screensaver</button>
        <button type="button" class="test-btn" id="openIssBtn" style="background:#0277bd;">Live ISS Tracker</button>
        <button type="button" class="test-btn" id="openPlanetsBtn" style="background:#4527a0;">Planets &amp; Moon</button>
      </div>
      <div id="testStatus"></div>
    </div>
  </div>

  <div id="screenTab" class="tab-panel">
    <div class="card">
      <div style="display:flex;justify-content:space-between;align-items:center;margin-bottom:10px;">
        <span id="screenStatus" style="font-size:12px;color:#aaa;">Ready</span>
      </div>
      <div style="background:#000;border:1px solid #333;border-radius:8px;overflow:hidden;width:320px;height:240px;margin:0 auto;">
        <img id="liveScreenImg" width="320" height="240" alt="ESP32 Screen" style="width:320px;height:240px;display:block;image-rendering:pixelated;">
      </div>
      <div class="info-actions">
        <button type="button" id="refreshScreenBtn" style="background:#00acc1;">Refresh</button>
        <label class="chk"><input type="checkbox" id="autoScreenChk" checked>Auto (5s)</label>
      </div>
    </div>
  </div>

  <div id="updateTab" class="tab-panel">
    <div class="card">
      <h2 style="font-size:18px;text-transform:none;letter-spacing:0;">Software Update</h2>
      <p style="font-size:13px;color:#aaa;margin:0 0 6px 0">Device: <b id="devHost">...</b></p>
      <p style="font-size:13px;color:#4dd0e1;margin:0 0 14px 0">Installed: <b id="devVer">...</b></p>

      <button type="button" id="checkGhBtn" style="margin-top:0;background:#00695c;">Check GitHub for Update</button>
      <div id="ghStatus" style="font-size:13px;color:#aaa;margin-top:8px;text-align:center;"></div>
      <button type="button" id="installGhBtn" style="display:none;background:#2e7d32;margin-top:10px;">Install Cloud Update</button>

      <hr style="border:0;border-top:1px solid #333;margin:18px 0;">

      <form id="otaForm">
        <label class="field" style="margin-top:0">Or upload manual .bin file:</label>
        <input type="file" id="fwFile" name="update" accept=".bin">
        <button type="submit" class="ota-btn" id="uploadBtn">Install</button>
      </form>
      <div id="progWrap"><div id="progBar"></div></div>
      <div id="otaStatus"></div>
    </div>
  </div>

  <div id="infoTab" class="tab-panel">
    <div class="card">
      <h2 style="font-size:18px;text-transform:none;letter-spacing:0;">Device Info</h2>
      <div id="infoContent" style="font-size:14px;color:#aaa;">Tap to load diagnostics...</div>
      <div class="info-actions">
        <button type="button" id="refreshInfoBtn" style="background:#37474f;">Refresh</button>
        <label class="chk"><input type="checkbox" id="autoRefreshChk" checked>Auto (5s)</label>
      </div>
    </div>
  </div>
  <script>
    let CURRENT_VER = "";
    let settingsLoaded = false;
    let cloudBinUrl = "";
    let autoRefreshTimer = null;
    let autoScreenTimer = null;
    let screenLoading = false;
    const hist = { cpu0: [], cpu1: [], heap: [], rssi: [] };

    function pushHist(arr, val) {
      arr.push(val);
      if (arr.length > 30) arr.shift();
    }

    function fmtBytes(b) {
      if (!b || b <= 0) return "0 B";
      if (b >= 1048576) return (b / 1048576).toFixed(2) + " MB";
      return (b / 1024).toFixed(1) + " KB";
    }

    function makeSpark(arr, minV, maxV, col, arr2, col2) {
      if (!arr || arr.length === 0) return "";
      const pts = arr.length === 1 ? [arr[0], arr[0]] : arr;
      const w = 300, h = 44;
      const span = Math.max(1, maxV - minV);
      function toPts(a) {
        const p = a.length === 1 ? [a[0], a[0]] : a;
        return p.map(function(v, i) {
          const x = ((i / (p.length - 1)) * w).toFixed(1);
          const norm = Math.max(0, Math.min(1, (v - minV) / span));
          const y = (h - 4 - norm * (h - 8)).toFixed(1);
          return x + "," + y;
        }).join(" ");
      }
      let lines = '<polyline fill="none" stroke="' + col + '" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round" points="' + toPts(pts) + '"/>';
      if (arr2 && arr2.length > 0) {
        lines += '<polyline fill="none" stroke="' + col2 + '" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round" points="' + toPts(arr2) + '"/>';
      }
      return '<svg class="spark-svg" viewBox="0 0 ' + w + ' ' + h + '" preserveAspectRatio="none">' + lines + '</svg>';
    }

    function resetNvsCategory(ns, label, btn) {
      if (!confirm('Reset "' + label + '" (' + ns + ') to factory defaults and reboot?')) return;
      btn.disabled = true;
      btn.textContent = 'Resetting...';
      fetch('/resetnvs?ns=' + encodeURIComponent(ns), { method: 'POST' })
        .then(function() { setTimeout(function() { location.reload(); }, 6000); })
        .catch(function() { setTimeout(function() { location.reload(); }, 6000); });
    }

    function resetAllUserNvs(btn) {
      if (!confirm('Erase ALL user settings (Holiday, Location, Birthday, Display, Touch, Geocode, Wi-Fi) and reboot into setup?')) return;
      btn.disabled = true;
      btn.textContent = 'Erasing All Settings...';
      fetch('/resetall', { method: 'POST' })
        .then(function() { setTimeout(function() { location.reload(); }, 6000); })
        .catch(function() { setTimeout(function() { location.reload(); }, 6000); });
    }

    function loadScreenShot() {
      if (screenLoading) return;
      const img = document.getElementById('liveScreenImg');
      const st = document.getElementById('screenStatus');
      screenLoading = true;
      st.style.color = '#ffd54f';
      st.textContent = 'Capturing...';

      const loader = new Image();
      loader.onload = function() {
        img.src = loader.src;
        screenLoading = false;
        const now = new Date();
        st.style.color = '#69f0ae';
        st.textContent = 'Updated ' + now.toTimeString().slice(0, 8);
      };
      loader.onerror = function() {
        screenLoading = false;
        st.style.color = '#ff8a80';
        st.textContent = 'Capture failed';
      };
      loader.src = '/screen.bmp?t=' + Date.now();
    }

    function syncScreenRefresh() {
      if (autoScreenTimer) {
        clearInterval(autoScreenTimer);
        autoScreenTimer = null;
      }
      if (document.getElementById('autoScreenChk').checked && document.getElementById('screenTab').classList.contains('active')) {
        autoScreenTimer = setInterval(loadScreenShot, 5000);
      }
    }

    function buildCategorizedNvsHtml(entries) {
      const cats = [
        { ns: 'holiday',       title: 'Holiday Destination & Date' },
        { ns: 'location',      title: 'Home Location' },
        { ns: 'birthday',      title: 'Birthday Celebration' },
        { ns: 'display',       title: 'Display, Audio & Mode' },
        { ns: 'touch',         title: 'Touchscreen Calibration' },
        { ns: 'geocode',       title: 'Cached Map Coordinates' },
        { ns: 'wifi_networks', title: 'Saved Wi-Fi Networks' }
      ];
      let html = '';
      cats.forEach(function(c) {
        const items = entries.filter(function(e) { return e.ns === c.ns; })
                             .sort(function(a, b) { return a.k.localeCompare(b.k); });
        html += '<div class="spark-box" style="margin-bottom:10px;">' +
                '<div class="spark-hdr" style="margin-bottom:6px;">' +
                '<b style="color:#4dd0e1;">' + c.title + ' (' + items.length + ')</b>' +
                '<button type="button" class="mini-reset" onclick="resetNvsCategory(\'' + c.ns + '\',\'' + c.title + '\',this)">Reset</button>' +
                '</div>';
        if (items.length === 0) {
          html += '<div class="info-row"><span class="info-k">Using defaults (empty)</span></div>';
        } else {
          items.forEach(function(e) {
            html += '<div class="info-row"><span class="info-k">' + e.k + '</span><span class="info-v">' + e.v + '</span></div>';
          });
        }
        html += '</div>';
      });

      const knownNs = cats.map(function(c) { return c.ns; });
      const sysItems = entries.filter(function(e) { return knownNs.indexOf(e.ns) === -1; })
                              .sort(function(a, b) { return (a.ns + '/' + a.k).localeCompare(b.ns + '/' + b.k); });
      if (sysItems.length > 0) {
        html += '<details style="margin:10px 0;"><summary style="cursor:pointer;font-size:12px;color:#aaa;padding:6px 0;">System &amp; Legacy Keys (' + sysItems.length + ')</summary>';
        sysItems.forEach(function(e) {
          html += '<div class="info-row"><span class="info-k">' + e.ns + ' / ' + e.k + '</span><span class="info-v">' + e.v + '</span></div>';
        });
        html += '</details>';
      }
      html += '<button type="button" class="danger-btn" onclick="resetAllUserNvs(this)">Reset All App Settings &amp; Reboot</button>';
      return html;
    }
    function loadSysInfo(silent) {
      const box = document.getElementById('infoContent');
      if (!silent) {
        box.innerHTML = '<div style="text-align:center;padding:16px;color:#aaa;">Loading ESP32 diagnostics...</div>';
      }
      fetch('/sysinfo')
        .then(function(r) { return r.json(); })
        .then(function(d) {
          CURRENT_VER = d.fw || "";
          document.getElementById('devHost').textContent = d.hostname || "";
          document.getElementById('devVer').textContent = "v" + CURRENT_VER;

          if (!settingsLoaded) {
            settingsLoaded = true;
            document.getElementById('fHomeWhere').value = d.homewhere || "Croydon";
            document.getElementById('fWhere').value = d.where || "";
            document.getElementById('fDate').value = d.date || "";
            document.getElementById('fTime').value = d.time || "";
            document.getElementById('fBday').value = d.bday || "";
            document.getElementById('cIsl1h').checked = !!d.isl1h;
            document.getElementById('cSsaver').checked = !!d.ssaver;
            document.getElementById('cDim').checked = !!d.dim;
            document.getElementById('cBdayen').checked = !!d.bdayen;
          }

          pushHist(hist.cpu0, d.cpu0);
          pushHist(hist.cpu1, d.cpu1);
          pushHist(hist.heap, +(d.heapFree / 1024).toFixed(1));
          pushHist(hist.rssi, d.rssi);

          const cpuMax = Math.max(25, ...hist.cpu0, ...hist.cpu1);
          const heapMin = Math.min(...hist.heap) - 2;
          const heapMax = Math.max(...hist.heap) + 2;
          const rssiMin = Math.min(-80, ...hist.rssi) - 3;
          const rssiMax = Math.max(-45, ...hist.rssi) + 3;

          const usedPct = d.heapTotal > 0 ? Math.round((d.heapUsed / d.heapTotal) * 100) : 0;
          const barCol = usedPct > 85 ? '#ff5252' : (usedPct > 70 ? '#ffd54f' : '#00acc1');
          const resetReasons = [
            'Unknown', 'Power On', 'External Pin', 'Software Reset',
            'Panic / Exception', 'Interrupt WDT', 'Task WDT', 'Other WDT',
            'Deep Sleep', 'Brownout', 'SDIO'
          ];
          const rstTxt = resetReasons[d.resetReason] || ('Code ' + d.resetReason);

          box.innerHTML =
            '<h3>Dual-Core CPU &amp; Loop Timing</h3>' +
            '<div class="spark-box"><div class="spark-hdr"><span>Core 0 (Wi-Fi/TCP): <b style="color:#4dd0e1">' + d.cpu0 + '%</b></span>' +
            '<span>Core 1 (UI/Loop): <b style="color:#69f0ae">' + d.cpu1 + '%</b></span></div>' +
            makeSpark(hist.cpu0, 0, cpuMax, '#4dd0e1', hist.cpu1, '#69f0ae') + '</div>' +
            '<div class="info-row"><span class="info-k">Loop Speed</span><span class="info-v">' + d.loopHz + ' Hz (Max ' + d.maxLoopMs + ' ms)</span></div>' +
            '<div class="info-row"><span class="info-k">Screen &amp; PWM</span><span class="info-v">' + d.screenMode + '</span></div>' +
            '<div class="info-row"><span class="info-k">Last Touch (X,Y,Z)</span><span class="info-v">' + d.lastTouch + ' (' + d.taps + ' taps)</span></div>' +

            '<h3>Memory (Heap RAM)</h3>' +
            '<div class="info-row"><span class="info-k">Heap Used</span><span class="info-v">' + fmtBytes(d.heapUsed) + ' / ' + fmtBytes(d.heapTotal) + ' (' + usedPct + '%)</span></div>' +
            '<div class="mem-bar-bg"><div class="mem-bar-fill" style="width:' + usedPct + '%;background:' + barCol + ';"></div></div>' +
            '<div class="spark-box"><div class="spark-hdr"><span>Free Heap Trend</span><b style="color:#4dd0e1">' + fmtBytes(d.heapFree) + '</b></div>' +
            makeSpark(hist.heap, heapMin, heapMax, '#4dd0e1') + '</div>' +
            '<div class="info-row"><span class="info-k">Largest Free Block</span><span class="info-v">' + fmtBytes(d.heapMaxAlloc) + '</span></div>' +
            '<div class="info-row"><span class="info-k">Min Free Ever</span><span class="info-v">' + fmtBytes(d.heapMinFree) + '</span></div>' +

            '<h3>Silicon, Flash &amp; Partitions</h3>' +
            '<div class="info-row"><span class="info-k">Chip &amp; Features</span><span class="info-v">' + d.chipModel + ' [' + d.features + ']</span></div>' +
            '<div class="info-row"><span class="info-k">CPU / XTAL</span><span class="info-v">' + d.cpuMhz + ' MHz / ' + d.xtalMhz + ' MHz</span></div>' +
            '<div class="info-row"><span class="info-k">Chip Temp</span><span class="info-v">' + d.chipTemp + ' &deg;C</span></div>' +
            '<div class="info-row"><span class="info-k">Firmware / SDK</span><span class="info-v">v' + d.fw + ' (' + d.sdk + ')</span></div>' +
            '<div class="info-row"><span class="info-k">Active OTA Slot</span><span class="info-v">' + d.otaPart + '</span></div>' +
            '<div class="info-row"><span class="info-k">Flash Chip</span><span class="info-v">' + fmtBytes(d.flashSize) + ' @ ' + d.flashMhz + ' MHz (' + d.flashMode + ')</span></div>' +
            '<div class="info-row"><span class="info-k">Sketch / Free OTA</span><span class="info-v">' + fmtBytes(d.sketchSize) + ' / ' + fmtBytes(d.freeSketch) + '</span></div>' +
            '<div class="info-row"><span class="info-k">NVS Free / Uptime</span><span class="info-v">' + d.nvsFree + ' entries / ' + d.uptime + '</span></div>' +
            '<div class="info-row"><span class="info-k">Last Reset</span><span class="info-v">' + rstTxt + '</span></div>' +

            '<h3>NVS Flash Storage (' + (d.nvsEntries ? d.nvsEntries.length : 0) + ' Keys)</h3>' +
            buildCategorizedNvsHtml(d.nvsEntries || []) +

            '<h3>Network &amp; Weather Sync</h3>' +
            '<div class="spark-box"><div class="spark-hdr"><span>Wi-Fi Signal (' + d.ssid + ')</span><b style="color:#ffd54f">' + d.rssi + ' dBm (Ch ' + d.channel + ')</b></div>' +
            makeSpark(hist.rssi, rssiMin, rssiMax, '#ffd54f') + '</div>' +
            '<div class="info-row"><span class="info-k">Hostname / IP</span><span class="info-v">' + d.hostname + ' (' + d.ip + ')</span></div>' +
            '<div class="info-row"><span class="info-k">Gateway / DNS</span><span class="info-v">' + d.gateway + ' / ' + d.dns + '</span></div>' +
            '<div class="info-row"><span class="info-k">MAC Address</span><span class="info-v">' + d.mac + '</span></div>' +
            '<div class="info-row"><span class="info-k">Time Sync</span><span class="info-v">' + d.timeSync + '</span></div>' +
            '<div class="info-row"><span class="info-k">Resort Coords</span><span class="info-v">' + d.coords + ' (' + d.destTz + ')</span></div>' +
            '<div class="info-row"><span class="info-k">Weather / Marine</span><span class="info-v">' + d.wxAge + ' / ' + (d.marine ? 'Active' : 'Off') + '</span></div>';
        })
        .catch(function() {
          if (!silent) {
            box.innerHTML = '<div style="color:#ff8a80;text-align:center;padding:12px;">Failed to fetch device info.</div>';
          }
        });
    }
    function syncAutoRefresh() {
      if (autoRefreshTimer) {
        clearInterval(autoRefreshTimer);
        autoRefreshTimer = null;
      }
      if (document.getElementById('autoRefreshChk').checked && document.getElementById('infoTab').classList.contains('active')) {
        autoRefreshTimer = setInterval(function() { loadSysInfo(true); }, 5000);
      }
    }

    document.querySelectorAll('.tab-btn').forEach(function(btn) {
      btn.addEventListener('click', function() {
        document.querySelectorAll('.tab-btn').forEach(function(b) { b.classList.remove('active'); });
        document.querySelectorAll('.tab-panel').forEach(function(p) { p.classList.remove('active'); });
        btn.classList.add('active');
        const target = btn.getAttribute('data-tab');
        document.getElementById(target).classList.add('active');
        if (target === 'infoTab') {
          loadSysInfo(false);
        } else if (target === 'screenTab') {
          loadScreenShot();
        }
        syncAutoRefresh();
        syncScreenRefresh();
      });
    });

    document.getElementById('refreshScreenBtn').addEventListener('click', loadScreenShot);
    document.getElementById('autoScreenChk').addEventListener('change', function() {
      if (this.checked) loadScreenShot();
      syncScreenRefresh();
    });

    document.getElementById('refreshInfoBtn').addEventListener('click', function() { loadSysInfo(false); });
    document.getElementById('autoRefreshChk').addEventListener('change', function() {
      if (this.checked) loadSysInfo(true);
      syncAutoRefresh();
    });

    document.getElementById('checkGhBtn').addEventListener('click', function() {
      const ghStatus = document.getElementById('ghStatus');
      const installBtn = document.getElementById('installGhBtn');
      ghStatus.style.color = '#aaa'; ghStatus.textContent = 'Checking GitHub...'; installBtn.style.display = 'none';
      fetch('/checkota')
        .then(function(r) { if (!r.ok) throw new Error('HTTP ' + r.status); return r.json(); })
        .then(function(data) {
          if (data.version && data.version > CURRENT_VER) {
            cloudBinUrl = data.url; ghStatus.style.color = '#69f0ae';
            ghStatus.textContent = 'New version available: v' + data.version;
            installBtn.textContent = 'Install v' + data.version + ' Now'; installBtn.style.display = 'block';
          } else {
            ghStatus.style.color = '#4dd0e1';
            ghStatus.textContent = 'You are on the latest version (v' + CURRENT_VER + ').';
          }
        })
        .catch(function(err) { ghStatus.style.color = '#ff8a80'; ghStatus.textContent = 'Could not reach GitHub (' + err.message + ')'; });
    });

    document.getElementById('installGhBtn').addEventListener('click', function() {
      if (!cloudBinUrl) return;
      const ghStatus = document.getElementById('ghStatus'); this.disabled = true;
      ghStatus.style.color = '#ffd54f'; ghStatus.textContent = 'Starting cloud update on device...';
      fetch('/cloudota?url=' + encodeURIComponent(cloudBinUrl), { method: 'POST' })
        .then(function() { ghStatus.textContent = 'Downloading & flashing on screen... Reloading in 15s.'; setTimeout(function() { location.reload(); }, 15000); })
        .catch(function() { ghStatus.textContent = 'Update triggered! Reloading in 15s...'; setTimeout(function() { location.reload(); }, 15000); });
    });

    function triggerAction(url, pendingMsg) {
      const st = document.getElementById('testStatus');
      st.textContent = pendingMsg;
      fetch(url, { method: 'POST' })
        .then(function(r) { return r.text(); })
        .then(function(txt) { st.textContent = txt; })
        .catch(function() { st.textContent = 'Triggered!'; });
    }

    document.getElementById('testBdayBtn').addEventListener('click', function() { triggerAction('/testbday', 'Showing birthday preview on screen...'); });
    document.getElementById('testSsaverBtn').addEventListener('click', function() { triggerAction('/testssaver', 'Starting hermit crab screensaver...'); });
    document.getElementById('openIssBtn').addEventListener('click', function() { triggerAction('/openiss', 'Opening ISS Tracker on screen...'); });
    document.getElementById('openPlanetsBtn').addEventListener('click', function() { triggerAction('/openplanets', 'Opening Planets & Moon on screen...'); });

    const fwInput = document.getElementById('fwFile'), statusEl = document.getElementById('otaStatus'), progWrap = document.getElementById('progWrap'), progBar = document.getElementById('progBar');
    document.getElementById('otaForm').addEventListener('submit', function(e) {
      e.preventDefault();
      if (!fwInput.files || fwInput.files.length === 0) { statusEl.textContent = 'Please select an update file (.bin) first.'; return; }
      const file = fwInput.files.item(0), formData = new FormData(); formData.append('update', file);
      progWrap.style.display = 'block'; progBar.style.width = '0%'; statusEl.textContent = 'Uploading update...'; document.getElementById('uploadBtn').disabled = true;
      const xhr = new XMLHttpRequest(); xhr.open('POST', '/update?size=' + file.size, true);
      xhr.upload.onprogress = function(ev) { if (ev.lengthComputable) { const pct = Math.round((ev.loaded / ev.total) * 100); progBar.style.width = pct + '%'; statusEl.textContent = 'Uploading: ' + pct + '%'; } };
      xhr.onload = function() { if (xhr.status === 200) { progBar.style.width = '100%'; statusEl.textContent = 'Complete! Restarting device...'; setTimeout(function() { location.reload(); }, 6000); } else { statusEl.textContent = 'Update failed (' + xhr.status + ')'; document.getElementById('uploadBtn').disabled = false; } };
      xhr.onerror = function() { statusEl.textContent = 'Upload complete or connection reset. Reloading...'; setTimeout(function() { location.reload(); }, 6000); };
      xhr.send(formData);
    });

    loadSysInfo(true);
  </script>
</body>
</html>
)rawliteral";
