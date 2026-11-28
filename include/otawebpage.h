    String html = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>Holiday Countdown</title>
  <style>
    body { font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, sans-serif; background: #111; color: #eee; margin: 0; padding: 16px; }
    .tabs { display: flex; max-width: 420px; margin: 0 auto 16px auto; background: #1c1c1e; padding: 4px; border-radius: 10px; border: 1px solid #2c2c2e; }
    .tab-btn { flex: 1; margin: 0; padding: 10px; background: transparent; color: #aaa; border: none; border-radius: 8px; font-size: 15px; font-weight: 600; cursor: pointer; }
    .tab-btn.active { background: #00acc1; color: #fff; }
    .tab-btn:hover:not(.active) { background: #2c2c2e; color: #fff; }
    .tab-panel { display: none; }
    .tab-panel.active { display: block; }
    .card { background: #1c1c1e; max-width: 420px; margin: 0 auto 18px auto; padding: 20px; border-radius: 12px; box-shadow: 0 4px 12px rgba(0,0,0,0.5); }
    h2 { color: #4dd0e1; margin: 0 0 14px 0; font-size: 20px; }
    h3 { color: #4dd0e1; margin: 16px 0 8px 0; font-size: 14px; text-transform: uppercase; letter-spacing: 0.5px; }
    label.field { display: block; text-align: left; font-size: 13px; color: #aaa; margin: 12px 0 4px 0; }
    input[type=text], input[type=date], input[type=time] {
      width: 100%; box-sizing: border-box; padding: 10px; border-radius: 8px;
      border: 1px solid #333; background: #2c2c2e; color: #fff; font-size: 16px;
    }
    .grid { display: grid; grid-template-columns: 1fr 1fr; gap: 10px; margin-top: 16px; text-align: left; }
    .chk { background: #2c2c2e; padding: 10px 12px; border-radius: 8px; display: flex; align-items: center; gap: 8px; font-size: 14px; cursor: pointer; }
    input[type=checkbox] { width: 18px; height: 18px; accent-color: #00acc1; }
    button { width: 100%; margin-top: 18px; background: #00acc1; color: #fff; border: none; padding: 12px; font-size: 16px; font-weight: bold; border-radius: 8px; cursor: pointer; }
    button:hover { background: #00838f; }
    .test-btn { background: #6a1b9a; margin-top: 10px; }
    .test-btn:hover { background: #4a148c; }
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
    #otaStatus, #bdayStatus, #ssaverStatus, #noteStatus { font-size: 13px; color: #aaa; margin-top: 8px; text-align: center; }
    .info-row { display: flex; justify-content: space-between; padding: 8px 0; border-bottom: 1px solid #2c2c2e; font-size: 14px; }
    .info-row:last-child { border-bottom: none; }
    .info-k { color: #aaa; }
    .info-v { color: #fff; font-weight: 600; font-family: ui-monospace, SFMono-Regular, Menlo, monospace; text-align: right; }
    .mem-bar-bg { width: 100%; height: 10px; background: #2c2c2e; border-radius: 5px; overflow: hidden; margin: 6px 0 12px 0; }
    .mem-bar-fill { height: 100%; background: #00acc1; width: 0%; transition: width 0.3s; }
    .info-actions { display: flex; gap: 10px; margin-top: 16px; align-items: stretch; }
    .info-actions button { margin-top: 0; flex: 1; }
    .info-actions .chk { flex: 1; justify-content: center; }
  </style>
</head>
<body>
  <div class="tabs">
    <button type="button" class="tab-btn active" data-tab="settingsTab">Settings</button>
    <button type="button" class="tab-btn" data-tab="infoTab">Device Info</button>
  </div>

  <div id="settingsTab" class="tab-panel active">
    <div class="card">
      <h2>Holiday Settings</h2>
      <form method="POST" action="/save">
        <label class="field">Destination</label>
        <input type="text" name="where" maxlength="20" value=")rawliteral" + String(gWhere) + R"rawliteral(" required>

        <label class="field">Departure Date</label>
        <input type="date" name="date" value=")rawliteral" + String(dateBuf.data()) + R"rawliteral(" required>

        <label class="field">Departure Time (UK)</label>
        <input type="time" name="time" value=")rawliteral" + String(timeBuf.data()) + R"rawliteral(" required>

        <label class="field">Birthday (Day &amp; Month)</label>
        <input type="date" name="bday" value=")rawliteral" + String(bdayBuf.data()) + R"rawliteral(">

        <div class="grid">
          <label class="chk"><input type="checkbox" name="ssaver" value="1" )rawliteral" + String(gScreensaverEnabled ? "checked" : "") + R"rawliteral(>Screensaver</label>
          <label class="chk"><input type="checkbox" name="dim" value="1" )rawliteral" + String(gDimmerEnabled ? "checked" : "") + R"rawliteral(>Auto-Dim</label>
          <label class="chk"><input type="checkbox" name="wxen" value="1" )rawliteral" + String(gWeatherEnabled ? "checked" : "") + R"rawliteral(>Weather</label>
          <label class="chk"><input type="checkbox" name="isl1h" value="1" )rawliteral" + String(gIslandPlusOne ? "checked" : "") + R"rawliteral(>Resort Time +1h</label>
          <label class="chk"><input type="checkbox" name="bdayen" value="1" )rawliteral" + String(gBirthdayEnabled ? "checked" : "") + R"rawliteral(>Birthday</label>
          <label class="chk"><input type="checkbox" name="rainpct" value="1" )rawliteral" + String(gRainAsPercent ? "checked" : "") + R"rawliteral(>Rain Chance (%)</label>
        </div>

        <button type="submit">Save &amp; Restart</button>
      </form>
      <button type="button" class="test-btn" id="testBdayBtn">Preview Birthday Screen</button>
      <div id="bdayStatus"></div>
      <button type="button" class="test-btn" id="testSsaverBtn" style="background:#00695c;">Preview Screensaver</button>
      <div id="ssaverStatus"></div>
    </div>
    <div class="card">
      <h2>Send Note to Display</h2>
      <p style="font-size:13px;color:#aaa;margin:0 0 10px 0">Pop up a message on the screen right now:</p>
      <input type="text" id="noteText" maxlength="90" placeholder="e.g. Don't forget passports!">
      <button type="button" id="sendNoteBtn" style="margin-top:12px;">Send to Screen</button>
      <div id="noteStatus"></div>
    </div>

    <div class="card">
      <h2>Software Update</h2>
      <p style="font-size:13px;color:#aaa;margin:0 0 6px 0">Device: <b>)rawliteral" + String(otaHostname) + R"rawliteral(.local</b></p>
      <p style="font-size:13px;color:#4dd0e1;margin:0 0 14px 0">Installed: <b>v)rawliteral" + String(FW_VERSION) + R"rawliteral(</b></p>

      <button type="button" id="checkGhBtn" style="margin-top:0;background:#00695c;">Check GitHub for Update</button>
      <div id="ghStatus" style="font-size:13px;color:#aaa;margin-top:8px;text-align:center;"></div>
      <button type="button" id="installGhBtn" style="display:none;background:#2e7d32;margin-top:10px;">Install Cloud Update</button>

      <hr style="border:0;border-top:1px solid #333;margin:18px 0;">

      <form id="otaForm">
        <label class="field" style="margin-top:0">Or upload manual .bin file:</label>
        <input type="file" id="fwFile" name="update" accept=".bin">
        <button type="submit" class="ota-btn" id="uploadBtn">Install Local File</button>
      </form>
      <div id="progWrap"><div id="progBar"></div></div>
      <div id="otaStatus"></div>
    </div>
  </div>

  <div id="infoTab" class="tab-panel">
    <div class="card">
      <h2>Device Info</h2>
      <div id="infoContent" style="font-size:14px;color:#aaa;">Tap to load diagnostics...</div>
      <div class="info-actions">
        <button type="button" id="refreshInfoBtn" style="background:#37474f;">Refresh</button>
        <label class="chk"><input type="checkbox" id="autoRefreshChk">Auto (5s)</label>
      </div>
    </div>
  </div>
  <script>
    const CURRENT_VER = ")rawliteral" + String(FW_VERSION) + R"rawliteral(";
    let cloudBinUrl = "";
    let autoRefreshTimer = null;

    function fmtBytes(b) {
      if (!b || b <= 0) return "0 B";
      if (b >= 1048576) return (b / 1048576).toFixed(2) + " MB";
      return (b / 1024).toFixed(1) + " KB";
    }

    function loadSysInfo(silent) {
      const box = document.getElementById('infoContent');
      if (!silent) {
        box.innerHTML = '<div style="text-align:center;padding:16px;color:#aaa;">Loading ESP32 diagnostics...</div>';
      }
      fetch('/sysinfo')
        .then(function(r) { return r.json(); })
        .then(function(d) {
          const usedPct = d.heapTotal > 0 ? Math.round((d.heapUsed / d.heapTotal) * 100) : 0;
          const barCol = usedPct > 85 ? '#ff5252' : (usedPct > 70 ? '#ffd54f' : '#00acc1');
          const resetReasons = [
            'Unknown', 'Power On', 'External Pin', 'Software Reset',
            'Panic / Exception', 'Interrupt WDT', 'Task WDT', 'Other WDT',
            'Deep Sleep', 'Brownout', 'SDIO'
          ];
          const rstTxt = resetReasons[d.resetReason] || ('Code ' + d.resetReason);

          box.innerHTML =
            '<h3>App &amp; Weather Sync</h3>' +
            '<div class="info-row"><span class="info-k">Screen State</span><span class="info-v">' + d.screenMode + '</span></div>' +
            '<div class="info-row"><span class="info-k">Time Sync</span><span class="info-v">' + d.timeSync + '</span></div>' +
            '<div class="info-row"><span class="info-k">Coordinates</span><span class="info-v">' + d.coords + '</span></div>' +
            '<div class="info-row"><span class="info-k">Resort Offset</span><span class="info-v">' + d.destTz + '</span></div>' +
            '<div class="info-row"><span class="info-k">Weather Sync</span><span class="info-v">' + d.wxAge + '</span></div>' +
            '<div class="info-row"><span class="info-k">Marine Feed</span><span class="info-v">' + (d.marine ? 'Active' : 'Unavailable') + '</span></div>' +

            '<h3>Memory (Heap RAM)</h3>' +
            '<div class="info-row"><span class="info-k">Heap Used</span><span class="info-v">' + fmtBytes(d.heapUsed) + ' / ' + fmtBytes(d.heapTotal) + ' (' + usedPct + '%)</span></div>' +
            '<div class="mem-bar-bg"><div class="mem-bar-fill" style="width:' + usedPct + '%;background:' + barCol + ';"></div></div>' +
            '<div class="info-row"><span class="info-k">Free Heap</span><span class="info-v">' + fmtBytes(d.heapFree) + '</span></div>' +
            '<div class="info-row"><span class="info-k">Largest Free Block</span><span class="info-v">' + fmtBytes(d.heapMaxAlloc) + '</span></div>' +
            '<div class="info-row"><span class="info-k">Min Free Ever</span><span class="info-v">' + fmtBytes(d.heapMinFree) + '</span></div>' +
            (d.psramSize > 0 ? '<div class="info-row"><span class="info-k">PSRAM Free</span><span class="info-v">' + fmtBytes(d.freePsram) + ' / ' + fmtBytes(d.psramSize) + '</span></div>' : '') +

            '<h3>Hardware &amp; Flash</h3>' +
            '<div class="info-row"><span class="info-k">Firmware</span><span class="info-v">v' + d.fw + '</span></div>' +
            '<div class="info-row"><span class="info-k">ESP-IDF SDK</span><span class="info-v">' + d.sdk + '</span></div>' +
            '<div class="info-row"><span class="info-k">Uptime</span><span class="info-v">' + d.uptime + '</span></div>' +
            '<div class="info-row"><span class="info-k">Chip</span><span class="info-v">' + d.chipModel + '</span></div>' +
            '<div class="info-row"><span class="info-k">CPU Clock</span><span class="info-v">' + d.cpuMhz + ' MHz</span></div>' +
            '<div class="info-row"><span class="info-k">Chip Temp</span><span class="info-v">' + d.chipTemp + ' &deg;C</span></div>' +
            '<div class="info-row"><span class="info-k">Flash Size</span><span class="info-v">' + fmtBytes(d.flashSize) + ' @ ' + d.flashMhz + ' MHz</span></div>' +
            '<div class="info-row"><span class="info-k">Sketch / Free OTA</span><span class="info-v">' + fmtBytes(d.sketchSize) + ' / ' + fmtBytes(d.freeSketch) + '</span></div>' +
            '<div class="info-row"><span class="info-k">NVS Free Entries</span><span class="info-v">' + d.nvsFree + '</span></div>' +
            '<div class="info-row"><span class="info-k">Last Reset</span><span class="info-v">' + rstTxt + '</span></div>' +

            '<h3>Network</h3>' +
            '<div class="info-row"><span class="info-k">Hostname</span><span class="info-v">' + d.hostname + '</span></div>' +
            '<div class="info-row"><span class="info-k">Wi-Fi SSID</span><span class="info-v">' + d.ssid + '</span></div>' +
            '<div class="info-row"><span class="info-k">Signal (RSSI)</span><span class="info-v">' + d.rssi + ' dBm (Ch ' + d.channel + ')</span></div>' +
            '<div class="info-row"><span class="info-k">IP Address</span><span class="info-v">' + d.ip + '</span></div>' +
            '<div class="info-row"><span class="info-k">Subnet Mask</span><span class="info-v">' + d.subnet + '</span></div>' +
            '<div class="info-row"><span class="info-k">Gateway</span><span class="info-v">' + d.gateway + '</span></div>' +
            '<div class="info-row"><span class="info-k">DNS Server</span><span class="info-v">' + d.dns + '</span></div>' +
            '<div class="info-row"><span class="info-k">MAC Address</span><span class="info-v">' + d.mac + '</span></div>';
        })
        .catch(function() {
          if (!silent) {
            box.innerHTML = '<div style="color:#ff8a80;text-align:center;padding:12px;">Failed to fetch device info.</div>';
          }
        });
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
        } else if (autoRefreshTimer) {
          clearInterval(autoRefreshTimer);
          autoRefreshTimer = null;
          document.getElementById('autoRefreshChk').checked = false;
        }
      });
    });

    document.getElementById('refreshInfoBtn').addEventListener('click', function() {
      loadSysInfo(false);
    });

    document.getElementById('autoRefreshChk').addEventListener('change', function() {
      if (this.checked) {
        loadSysInfo(true);
        autoRefreshTimer = setInterval(function() { loadSysInfo(true); }, 5000);
      } else if (autoRefreshTimer) {
        clearInterval(autoRefreshTimer);
        autoRefreshTimer = null;
      }
    });

    document.getElementById('sendNoteBtn').addEventListener('click', function() {
      const inp = document.getElementById('noteText');
      const nStatus = document.getElementById('noteStatus');
      const msg = inp.value.trim();
      if (!msg) {
        nStatus.style.color = '#ff8a80';
        nStatus.textContent = 'Type a short message first.';
        return;
      }
      nStatus.style.color = '#aaa';
      nStatus.textContent = 'Sending to display...';
      fetch('/sendnote?msg=' + encodeURIComponent(msg), { method: 'POST' })
        .then(function(r) { return r.text(); })
        .then(function(txt) {
          nStatus.style.color = '#69f0ae';
          nStatus.textContent = txt;
          inp.value = '';
        })
        .catch(function() {
          nStatus.style.color = '#ff8a80';
          nStatus.textContent = 'Could not send note.';
        });
    });

    document.getElementById('checkGhBtn').addEventListener('click', function() {
      const ghStatus = document.getElementById('ghStatus');
      const installBtn = document.getElementById('installGhBtn');
      ghStatus.style.color = '#aaa';
      ghStatus.textContent = 'Checking GitHub...';
      installBtn.style.display = 'none';

      fetch('/checkota')
        .then(function(r) {
          if (!r.ok) throw new Error('HTTP ' + r.status);
          return r.json();
        })
        .then(function(data) {
          if (data.version && data.version > CURRENT_VER) {
            cloudBinUrl = data.url;
            ghStatus.style.color = '#69f0ae';
            ghStatus.textContent = 'New version available: v' + data.version;
            installBtn.textContent = 'Install v' + data.version + ' Now';
            installBtn.style.display = 'block';
          } else {
            ghStatus.style.color = '#4dd0e1';
            ghStatus.textContent = 'You are on the latest version (v' + CURRENT_VER + ').';
          }
        })
        .catch(function(err) {
          ghStatus.style.color = '#ff8a80';
          ghStatus.textContent = 'Could not reach GitHub (' + err.message + ')';
        });
    });
    document.getElementById('installGhBtn').addEventListener('click', function() {
      if (!cloudBinUrl) return;
      const ghStatus = document.getElementById('ghStatus');
      this.disabled = true;
      ghStatus.style.color = '#ffd54f';
      ghStatus.textContent = 'Starting cloud update on device...';

      fetch('/cloudota?url=' + encodeURIComponent(cloudBinUrl), { method: 'POST' })
        .then(function() {
          ghStatus.textContent = 'Downloading & flashing on screen... Reloading in 15s.';
          setTimeout(function() { location.reload(); }, 15000);
        })
        .catch(function() {
          ghStatus.textContent = 'Update triggered! Reloading in 15s...';
          setTimeout(function() { location.reload(); }, 15000);
        });
    });

    document.getElementById('testBdayBtn').addEventListener('click', function() {
      const bStatus = document.getElementById('bdayStatus');
      bStatus.textContent = 'Showing birthday preview on screen...';
      fetch('/testbday', { method: 'POST' })
        .then(function(r) { return r.text(); })
        .then(function(txt) { bStatus.textContent = txt; })
        .catch(function() { bStatus.textContent = 'Triggered!'; });
    });

    document.getElementById('testSsaverBtn').addEventListener('click', function() {
      const sStatus = document.getElementById('ssaverStatus');
      sStatus.textContent = 'Starting hermit crab screensaver...';
      fetch('/testssaver', { method: 'POST' })
        .then(function(r) { return r.text(); })
        .then(function(txt) { sStatus.textContent = txt; })
        .catch(function() { sStatus.textContent = 'Triggered!'; });
    });

    const fwInput = document.getElementById('fwFile');
    const statusEl = document.getElementById('otaStatus');
    const progWrap = document.getElementById('progWrap');
    const progBar = document.getElementById('progBar');

    document.getElementById('otaForm').addEventListener('submit', function(e) {
      e.preventDefault();
      if (!fwInput.files || fwInput.files.length === 0) {
        statusEl.textContent = 'Please select an update file (.bin) first.';
        return;
      }
      const file = fwInput.files.item(0);
      const formData = new FormData();
      formData.append('update', file);

      progWrap.style.display = 'block';
      progBar.style.width = '0%';
      statusEl.textContent = 'Uploading update...';
      document.getElementById('uploadBtn').disabled = true;

      const xhr = new XMLHttpRequest();
      xhr.open('POST', '/update?size=' + file.size, true);
      xhr.upload.onprogress = function(ev) {
        if (ev.lengthComputable) {
          const pct = Math.round((ev.loaded / ev.total) * 100);
          progBar.style.width = pct + '%';
          statusEl.textContent = 'Uploading: ' + pct + '%';
        }
      };
      xhr.onload = function() {
        if (xhr.status === 200) {
          progBar.style.width = '100%';
          statusEl.textContent = 'Update complete! Restarting device...';
          setTimeout(function() { location.reload(); }, 6000);
        } else {
          statusEl.textContent = 'Update failed (' + xhr.status + ')';
          document.getElementById('uploadBtn').disabled = false;
        }
      };
      xhr.onerror = function() {
        statusEl.textContent = 'Upload complete or connection reset. Reloading...';
        setTimeout(function() { location.reload(); }, 6000);
      };
      xhr.send(formData);
    });
  </script>
</body>
</html>
)rawliteral";
