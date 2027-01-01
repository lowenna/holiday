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
    .tabs { display: flex; max-width: 820px; margin: 0 auto 14px auto; background: #1c1c1e; padding: 4px; border-radius: 10px; border: 1px solid #2c2c2e; }
    .tab-btn { flex: 1; margin: 0; padding: 10px 6px; background: transparent; color: #aaa; border: none; border-radius: 8px; font-size: 14px; font-weight: 600; cursor: pointer; }
    .tab-btn.active { background: #00acc1; color: #fff; }
    .tab-btn:hover:not(.active) { background: #2c2c2e; color: #fff; }
    .tab-panel { display: none; }
    .tab-panel.active { display: block; }
    .card { background: #1c1c1e; max-width: 820px; margin: 0 auto 12px auto; padding: 16px 18px; border-radius: 12px; box-shadow: 0 4px 12px rgba(0,0,0,0.45); border: 1px solid #28282b; }
    .save-card { padding: 12px 18px; }
    h2 { color: #4dd0e1; margin: 0 0 10px 0; font-size: 15px; text-transform: uppercase; letter-spacing: 0.7px; }
    h3 { color: #4dd0e1; margin: 18px 0 8px 0; font-size: 13px; text-transform: uppercase; letter-spacing: 0.6px; }
    label.field { display: block; text-align: left; font-size: 12px; color: #aaa; margin: 10px 0 4px 0; }
    .row-2 { display: grid; grid-template-columns: 1fr 1fr; gap: 10px; margin-top: 10px; }
    .row-2 .field { margin-top: 0; }
    input[type=text], input[type=url], input[type=date], input[type=time] {
      width: 100%; box-sizing: border-box; padding: 9px 10px; border-radius: 8px;
      border: 1px solid #333; background: #2c2c2e; color: #fff; font-size: 15px;
    }
    .dd-wrap { position: relative; width: 100%; }
    .dd-btn {
      width: 100%; margin: 0; padding: 10px 12px; border-radius: 8px;
      border: 1px solid #333; background: #2c2c2e; color: #fff; font-size: 15px; font-weight: 500;
      display: flex; align-items: center; justify-content: space-between; text-align: left; cursor: pointer;
    }
    .dd-btn:hover { background: #363639; }
    .dd-btn-txt { white-space: nowrap; overflow: hidden; text-overflow: ellipsis; padding-right: 8px; }
    .dd-chev { color: #4dd0e1; font-size: 12px; flex-shrink: 0; transition: transform 0.15s; }
    .dd-wrap.open .dd-chev { transform: rotate(180deg); }
    .dd-wrap.open .dd-btn { border-color: #00acc1; }
    .dd-menu {
      display: none; position: absolute; top: calc(100% + 4px); left: 0; right: 0; z-index: 50;
      background: #2c2c2e; border: 1px solid #444; border-radius: 8px;
      box-shadow: 0 8px 20px rgba(0,0,0,0.65); overflow: hidden;
    }
    .dd-wrap.open .dd-menu { display: block; }
    .dd-item {
      padding: 11px 12px; font-size: 15px; color: #eee; cursor: pointer;
      display: flex; align-items: center; justify-content: space-between;
      border-bottom: 1px solid #38383c; white-space: nowrap; overflow: hidden; text-overflow: ellipsis;
    }
    .dd-item:last-child { border-bottom: none; }
    .dd-item:hover, .dd-item:active { background: #3a3a3e; }
    .dd-item.selected { color: #4dd0e1; font-weight: 600; }
    .dd-check { color: #4dd0e1; font-weight: bold; margin-left: 8px; flex-shrink: 0; }
    .chk { background: #2c2c2e; padding: 9px 10px; border-radius: 8px; display: flex; align-items: center; gap: 8px; font-size: 13px; cursor: pointer; }
    input[type=checkbox] { width: 17px; height: 17px; accent-color: #00acc1; flex-shrink: 0; }
    button { width: 100%; margin-top: 14px; background: #00acc1; color: #fff; border: none; padding: 11px; font-size: 15px; font-weight: bold; border-radius: 8px; cursor: pointer; }
    button:hover { background: #00838f; }
    .save-btn { margin-top: 0; background: #00acc1; font-size: 16px; padding: 12px; }
    .danger-btn { margin-top: 10px; background: #c62828; font-size: 13px; padding: 10px; }
    .danger-btn:hover { background: #b71c1c; }
    .mini-reset { width: auto; margin: 0; padding: 4px 10px; font-size: 11px; background: #c62828; border-radius: 6px; }
    .mini-reset:hover { background: #b71c1c; }
    .ota-btn { background: #37474f; }
    .ota-btn:hover { background: #455a64; }
    input[type=file] {
      display: block; width: 100%; box-sizing: border-box; padding: 10px; margin: 8px 0;
      background: #2c2c2e; border: 1px solid #444; border-radius: 8px; color: #eee; font-size: 14px;
    }
    input[type=file]::file-selector-button {
      background: #00acc1; color: #fff; border: none; padding: 7px 12px; margin-right: 10px;
      border-radius: 6px; font-size: 14px; font-weight: bold;
    }
    .custom-bg-box { display: none; background: #141416; border: 1px solid #2c2c2e; border-radius: 8px; padding: 10px; margin-top: 8px; }
    .url-row { display: flex; gap: 6px; margin-top: 6px; }
    .url-row input { flex: 1; font-size: 13px; padding: 8px; }
    .url-row button { width: auto; margin: 0; padding: 8px 12px; font-size: 13px; background: #37474f; }
    .preview-wrap {
      position: relative; width: 320px; height: 240px; margin: 10px auto 4px auto;
      border-radius: 8px; overflow: hidden; border: 1px solid #3a3a3e;
      background: #141416;
      user-select: none;
    }
    #bgPreviewCanvas { width: 320px; height: 240px; display: block; }

    .hud-top {
      position: absolute; top: 0; left: 0; right: 0; height: 24px; box-sizing: border-box;
      background: rgba(0, 0, 16, 0.66); border-bottom: 1px solid rgba(0, 139, 139, 0.75);
      display: flex; align-items: center; justify-content: space-between;
      padding: 0 6px 0 5px; font-size: 13px; font-weight: 600; color: #fff;
      text-shadow: 1px 1px 0 #000010;
    }
    .hud-top-left { display: flex; align-items: center; gap: 6px; }
    .hud-wifi { display: inline-flex; align-items: flex-end; gap: 1px; height: 13px; }
    .hud-wifi i { display: block; width: 3px; background: #00e676; border-radius: 0.5px; }
    .hud-where {
      position: absolute; top: 32px; left: 0; right: 0; text-align: center;
      font-family: "Noto Sans", "Segoe UI", Roboto, -apple-system, sans-serif;
      font-size: 31px; font-weight: 800; color: #fff; letter-spacing: -0.4px; line-height: 1.1;
      text-shadow: 2px 2px 1px rgba(0, 0, 16, 0.85);
      white-space: nowrap; overflow: hidden; text-overflow: ellipsis; padding: 0 6px;
    }
    .hud-wx {
      position: absolute; top: 86px; left: 8px; right: 8px; height: 51px;
      display: grid; grid-template-columns: repeat(8, 38px); justify-content: space-between;
    }
    .hud-wx-slot {
      box-sizing: border-box; width: 38px; height: 51px;
      background: rgba(0, 0, 16, 0.56); border: 1px solid rgba(0, 139, 139, 0.85);
      border-radius: 5px; display: flex; flex-direction: column;
      align-items: center; padding: 2px 0 3px 0;
      font-family: ui-monospace, SFMono-Regular, Menlo, monospace; font-size: 10px; line-height: 1.1; color: #fff;
    }
    .hud-wx-slot .wx-hr { color: #00ffff; font-weight: 700; }
    .hud-wx-slot .wx-ic { height: 15px; display: flex; align-items: center; justify-content: center; }
    .hud-wx-slot .wx-tp { color: #fff; font-weight: 700; }
    .hud-wx-dots {
      position: absolute; top: 139px; left: 0; right: 0; height: 8px;
      display: flex; align-items: center; justify-content: center; gap: 6px;
    }
    .hud-wx-dots span {
      width: 5px; height: 5px; border-radius: 50%;
      background: rgba(0, 0, 16, 0.75); border: 1px solid #c0c0c0;
    }
    .hud-wx-dots span.act { background: #00ffff; border-color: #00ffff; }
    .hud-clock {
      position: absolute; top: 165px; left: 0; right: 0; text-align: center;
      font-family: "Noto Sans", "Segoe UI", Roboto, -apple-system, sans-serif;
      font-variant-numeric: tabular-nums; font-size: 42px; font-weight: 800; letter-spacing: -0.5px; line-height: 1;
      color: #06143a; text-shadow: 2px 2px 1px rgba(255,255,255,0.75);
    }
    .preview-meta { display: flex; justify-content: space-between; align-items: center; max-width: 320px; margin: 4px auto 0 auto; font-size: 11px; color: #aaa; }
    .preview-meta a { color: #4dd0e1; text-decoration: none; }
    #progWrap { display: none; margin-top: 14px; background: #2c2c2e; border-radius: 8px; overflow: hidden; height: 22px; }
    #progBar { width: 0%; height: 100%; background: #00acc1; transition: width 0.2s; }
    #otaStatus { font-size: 12px; color: #aaa; margin-top: 8px; text-align: center; min-height: 16px; }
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
    <button type="button" class="tab-btn" id="marketsTabBtn" data-tab="marketsTab" style="display:none;">Markets</button><button type="button" class="tab-btn" data-tab="screenTab">Screen</button>
    <button type="button" class="tab-btn" data-tab="updateTab">Update</button>
    <button type="button" class="tab-btn" data-tab="infoTab">Info</button>
  </div>

  <div id="settingsTab" class="tab-panel active">
    <form id="settingsForm" method="POST" action="/save">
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
            <label class="field">Departure Time (Local)</label>
            <input type="time" id="fTime" name="time" required>
          </div>
        </div>
<div style="display:grid;grid-template-columns:1fr 1fr;gap:12px;margin-top:10px;">
<div><label for="ret_date">Return Date (Destination)</label><input type="date" id="ret_date" name="ret_date"></div>
<div><label for="ret_time">Return Time (Destination Local)</label><input type="time" id="ret_time" name="ret_time"></div>
</div>
        <label class="chk" style="margin-top:10px;"><input type="checkbox" id="cIsl1h" name="isl1h" value="1">Resort uses +1 hour time (common in Maldives)</label>

        <label class="field" style="margin-top:14px;">Background Image</label>
        <input type="hidden" id="bgSelect" name="bg" value="builtin">
        <div class="dd-wrap" id="bgDropdown">
          <button type="button" class="dd-btn" id="bgDropdownBtn">
            <span class="dd-btn-txt" id="bgDropdownLabel">Maldives Beach (Built-in)</span>
            <span class="dd-chev">&#9662;</span>
          </button>
          <div class="dd-menu" id="bgDropdownMenu"></div>
        </div>

        <div id="customBgBox" class="custom-bg-box">
          <label class="field" style="margin-top:0">Choose Photo (iPhone / PC)</label>
          <input type="file" id="bgFileInput" accept="image/*">
          <label class="field" style="margin-top:4px;">Or Paste Image URL</label>
          <div class="url-row">
            <input type="url" id="bgUrlInput" placeholder="https://example.com">
            <button type="button" id="loadBgUrlBtn">Load</button>
          </div>
        </div>

        <label class="field" style="margin-top:12px;" id="previewSizeLabel">Screen Preview (320&times;240)</label>
        <div class="preview-wrap">
          <canvas id="bgPreviewCanvas" width="320" height="240"></canvas>
          <div class="hud-top">
            <div class="hud-top-left">
              <span class="hud-wifi" aria-hidden="true">
                <i style="height:3px"></i><i style="height:6px"></i><i style="height:9px"></i><i style="height:12px"></i>
              </span>
              <span>29&deg;C Sunny</span>
            </div>
            <svg width="16" height="16" viewBox="0 0 18 18" aria-hidden="true">
              <g fill="#ffffff" stroke="#424242" stroke-width="0.6">
                <rect x="7.8" y="0.6" width="2.4" height="3" rx="0.6"/>
                <rect x="7.8" y="14.4" width="2.4" height="3" rx="0.6"/>
                <rect x="0.6" y="7.8" width="3" height="2.4" rx="0.6"/>
                <rect x="14.4" y="7.8" width="3" height="2.4" rx="0.6"/>
                <rect x="7.8" y="0.6" width="2.4" height="3" rx="0.6" transform="rotate(45 9 9)"/>
                <rect x="7.8" y="0.6" width="2.4" height="3" rx="0.6" transform="rotate(135 9 9)"/>
                <rect x="7.8" y="0.6" width="2.4" height="3" rx="0.6" transform="rotate(225 9 9)"/>
                <rect x="7.8" y="0.6" width="2.4" height="3" rx="0.6" transform="rotate(315 9 9)"/>
              </g>
              <circle cx="9" cy="9" r="5.6" fill="#ffffff" stroke="#555" stroke-width="0.9"/>
              <circle cx="9" cy="9" r="2.3" fill="#0d1b2a" stroke="#7bef" stroke-width="0.7"/>
            </svg>
          </div>
          <div class="hud-where" id="hudWhereText">Horubadhoo</div>
          <div class="hud-wx" id="hudWxStrip"></div>
          <div class="hud-wx-dots">
            <span class="act"></span><span></span><span></span><span></span><span></span>
          </div>
          <div class="hud-clock">42.14:28:09</div>
        </div>

        <div class="preview-meta" style="flex-wrap:wrap;gap:6px;">
          <span id="bgSizeInfo">Built-in Maldives JPEG</span>
          <span id="dlLinksWrap" style="display:none;gap:10px;">
            <a id="dl320Link" href="#" download="preset_320x240.jpg">320&times;240 .jpg</a>
            <a id="dl800Link" href="#" download="preset_800x480.jpg">800&times;480 .jpg</a>
          </span>
        </div>
        <div style="display:flex;align-items:center;justify-content:space-between;margin-top:12px;background:#2c2c2e;padding:8px 10px;border-radius:8px;">
          <span style="font-size:13px;color:#eee;">Countdown Color</span>
          <div style="display:flex;align-items:center;gap:6px;">
            <button type="button" class="col-dot" data-col="#06143a" style="width:22px;height:22px;margin:0;padding:0;border-radius:50%;background:#06143a;border:2px solid #777;"></button>
            <button type="button" class="col-dot" data-col="#ffffff" style="width:22px;height:22px;margin:0;padding:0;border-radius:50%;background:#ffffff;border:2px solid #777;"></button>
            <button type="button" class="col-dot" data-col="#ffd54f" style="width:22px;height:22px;margin:0;padding:0;border-radius:50%;background:#ffd54f;border:2px solid #777;"></button>
            <button type="button" class="col-dot" data-col="#4dd0e1" style="width:22px;height:22px;margin:0;padding:0;border-radius:50%;background:#4dd0e1;border:2px solid #777;"></button>
            <input type="color" id="fClockCol" name="clkcol" value="#06143a" style="width:32px;height:26px;padding:0;border:none;background:none;cursor:pointer;">
          </div>
        </div>
      </div>

      <div class="card">
        <h2>You</h2>
        <label class="field" style="margin-top:0">Home City</label>
        <input type="text" id="fHomeWhere" name="homewhere" maxlength="20" required>
      </div>

      <div class="card save-card">
        <button type="submit" id="saveSettingsBtn" class="save-btn">Save Settings</button>
        <div id="saveStatus" style="font-size:12px;color:#aaa;margin-top:6px;text-align:center;"></div>
      </div>
    </form>
  </div>

  <div id="marketsTab" class="tab-panel">
    <div class="card">
      <h2>Markets &amp; FX (Waveshare)</h2>
      <label class="chk"><input type="checkbox" id="cShowFx" checked>Show GBP/USD Exchange Rate Badge</label>
      <label class="field">Stock Tickers (up to 6, US or UK .L)</label>
      <div id="tickerRows"></div>
      <div class="url-row" style="margin-top:10px;">
        <input type="text" id="newTickerInp" maxlength="14" placeholder="e.g. NVDA or BARC.L">
        <button type="button" id="addTickerBtn">+ Add</button>
      </div>
      <button type="button" id="saveMarketsBtn" class="save-btn" style="margin-top:14px;">Save Watchlist</button>
      <div id="marketsSaveStatus" style="font-size:12px;color:#aaa;margin-top:6px;text-align:center;"></div>
    </div>
  </div>

  <div id="screenTab" class="tab-panel">
    <div class="card">
      <div style="display:flex;justify-content:space-between;align-items:center;margin-bottom:10px;">
        <span id="screenStatus" style="font-size:12px;color:#aaa;">Ready</span>
      </div>
      <div style="background:#000;border:1px solid #333;border-radius:8px;overflow:hidden;width:100%;max-width:800px;aspect-ratio:800/480;margin:0 auto;" id="liveScreenBox">
        <img id="liveScreenImg" alt="ESP32 Screen" style="width:100%;height:100%;display:block;image-rendering:pixelated;">
      </div>
      <div class="info-actions">
        <button type="button" id="refreshScreenBtn" style="background:#00acc1;">Refresh</button>
        <label class="chk"><input type="checkbox" id="autoScreenChk" checked>Auto (5s)</label>
      </div>
      <div style="display:flex;gap:10px;margin-top:10px"><button type="button" onclick="fetch('/tap?x='+Math.round((DISP_W||800)/2)+'&y=12').then(()=>setTimeout(loadScreenShot,350))" style="flex:1;background:#21262d;color:#e6edf3;border:1px solid #30363d;padding:10px;border-radius:10px;font-weight:600;cursor:pointer">Top Menu</button><button type="button" onclick="fetch('/bottomdock').then(()=>setTimeout(loadScreenShot,350))" style="flex:1;background:#21262d;color:#e6edf3;border:1px solid #30363d;padding:10px;border-radius:10px;font-weight:600;cursor:pointer">Bottom Dock</button></div>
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
    const BG_REPO_BASE = "https://raw.githubusercontent.com/lowenna/holiday/master/backgrounds";
    let CURRENT_VER = ""; let CURRENT_BOARD = "aztouch"; let DISP_W = 320; let DISP_H = 240;
    let settingsLoaded = false;
    let cloudBinUrl = "";
    let autoRefreshTimer = null;
    let autoScreenTimer = null;
    let screenLoading = false;
    let customJpegBlob = null;
    let customUrl320 = null;
    let customUrl800 = null;
    let manifestBgItems = [];
    function presetFileForBoard(id) {
      const clean = String(id || '').replace(/(_320x240|_800x480)?\.jpg$/i, '');
      return clean + '_' + (DISP_W || 320) + 'x' + (DISP_H || 240) + '.jpg';
    }
    const hist = { cpu0: [], cpu1: [], heap: [], rssi: [] };

    (function initPreviewHud() {
      const strip = document.getElementById('hudWxStrip');
      const hrs = ['12h','13h','14h','15h','16h','17h','18h','19h'];
      const temps = ['29&deg;','30&deg;','30&deg;','29&deg;','28&deg;','27&deg;','27&deg;','26&deg;'];
      const sunSvg = '<svg width="14" height="14" viewBox="0 0 16 16"><circle cx="8" cy="8" r="3.6" fill="#ffeb3b"/><g stroke="#ffd700" stroke-width="1.3" stroke-linecap="round"><line x1="8" y1="1.2" x2="8" y2="3"/><line x1="8" y1="13" x2="8" y2="14.8"/><line x1="1.2" y1="8" x2="3" y2="8"/><line x1="13" y1="8" x2="14.8" y2="8"/><line x1="3.2" y1="3.2" x2="4.5" y2="4.5"/><line x1="11.5" y1="11.5" x2="12.8" y2="12.8"/><line x1="12.8" y1="3.2" x2="11.5" y2="4.5"/><line x1="4.5" y1="11.5" x2="3.2" y2="12.8"/></g></svg>';
      const cloudSunSvg = '<svg width="14" height="14" viewBox="0 0 16 16"><circle cx="5.5" cy="5.5" r="2.8" fill="#ffeb3b"/><path d="M5.5 12.5h6.2a2.3 2.3 0 0 0 .2-4.6 3.2 3.2 0 0 0-6.1-.8A2.6 2.6 0 0 0 5.5 12.5z" fill="#ffffff"/></svg>';
      strip.innerHTML = hrs.map(function(h, i) {
        const ic = (i === 2 || i === 3) ? cloudSunSvg : sunSvg;
        return '<div class="hud-wx-slot"><span class="wx-hr">' + h + '</span><span class="wx-ic">' + ic + '</span><span class="wx-tp">' + temps[i] + '</span></div>';
      }).join('');
    })();

    function drawDefaultPreviewBg() {
      const canvas = document.getElementById('bgPreviewCanvas');
      const ctx = canvas.getContext('2d');
      customJpegBlob = null;
      document.getElementById('dlLinksWrap').style.display = 'none';
      document.getElementById('bgSizeInfo').textContent = 'Built-in Maldives JPEG';

      const img = new Image();
      img.onload = function() {
        ctx.clearRect(0, 0, 320, 240);
        ctx.drawImage(img, 0, 0, 320, 240);
        document.getElementById('bgSizeInfo').textContent = 'Built-in Maldives JPEG';
      };
      img.onerror = function() {
        document.getElementById('bgSizeInfo').textContent = 'Could not load built-in preview';
      };
      img.src = '/bg.jpg?builtin=1&t=' + Date.now();
    }

    function encodeCoverJpeg(img, w, h, q) {
      return new Promise(function(resolve) {
        const srcW = img.naturalWidth || img.width;
        const srcH = img.naturalHeight || img.height;
        const c = document.createElement('canvas');
        c.width = w; c.height = h;
        const ctx = c.getContext('2d');
        const sc = Math.max(w / srcW, h / srcH);
        ctx.drawImage(img, (w - srcW * sc) / 2, (h - srcH * sc) / 2, srcW * sc, srcH * sc);
        c.toBlob(resolve, 'image/jpeg', q);
      });
    }

    function renderImageToCanvas320x240(img, labelPrefix, keepForUpload) {
      const previewCanvas = document.getElementById('bgPreviewCanvas');
      const pCtx = previewCanvas.getContext('2d');
      const srcW = img.naturalWidth || img.width;
      const srcH = img.naturalHeight || img.height;
      const pScale = Math.max(320 / srcW, 240 / srcH);
      pCtx.clearRect(0, 0, 320, 240);
      pCtx.drawImage(img, (320 - srcW * pScale) / 2, (240 - srcH * pScale) / 2, srcW * pScale, srcH * pScale);

      const saveBtn = document.getElementById('saveSettingsBtn');
      if (keepForUpload && saveBtn) saveBtn.disabled = true;

      Promise.all([
        encodeCoverJpeg(img, 320, 240, 0.85),
        encodeCoverJpeg(img, 800, 480, 0.86)
      ]).then(function(blobs) {
        if (saveBtn) saveBtn.disabled = false;
        const b320 = blobs[0], b800 = blobs[1];
        if (!b320 || !b800) return;
        const isBig = (DISP_W >= 600);
        const activeBlob = isBig ? b800 : b320;
        customJpegBlob = keepForUpload ? activeBlob : null;
        if (customUrl320) URL.revokeObjectURL(customUrl320);
        if (customUrl800) URL.revokeObjectURL(customUrl800);
        customUrl320 = URL.createObjectURL(b320);
        customUrl800 = URL.createObjectURL(b800);
        const kb = (activeBlob.size / 1024).toFixed(1);
        document.getElementById('bgSizeInfo').textContent = (isBig ? '800x480' : '320x240') + ' (' + kb + ' KB)';
        document.getElementById('dl320Link').href = customUrl320;
        document.getElementById('dl800Link').href = customUrl800;
        document.getElementById('dlLinksWrap').style.display = 'inline-flex';
      });
    }

    function loadUrlIntoPreview(url, labelPrefix, keepForUpload) {
      const infoEl = document.getElementById('bgSizeInfo');
      infoEl.textContent = 'Loading image...';

      function tryLoad(targetUrl, allowProxyFallback) {
        const img = new Image();
        img.crossOrigin = 'anonymous';
        img.onload = function() {
          renderImageToCanvas320x240(img, labelPrefix, keepForUpload);
        };
        img.onerror = function() {
          if (allowProxyFallback && /^https?:\/\//i.test(targetUrl)) {
            infoEl.textContent = 'Retrying via image proxy...';
            const stripped = targetUrl.replace(/^https?:\/\//i, '');
            const proxyUrl = 'https://wsrv.' + 'nl/?url=' + encodeURIComponent(stripped) + '&output=jpg';
            tryLoad(proxyUrl, false);
          } else {
            infoEl.textContent = 'Could not load image (try saving photo & using Choose Photo)';
          }
        };
        img.src = targetUrl;
      }

      tryLoad(url, true);
    }

    function getBgOptionsList() {
      const list = [{ value: 'builtin', label: 'Maldives Beach (Built-in)' }];
      manifestBgItems.forEach(function(item) {
        list.push({ value: item.file, label: item.name });
      });
      list.push({ value: 'custom', label: 'Custom Photo / URL...' });
      return list;
    }

    function renderBgDropdownMenu() {
      const menu = document.getElementById('bgDropdownMenu');
      const curVal = document.getElementById('bgSelect').value || 'builtin';
      const opts = getBgOptionsList();
      menu.innerHTML = '';

      opts.forEach(function(opt) {
        const isSel = (opt.value === curVal);
        if (isSel) {
          document.getElementById('bgDropdownLabel').textContent = opt.label;
        }
        const div = document.createElement('div');
        div.className = 'dd-item' + (isSel ? ' selected' : '');
        const txt = document.createElement('span');
        txt.textContent = opt.label;
        div.appendChild(txt);
        if (isSel) {
          const chk = document.createElement('span');
          chk.className = 'dd-check';
          chk.innerHTML = '&#10003;';
          div.appendChild(chk);
        }
        div.addEventListener('click', function() {
          document.getElementById('bgDropdown').classList.remove('open');
          selectBgOption(opt.value, false);
        });
        menu.appendChild(div);
      });
    }

    function selectBgOption(val, isInitialLoad) {
      const hiddenInp = document.getElementById('bgSelect');
      hiddenInp.value = val || 'builtin';
      renderBgDropdownMenu();

      const customBox = document.getElementById('customBgBox');
      if (val === 'custom') {
        customBox.style.display = 'block';
        const activeUrl = (DISP_W >= 600) ? customUrl800 : customUrl320;
        if (!isInitialLoad && customJpegBlob && activeUrl) {
          loadUrlIntoPreview(activeUrl, 'Custom JPEG', true);
        } else {
          const infoEl = document.getElementById('bgSizeInfo');
          infoEl.textContent = isInitialLoad ? 'Loading saved custom photo...' : 'Checking saved custom photo...';
          const img = new Image();
          img.onload = function() {
            renderImageToCanvas320x240(img, 'Saved Custom JPEG', false);
          };
          img.onerror = function() {
            infoEl.textContent = 'Pick a photo or paste a URL above';
          };
          img.src = '/bg.jpg?fs=1&t=' + Date.now();
        }
      } else {
        customBox.style.display = 'none';
        if (!val || val === 'builtin') {
          drawDefaultPreviewBg();
        } else if (isInitialLoad) {
          loadUrlIntoPreview('/bg.jpg?t=' + Date.now(), 'Saved Preset JPEG', false);
        } else {
          loadUrlIntoPreview(BG_REPO_BASE + '/' + presetFileForBoard(val), 'GitHub preset', true);
        }
      }
    }

    document.getElementById('bgDropdownBtn').addEventListener('click', function(e) {
      e.stopPropagation();
      document.getElementById('bgDropdown').classList.toggle('open');
    });

    document.addEventListener('click', function(e) {
      const dd = document.getElementById('bgDropdown');
      if (dd && !dd.contains(e.target)) {
        dd.classList.remove('open');
      }
    });

    function loadBgManifest(selectedBgFile) {
      fetch(BG_REPO_BASE + '/manifest.json?t=' + Date.now())
        .then(function(r) { return r.ok ? r.json() : null; })
        .then(function(data) {
          if (!data || !Array.isArray(data.backgrounds)) return;
          manifestBgItems = [];
          data.backgrounds.forEach(function(item) {
            const rawId = item.id || item.file;
            if (!rawId || !item.name) return;
            const id = String(rawId).replace(/(_320x240|_800x480)?\.jpg$/i, '');
            if (manifestBgItems.some(function(x) { return x.file === id; })) return;
            manifestBgItems.push({ file: id, name: item.name });
          });
        })
        .catch(function() {})
        .finally(function() {
          selectBgOption(selectedBgFile || 'builtin', true);
        });
    }
    function updatePreviewClock(){var d=document.getElementById('fDate').value,t=document.getElementById('fTime').value,el=document.querySelector('.hud-clock');if(!d||!t||!el)return;var diff=Math.max(0,Math.floor((new Date(d+'T'+t).getTime()-Date.now())/1000));var dy=Math.floor(diff/86400),hr=Math.floor((diff%86400)/3600),mn=Math.floor((diff%3600)/60),sc=diff%60;var p=function(n){return n<10?'0'+n:n;};el.textContent=(dy>0?dy+'.':'')+p(hr)+':'+p(mn)+':'+p(sc);}setInterval(updatePreviewClock,1000);document.getElementById('fDate').addEventListener('change',updatePreviewClock);document.getElementById('fTime').addEventListener('change',updatePreviewClock);document.getElementById('fWhere').addEventListener('input', function() {
      const v = this.value.trim();
      document.getElementById('hudWhereText').textContent = v || 'Holiday';
    });

    document.getElementById('bgFileInput').addEventListener('change', function() {
      if (!this.files || !this.files[0]) return;
      const file = this.files[0];
      const reader = new FileReader();
      reader.onload = function(ev) {
        const img = new Image();
        img.onload = function() {
          renderImageToCanvas320x240(img, 'Custom 320x240 JPEG', true);
        };
        img.src = ev.target.result;
      };
      reader.readAsDataURL(file);
    });

    document.getElementById('loadBgUrlBtn').addEventListener('click', function() {
      let url = document.getElementById('bgUrlInput').value.trim(); if (url && !/^https?:\/\//i.test(url)) url = 'https://' + url;
      if (!url) return;
      loadUrlIntoPreview(url, 'Custom URL 320x240 JPEG', true);
    });

    document.getElementById('settingsForm').addEventListener('submit', async function(e) {
      e.preventDefault();
      const btn = document.getElementById('saveSettingsBtn');
      const st = document.getElementById('saveStatus');
      btn.disabled = true;

      if (document.getElementById('bgSelect').value === 'custom' && customJpegBlob) {
        st.style.color = '#ffd54f';
        st.textContent = 'Uploading background (' + (customJpegBlob.size / 1024).toFixed(1) + ' KB)...';
        try {
          const fd = new FormData();
          fd.append('bgfile', customJpegBlob, 'bg.jpg');
          await fetch('/uploadbg', { method: 'POST', body: fd });
        } catch (err) {}
      }

      st.style.color = '#4dd0e1';
      st.textContent = 'Applying settings...';

      try {
        const bodyParams = new URLSearchParams(new FormData(this));
        const res = await fetch('/save', {
          method: 'POST',
          headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
          body: bodyParams.toString()
        });
        if (res.ok) {
          st.style.color = '#69f0ae';
          st.textContent = 'Settings applied to screen!';
          customJpegBlob = null;
        } else {
          const errTxt = await res.text();
          st.style.color = '#ff8a80';
          st.textContent = errTxt || 'Failed to save settings.';
        }
      } catch (err) {
        st.style.color = '#ff8a80';
        st.textContent = 'Connection error while saving.';
      } finally {
        btn.disabled = false;
      }
    });

    renderBgDropdownMenu();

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
      if (!confirm('Erase ALL user settings (Holiday, Location, Display, Touch, Geocode, Wi-Fi) and reboot into setup?')) return;
      btn.disabled = true;
      btn.textContent = 'Erasing All Settings...';
      fetch('/resetall', { method: 'POST' })
        .then(function() { setTimeout(function() { location.reload(); }, 6000); })
        .catch(function() { setTimeout(function() { location.reload(); }, 6000); });
    }

    function rebootDevice(btn) {
      if (!confirm('Reboot the device now?')) return;
      btn.disabled = true;
      btn.textContent = 'Rebooting...';
      fetch('/reboot', { method: 'POST' })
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
        st.textContent = 'Updated ' + now.toTimeString().slice(0, 8) + ' (tap screen to control)';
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

    document.getElementById('liveScreenImg').style.cursor = 'pointer';
    document.getElementById('liveScreenImg').addEventListener('click', function(e) {
      const rect = this.getBoundingClientRect();
      if (!rect.width || !rect.height) return;
      const x = Math.max(0, Math.min(DISP_W - 1, Math.round(((e.clientX - rect.left) / rect.width) * DISP_W)));
      const y = Math.max(0, Math.min(DISP_H - 1, Math.round(((e.clientY - rect.top) / rect.height) * DISP_H)));
      const st = document.getElementById('screenStatus');
      st.style.color = '#4dd0e1';
      st.textContent = 'Tap (' + x + ', ' + y + ')...';

      fetch('/tap?x=' + x + '&y=' + y, { method: 'POST' })
        .then(function() {
          setTimeout(function() {
            screenLoading = false;
            loadScreenShot();
          }, 280);
        })
        .catch(function() {
          st.style.color = '#ff8a80';
          st.textContent = 'Tap failed';
        });
    });

    function buildCategorizedNvsHtml(entries, keepSysOpen) {
      const cats = [
        { ns: 'holiday',       title: 'Holiday Destination & Date' },
        { ns: 'location',      title: 'Home Location' },
        { ns: 'display',       title: 'Display, Audio & Mode' },
        ...(CURRENT_BOARD === 'aztouch' ? [{ ns: 'touch', title: 'Touchscreen Calibration' }] : []),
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
        html += '<details id="sysDetails"' + (keepSysOpen ? ' open' : '') + ' style="margin:10px 0;"><summary style="cursor:pointer;font-size:12px;color:#aaa;padding:6px 0;">System &amp; Legacy Keys (' + sysItems.length + ')</summary>';
        sysItems.forEach(function(e) {
          html += '<div class="info-row"><span class="info-k">' + e.ns + ' / ' + e.k + '</span><span class="info-v">' + e.v + '</span></div>';
        });
        html += '</details>';
      }
      html += '<button type="button" class="danger-btn" onclick="resetAllUserNvs(this)">Reset All App Settings &amp; Reboot</button>'; html += '<button type="button" class="ota-btn" onclick="rebootDevice(this)">Reboot Device</button>';
      return html;
    }
    function loadSysInfo(silent) {
      const box = document.getElementById('infoContent');
      const wasSysOpen = !!(document.getElementById('sysDetails') && document.getElementById('sysDetails').open);
      if (!silent) {
        box.innerHTML = '<div style="text-align:center;padding:16px;color:#aaa;">Loading ESP32 diagnostics...</div>';
      }
      fetch('/sysinfo')
        .then(function(r) { return r.json(); })
        .then(function(d) {
          CURRENT_VER = d.fw || ""; if (d.board) { CURRENT_BOARD = d.board; const mb = document.getElementById("marketsTabBtn"); if (mb) mb.style.display = (CURRENT_BOARD === "waveshare") ? "block" : "none"; } if (d.dispW && d.dispH) { DISP_W = d.dispW; DISP_H = d.dispH; const sb = document.getElementById("liveScreenBox"); if (sb) sb.style.aspectRatio = DISP_W + "/" + DISP_H; const pl = document.getElementById("previewSizeLabel"); if (pl) pl.innerHTML = "Screen Preview (" + DISP_W + "&times;" + DISP_H + " target)"; }
          document.getElementById('devHost').textContent = d.hostname || "";
          document.getElementById('devVer').textContent = "v" + CURRENT_VER;

          if (!settingsLoaded) {
            settingsLoaded = true;
            const destVal = d.where || "Horubadhoo";
            document.getElementById('fHomeWhere').value = d.homewhere || "Croydon";
            document.getElementById('fWhere').value = destVal;
            document.getElementById('hudWhereText').textContent = destVal;
            document.getElementById('fDate').value = d.date || "";
            document.getElementById('fTime').value = d.time || "";
            document.getElementById('ret_date').value = d.ret_date || "";
            document.getElementById('ret_time').value = d.ret_time || "";
            document.getElementById('cIsl1h').checked = !!d.isl1h;
            applyClockPreviewColor(d.clkcol || "#06143a");
            loadBgManifest(d.bg || "builtin");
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

          const skUsed = d.sketchSize || 0;
          const skTotal = d.freeSketch || 0;
          const skPct = skTotal > 0 ? Math.min(100, Math.round((skUsed / skTotal) * 100)) : 0;
          const skBarCol = skPct > 88 ? '#ff5252' : (skPct > 75 ? '#ffd54f' : '#4dd0e1');

          const fsTot = d.fsTotal || 0;
          const fsUse = d.fsUsed || 0;
          const fsPct = fsTot > 0 ? Math.min(100, Math.round((fsUse / fsTot) * 100)) : 0;
          const fsBarCol = fsPct > 85 ? '#ff5252' : '#ffd54f';
          const fsList = Array.isArray(d.fsFiles) ? d.fsFiles.slice().sort(function(a, b) { return a.p.localeCompare(b.p); }) : [];
          let fsFilesHtml = '';
          if (fsTot > 0) {
            fsFilesHtml = '<div class="spark-box" style="margin-bottom:10px;"><div class="spark-hdr" style="margin-bottom:6px;"><b style="color:#4dd0e1;">LittleFS Files (' + fsList.length + ')</b></div>';
            if (fsList.length === 0) {
              fsFilesHtml += '<div class="info-row"><span class="info-k">No files stored</span></div>';
            } else {
              fsList.forEach(function(f) {
                const ts = f.t ? (' &middot; ' + f.t) : '';
                fsFilesHtml += '<div class="info-row"><span class="info-k">' + f.p + '</span><span class="info-v">' + fmtBytes(f.s) + ts + '</span></div>';
              });
            }
            fsFilesHtml += '</div>';
          }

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
            (d.psramTotal > 0 ? (
              '<div class="info-row"><span class="info-k">OPI PSRAM Used</span><span class="info-v">' + fmtBytes(d.psramTotal - d.psramFree) + ' / ' + fmtBytes(d.psramTotal) + ' (' + Math.round(((d.psramTotal - d.psramFree) / d.psramTotal) * 100) + '%)</span></div>' +
              '<div class="mem-bar-bg"><div class="mem-bar-fill" style="width:' + Math.round(((d.psramTotal - d.psramFree) / d.psramTotal) * 100) + '%;background:#69f0ae;"></div></div>'
            ) : '') +

            '<h3>Silicon, Flash &amp; Partitions</h3>' +
            '<div class="info-row"><span class="info-k">Firmware (OTA Slot)</span><span class="info-v">' + fmtBytes(skUsed) + ' / ' + fmtBytes(skTotal) + ' (' + skPct + '%)</span></div>' +
            '<div class="mem-bar-bg"><div class="mem-bar-fill" style="width:' + skPct + '%;background:' + skBarCol + ';"></div></div>' +
            '<div class="info-row"><span class="info-k">LittleFS (Backgrounds)</span><span class="info-v">' + (fsTot > 0 ? (fmtBytes(fsUse) + ' / ' + fmtBytes(fsTot) + ' (' + fsPct + '%)') : 'Not mounted') + '</span></div>' +
            '<div class="mem-bar-bg"><div class="mem-bar-fill" style="width:' + fsPct + '%;background:' + fsBarCol + ';"></div></div>' +
            fsFilesHtml +
            '<div class="info-row"><span class="info-k">Chip &amp; Features</span><span class="info-v">' + d.chipModel + ' [' + d.features + ']</span></div>' +
            '<div class="info-row"><span class="info-k">CPU / XTAL</span><span class="info-v">' + d.cpuMhz + ' MHz / ' + d.xtalMhz + ' MHz</span></div>' +
            '<div class="info-row"><span class="info-k">Chip Temp</span><span class="info-v">' + d.chipTemp + ' &deg;C</span></div>' +
            '<div class="info-row"><span class="info-k">Firmware / SDK</span><span class="info-v">v' + d.fw + ' (' + d.sdk + ')</span></div>' +
            '<div class="info-row"><span class="info-k">Active OTA Slot</span><span class="info-v">' + d.otaPart + '</span></div>' +
            '<div class="info-row"><span class="info-k">Flash Chip</span><span class="info-v">' + fmtBytes(d.flashSize) + ' @ ' + d.flashMhz + ' MHz (' + d.flashMode + ')</span></div>' +
            '<div class="info-row"><span class="info-k">NVS Free / Uptime</span><span class="info-v">' + d.nvsFree + ' entries / ' + d.uptime + '</span></div>' +
            '<div class="info-row"><span class="info-k">Last Reset</span><span class="info-v">' + rstTxt + '</span></div>' +

            '<h3>NVS Flash Storage (' + (d.nvsEntries ? d.nvsEntries.length : 0) + ' Keys)</h3>' +
            buildCategorizedNvsHtml(d.nvsEntries || [], wasSysOpen) +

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
          if (!settingsLoaded) {
            loadBgManifest("builtin");
          }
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
        } else if (target === 'marketsTab') { loadMarketsTab(); } else if (target === 'screenTab') {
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
            const targetUrl = (data.urls && data.urls[CURRENT_BOARD]) ? data.urls[CURRENT_BOARD] : (CURRENT_BOARD === "aztouch" ? data.url : ""); if (!targetUrl) { ghStatus.style.color = '#ff8a80'; ghStatus.textContent = 'No cloud build published yet for ' + CURRENT_BOARD; return; } cloudBinUrl = targetUrl; ghStatus.style.color = '#69f0ae';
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

    function applyClockPreviewColor(hex) {
      const inp = document.getElementById('fClockCol');
      const clk = document.querySelector('.hud-clock');
      if (!inp || !clk) return;
      inp.value = hex;
      clk.style.color = hex;
      const r = parseInt(hex.substr(1, 2), 16) || 0;
      const g = parseInt(hex.substr(3, 2), 16) || 0;
      const b = parseInt(hex.substr(5, 2), 16) || 0;
      const bright = (r * 299 + g * 587 + b * 114) / 1000;
      clk.style.textShadow = (bright > 140)
        ? '2px 2px 1px rgba(0, 0, 16, 0.85)'
        : '2px 2px 1px rgba(255, 255, 255, 0.75)';
    }

    document.getElementById('fClockCol').addEventListener('input', function() {
      applyClockPreviewColor(this.value);
    });

    document.querySelectorAll('.col-dot').forEach(function(dot) {
      dot.addEventListener('click', function() {
        applyClockPreviewColor(this.getAttribute('data-col'));
      });
    });

    let marketsTickers = ["MSFT","AMZN","AAPL","KO","LGEN.L","SSE.L"];
    function renderTickerRows() {
      const box = document.getElementById("tickerRows");
      if (!box) return;
      box.innerHTML = marketsTickers.map(function(sym, idx) {
        return '<div style="display:flex;align-items:center;justify-content:space-between;background:#2c2c2e;padding:8px 10px;border-radius:8px;margin-top:6px;">' +
               '<b style="color:#4dd0e1;font-family:monospace;font-size:15px;">' + sym + '</b>' +
               '<div style="display:flex;gap:6px;">' +
               '<button type="button" class="mini-reset" style="background:#37474f;" onclick="moveTicker(' + idx + ',-1)">&uarr;</button>' +
               '<button type="button" class="mini-reset" style="background:#37474f;" onclick="moveTicker(' + idx + ',1)">&darr;</button>' +
               '<button type="button" class="mini-reset" onclick="removeTicker(' + idx + ')">Remove</button>' +
               '</div></div>';
      }).join("");
    }
    window.moveTicker = function(idx, dir) {
      const ni = idx + dir;
      if (ni < 0 || ni >= marketsTickers.length) return;
      const tmp = marketsTickers[idx];
      marketsTickers[idx] = marketsTickers[ni];
      marketsTickers[ni] = tmp;
      renderTickerRows();
    };
    window.removeTicker = function(idx) {
      marketsTickers.splice(idx, 1);
      renderTickerRows();
    };
    function loadMarketsTab() {
      fetch('/marketsjson')
        .then(function(r) { return r.json(); })
        .then(function(d) {
          if (d && d.tickers) {
            marketsTickers = d.tickers.split(',').map(function(s) { return s.trim().toUpperCase(); }).filter(Boolean).slice(0, 6);
          }
          const chk = document.getElementById('cShowFx');
          if (chk) chk.checked = (d.showFx !== false);
          renderTickerRows();
        })
        .catch(function() { renderTickerRows(); });
    }
    const addTBtn = document.getElementById('addTickerBtn');
    if (addTBtn) {
      addTBtn.addEventListener('click', function() {
        const inp = document.getElementById('newTickerInp');
        const val = (inp.value || '').trim().toUpperCase().replace(/[^A-Z0-9.\-]/g, '');
        if (!val) return;
        if (marketsTickers.length >= 6) {
          document.getElementById('marketsSaveStatus').textContent = 'Maximum 6 tickers allowed.';
          return;
        }
        if (marketsTickers.indexOf(val) === -1) {
          marketsTickers.push(val);
          renderTickerRows();
        }
        inp.value = '';
      });
    }
    const saveMBtn = document.getElementById('saveMarketsBtn');
    if (saveMBtn) {
      saveMBtn.addEventListener('click', function() {
        const st = document.getElementById('marketsSaveStatus');
        const showFx = document.getElementById('cShowFx').checked ? '1' : '0';
        const body = 'tickers=' + encodeURIComponent(marketsTickers.join(',')) + '&show_fx=' + showFx;
        st.style.color = '#4dd0e1';
        st.textContent = 'Saving watchlist...';
        fetch('/savemarkets', {
          method: 'POST',
          headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
          body: body
        }).then(function(r) {
          if (r.ok) {
            st.style.color = '#69f0ae';
            st.textContent = 'Saved! Tap Refresh in Markets on Waveshare.';
          } else {
            st.style.color = '#ff8a80';
            st.textContent = 'Failed to save watchlist.';
          }
        }).catch(function() {
          st.style.color = '#ff8a80';
          st.textContent = 'Connection error.';
        });
      });
    }
    loadSysInfo(true);
  </script>
</body>
</html>
)rawliteral";
