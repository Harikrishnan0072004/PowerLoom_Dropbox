// The web page served by wifi_portal.cpp at "/". Two tabs, switched by the Home / Setup buttons:
//   Home  - the live Running page (reads /running at the panel's poll rate, only while this tab is open)
//   Setup - Wi-Fi setup and firmware update
// Network and file names come from outside, so they are always put into the page with textContent
// (never innerHTML): an SSID like <img onerror=...> must show as text, not run as code.
// Everything (CSS, JS) is inside this page: a phone on the panel's own access point has no internet.
#pragma once

static const char PORTAL_HTML[] = R"rawliteral(<!DOCTYPE html>
<html>
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>TilT Loom Panel</title>
<style>
  body { font-family: -apple-system, "Segoe UI", Roboto, sans-serif; background: #0b1020; color: #e2e8f0; margin: 0; padding: 16px; display: flex; justify-content: center; }
  .wrap { width: 100%; max-width: 900px; }
  .card { background: #16213a; border-radius: 12px; padding: 20px; width: 100%; max-width: 440px; box-sizing: border-box; margin: 0 auto; }
  .top { display: flex; justify-content: space-between; align-items: center; flex-wrap: wrap; gap: 8px; border-bottom: 1px solid #1e3a5f; padding-bottom: 10px; }
  .brand { color: #38bdf8; font-size: 20px; font-weight: 800; letter-spacing: 1px; }
  .sub { color: #94a3b8; font-size: 12px; }
  .wifi-readout { margin-top: 6px; font-size: 11px; line-height: 1.4; color: #cbd5e1; font-family: Consolas, "Courier New", monospace; }
  .wifi-readout b { color: #38bdf8; }
  .chip { font-size: 11px; font-weight: 700; padding: 4px 8px; border-radius: 10px; margin-left: 4px; background: #1e293b; color: #64748b; }
  .chip.on { background: #064e3b; color: #34d399; }
  .chip.bad { background: #7f1d1d; color: #fca5a5; }
  .tabs { display: flex; gap: 8px; margin: 12px 0; }
  .tabs button { margin: 0; background: #1e293b; color: #94a3b8; }
  .tabs button.act { background: #0284c7; color: #fff; }
  .cols { display: flex; flex-wrap: wrap; gap: 12px; }
  .rcard { background: #16213a; border: 1px solid #1e3a5f; border-radius: 12px; padding: 16px; flex: 1 1 280px; box-sizing: border-box; }
  .rt { color: #38bdf8; font-size: 18px; font-weight: 800; letter-spacing: 1px; }
  .fn { color: #94a3b8; font-style: italic; font-size: 13px; margin: 4px 0 10px 0; min-height: 16px; word-break: break-all; }
  .big { background: #0b1224; border-radius: 8px; padding: 10px 14px; text-align: right; font-family: Consolas, "Courier New", monospace; }
  .big b { color: #f43f5e; font-size: 44px; text-shadow: 0 0 10px rgba(244,63,94,.5); }
  .big span { color: #64748b; font-size: 18px; margin-left: 6px; }
  .pbar { background: #0b1224; border-radius: 6px; height: 10px; margin: 12px 0 8px 0; overflow: hidden; }
  .pfill { height: 100%; width: 0%; background: linear-gradient(90deg, #0284c7, #38bdf8); }
  .row { display: flex; justify-content: space-between; font-size: 14px; padding: 5px 0; color: #cbd5e1; }
  .row b { color: #38bdf8; font-family: Consolas, "Courier New", monospace; }
  .firmware-row { padding: 8px 0; border-bottom: 1px solid #1e3a5f; }
  .firmware-name { color: #cbd5e1; font-size: 14px; font-weight: 700; }
  .firmware-info { color: #94a3b8; font-family: Consolas, "Courier New", monospace; font-size: 12px; line-height: 1.5; overflow-wrap: anywhere; }
  .stat { margin-top: 12px; }
  .dot { display: inline-block; width: 12px; height: 12px; border-radius: 50%; background: #e2e8f0; margin: 0 4px 0 10px; vertical-align: middle; }
  .dot.on { background: #22c55e; }
  .signal { display: inline-flex; align-items: center; gap: 6px; margin-left: 8px; font-size: 12px; color: #cbd5e1; }
  .sig { display: inline-block; width: 18px; height: 12px; position: relative; border-radius: 4px; background: #334155; border: 1px solid #475569; }
  .sig::before, .sig::after { content: ''; position: absolute; left: 50%; transform: translateX(-50%); bottom: 2px; border-radius: 2px; }
  .sig::before { width: 4px; height: 4px; background: #94a3b8; }
  .sig::after { width: 12px; height: 8px; border: 2px solid #94a3b8; border-bottom: none; border-radius: 8px 8px 0 0; }
  .sig.on { background: rgba(34,197,94,0.17); border-color: #22c55e; }
  .sig.on::before, .sig.on::after { background: #22c55e; border-color: #22c55e; }
  .sig.bad { background: rgba(248,113,113,0.12); border-color: #f87171; }
  .sig.bad::before, .sig.bad::after { background: #f87171; border-color: #f87171; }
  h2 { margin: 0 0 6px 0; color: #38bdf8; font-size: 20px; text-align: center; }
  #info { font-size: 12px; color: #94a3b8; text-align: center; margin-bottom: 8px; }
  .title { font-size: 13px; font-weight: 700; text-transform: uppercase; color: #94a3b8; margin: 20px 0 8px 0; }
  button { background: #0284c7; color: #fff; border: none; padding: 11px; border-radius: 6px; width: 100%; font-size: 14px; font-weight: 600; margin-top: 8px; cursor: pointer; }
  button:disabled { background: #334155; }
  .ota { background: #ea580c; }
  input { width: 100%; padding: 10px; margin: 6px 0 10px 0; background: #0b1224; border: 1px solid #334155; border-radius: 6px; color: #fff; box-sizing: border-box; }
  label { font-size: 13px; color: #94a3b8; }
  .net { background: #0b1224; padding: 8px 12px; border-radius: 6px; margin-bottom: 6px; cursor: pointer; display: flex; justify-content: space-between; font-size: 13px; }
  .warn { background: #422006; color: #f59e0b; padding: 8px; border-radius: 6px; font-size: 13px; margin-bottom: 8px; }
  .msg { margin-top: 10px; padding: 9px; border-radius: 6px; font-size: 13px; text-align: center; display: none; }
  .bar { width: 100%; background: #0b1224; border-radius: 6px; height: 16px; margin-top: 10px; overflow: hidden; display: none; }
  .fill { width: 0%; height: 100%; background: #22c55e; }
  .menu-grid { display: grid; grid-template-columns: repeat(auto-fit, minmax(132px, 1fr)); gap: 8px; }
  button.nav-tile { width: auto; min-height: 72px; margin: 0; background: #1e293b; border: 1px solid #334155; text-align: left; }
  button.nav-tile strong { display: block; color: #38bdf8; margin-bottom: 5px; }
  button.back { width: auto; margin: 0 0 12px; padding: 8px 12px; background: #1e293b; }
  .menu-view { background: #16213a; border: 1px solid #1e3a5f; border-radius: 8px; padding: 14px; }
  .menu-row { display: flex; justify-content: space-between; gap: 12px; padding: 9px 0; border-bottom: 1px solid #263750; color: #cbd5e1; font-size: 14px; }
  .menu-row:last-child { border-bottom: 0; }
  .menu-row b { color: #38bdf8; text-align: right; overflow-wrap: anywhere; }
  .menu-section-title { margin: 16px 0 6px; color: #94a3b8; font-size: 12px; font-weight: 700; text-transform: uppercase; }
  .menu-note { color: #94a3b8; font-size: 13px; padding: 8px 0; }
  .menu-view button.nav-tile { width: 100%; margin-top: 8px; }
  .control-actions { display: flex; gap: 8px; }
  .control-actions button { flex: 1; }
  .control-grid { display: grid; grid-template-columns: repeat(auto-fit, minmax(220px, 1fr)); gap: 10px; margin-top: 10px; }
  .control-set { padding: 10px; border: 1px solid #263750; border-radius: 6px; }
  .control-set h3 { margin: 0 0 8px; color: #38bdf8; font-size: 14px; }
  .control-line { display: grid; grid-template-columns: 1fr auto; gap: 6px; align-items: end; }
  .control-line label { min-width: 0; }
  .control-line input, .control-line select { margin: 4px 0 8px; }
  .control-line button { width: auto; margin: 4px 0 8px; padding: 10px 12px; }
  button:disabled { opacity: .5; cursor: not-allowed; }
</style>
</head>
<body>
<div class="wrap">
<div class="top">
  <div>
    <div class="brand">TILT LOOM</div>
    <div class="sub" id="rc">R- / C-</div>
    <div class="wifi-readout" id="wifiReadout"><b>P:</b> N/A   <b>M:</b> N/A</div>
  </div>
  <div><span class="chip" id="icLink">LINK</span><span class="chip" id="icUsb">USB</span><span class="chip" id="icWifi">WI-FI</span></div>
</div>
<div class="tabs">
  <button type="button" id="tabHome" onclick="tab('home')">Home</button>
  <button type="button" id="tabMenu" onclick="tab('menu')">Panel Menu</button>
  <button type="button" id="tabSetup" onclick="tab('setup')">Setup</button>
</div>
<div class="menu-note" id="commandNotice" role="status" aria-live="polite">Commands are sent to the panel.</div>

<div id="home">
  <div class="cols">
    <div class="rcard" id="c0">
      <div class="rt">BODY</div>
      <div class="fn" id="f0"></div>
      <div class="big"><b id="p0">0</b><span id="t0">/ 0</span></div>
      <div class="pbar"><div class="pfill" id="b0"></div></div>
      <div class="row">PROGRESS <b id="pc0">0 %</b></div>
      <div class="row">REPEAT <b id="r0">0</b></div>
    </div>
    <div class="rcard" id="c1">
      <div class="rt">BORDER</div>
      <div class="fn" id="f1"></div>
      <div class="big"><b id="p1">0</b><span id="t1">/ 0</span></div>
      <div class="pbar"><div class="pfill" id="b1"></div></div>
      <div class="row">PROGRESS <b id="pc1">0 %</b></div>
      <div class="row">REPEAT <b id="r1">0</b></div>
    </div>
  </div>
  <div class="rcard stat" id="webControls">
    <h2>Panel Controls</h2>
    <div class="control-actions">
      <button type="button" data-web-action onclick="sendCommand('step', {direction:-1})">Step Back</button>
      <button type="button" data-web-action onclick="sendCommand('step', {direction:1})">Step Forward</button>
    </div>
    <div class="control-grid">
      <div class="control-set" id="bodyControls">
        <h3>BODY</h3>
        <div class="control-line"><label>Pick<input id="webPick0" type="number" min="1" step="1"></label><button type="button" data-web-action onclick="sendColumnCommand('pick', 0)">Set</button></div>
        <div class="control-line"><label>Repeat<input id="webRepeat0" type="number" min="0" max="999" step="1"></label><button type="button" data-web-action onclick="sendColumnCommand('repeat', 0)">Set</button></div>
        <div class="control-line"><label>File<select id="webFile0"></select></label><button type="button" data-web-action onclick="sendColumnCommand('file', 0)">Load</button></div>
      </div>
      <div class="control-set" id="borderControls">
        <h3>BORDER</h3>
        <div class="control-line"><label>Pick<input id="webPick1" type="number" min="1" step="1"></label><button type="button" data-web-action onclick="sendColumnCommand('pick', 1)">Set</button></div>
        <div class="control-line"><label>Repeat<input id="webRepeat1" type="number" min="0" max="999" step="1"></label><button type="button" data-web-action onclick="sendColumnCommand('repeat', 1)">Set</button></div>
        <div class="control-line"><label>File<select id="webFile1"></select></label><button type="button" data-web-action onclick="sendColumnCommand('file', 1)">Load</button></div>
      </div>
    </div>
    <div class="menu-note" id="commandNotice" role="status" aria-live="polite">Commands are sent to the panel.</div>
  </div>
  <div class="rcard stat">
    <div class="row">FOLDER <b id="fold">-</b></div>
    <div class="row">MODE <b id="mode">-</b></div>
    <div class="row">SENSORS <span><span class="dot" id="s1"></span>S1<span class="dot" id="s2"></span>S2</span></div>
    <div class="row">SIGNALS
      <span>
        <span class="signal"><span class="sig" id="sigRouter"></span>Router</span>
        <span class="signal"><span class="sig" id="sigMain"></span>Main</span>
      </span>
    </div>
    <div class="row">ROUTER RSSI <b id="rssiRouter">-</b></div>
    <div class="row">MAIN BOARD RSSI <b id="rssiMain">-</b></div>
    <div class="row">STATUS <b id="st">connecting...</b></div>
  </div>
  <div class="rcard stat" id="linkMonitorCard">
    <div class="row"><b>LINK MONITOR</b></div>
    <div class="row">ACTIVE LINK <b id="linkMode">-</b></div>
    <div class="row">MAIN BOARD <b id="linkJoined">-</b></div>
    <div class="row">POLLS <b id="linkPolls">-</b></div>
    <div class="row">RTT <b id="linkRtt">-</b></div>
    <div class="row">RECONNECTS <b id="linkReconnects">0</b></div>
    <div id="linkFrames" style="margin-top:8px; font-family:Consolas, 'Courier New', monospace; font-size:12px; line-height:1.5; color:#cbd5e1; white-space:pre-wrap;"></div>
    <div class="row"><b>MAIN BOARD SRAM LOG</b><button type="button" onclick="refreshMainLogs()">Refresh</button></div>
    <div id="mainBoardLogs" style="max-height:220px; overflow:auto; font-family:Consolas, 'Courier New', monospace; font-size:12px; line-height:1.5; white-space:pre-wrap;">Press Refresh to load recent logs</div>
    <div class="row" style="margin-top:10px;"><b>PANEL LOG</b></div>
    <div id="panelLogs" style="max-height:220px; overflow:auto; font-family:Consolas, 'Courier New', monospace; font-size:12px; line-height:1.5; white-space:pre-wrap;">Loading...</div>
  </div>
</div>

<div id="menu" style="display:none">
  <div id="menuHome">
    <h2>Panel Menu</h2>
    <div class="menu-grid">
      <button type="button" class="nav-tile" onclick="menuPage('mode')"><strong>Mode</strong>Body or Body &amp; Border</button>
      <button type="button" class="nav-tile" onclick="menuPage('files')"><strong>File Manager</strong>Folders, files, USB copy</button>
      <button type="button" class="nav-tile" onclick="menuPage('settings')"><strong>Settings</strong>Machine configuration</button>
      <button type="button" class="nav-tile" onclick="menuPage('tests')"><strong>Test Files</strong>Available test patterns</button>
      <button type="button" class="nav-tile" onclick="menuPage('finger')"><strong>Finger</strong>Panel menu item</button>
      <button type="button" class="nav-tile" onclick="menuPage('about')"><strong>About</strong>Machine information</button>
    </div>
  </div>
  <div id="menuDetail" style="display:none">
    <button type="button" class="back" onclick="menuPage('main')">Back to menu</button>
    <button type="button" class="back" onclick="pollMenu(gen)">Refresh</button>
    <h2 id="menuTitle">Panel</h2>
    <div id="menuContent" class="menu-view"></div>
  </div>
</div>

<div class="card" id="setup">
  <h2>Setup</h2>
  <div id="info">loading...</div>

  <div class="title">Wi-Fi setup</div>
  <button type="button" onclick="scan()">Scan Wi-Fi networks</button>
  <div id="nets" style="margin-top:10px"></div>
  <form onsubmit="save(event)">
    <label>Network name (SSID)</label>
    <input type="text" id="ssid" maxlength="32" required autocomplete="off">
    <label>Password</label>
    <input type="password" id="pass" maxlength="63">
    <button type="submit">Save and restart panel</button>
  </form>
  <div id="saveMsg" class="msg"></div>

  <div class="title">Installed firmware</div>
  <div class="firmware-row"><div class="firmware-name">Panel</div><div class="firmware-info" id="panelFirmware">Loading...</div></div>
  <div class="firmware-row"><div class="firmware-name">Main board</div><div class="firmware-info" id="mainBoardFirmware">Loading...</div></div>
  <button type="button" onclick="loadFirmwareDetails()">Refresh firmware details</button>

  <div class="title">Firmware update</div>
  <div class="warn">Stop the loom before updating. The panel restarts after the update.</div>
  <label>Panel firmware: ESP32_S3_FRONT.ino.bin (not merged.bin)</label>
  <input type="file" id="fw" accept=".bin">
  <button type="button" class="ota" id="otaBtn" onclick="upload()">Upload and flash</button>
  <div class="bar" id="bar"><div class="fill" id="fill"></div></div>
  <div id="otaMsg" class="msg"></div>

  <div class="title">Main board firmware update</div>
  <div class="warn">Stop the loom before updating. Connect to the panel access point for this upload.</div>
  <label>Main board firmware: Main_Board.ino.bin (ESP32 main board, not merged.bin)</label>
  <input type="file" id="mainFw" accept=".bin">
  <button type="button" class="ota" id="mainOtaBtn" onclick="uploadMainBoard()">Upload to main board</button>
  <div class="bar" id="mainBar"><div class="fill" id="mainFill"></div></div>
  <div id="mainOtaMsg" class="msg"></div>
</div>
</div>

<script>
function show(id, text, ok) {
  const el = document.getElementById(id);
  el.style.display = 'block';
  el.style.background = ok === undefined ? '#0b1224' : (ok ? '#064e3b' : '#7f1d1d');
  el.style.color = ok === undefined ? '#38bdf8' : (ok ? '#34d399' : '#f87171');
  el.textContent = text;
}

function loadInfo() {
  fetch('/info').then(r => r.json()).then(i => {
    document.getElementById('info').textContent =
      (i.sta ? 'Wi-Fi: ' + i.ssid + ' (' + i.rssi + ' dBm) ' + i.ip : 'Wi-Fi: not connected') +
      ' | fw ' + i.build + ' | slot ' + i.slot;
    chip('icWifi', i.sta || i.ap);
    document.getElementById('icWifi').textContent = i.sta ? 'WI-FI ' + i.rssi + ' dBm' : 'WI-FI AP';
  }).catch(() => { document.getElementById('info').textContent = 'info not available'; });
}

function firmwareText(info) {
  const state = info.state === 'pending' ? 'Pending confirmation' :
    info.state === 'confirmed' ? 'Confirmed' : info.state || 'Unknown';
  return 'Build: ' + (info.build || 'Unknown') + ' | Slot: ' + (info.slot || 'Unknown') + ' | Status: ' + state;
}

function loadFirmwareDetails() {
  const panel = document.getElementById('panelFirmware');
  const mainBoard = document.getElementById('mainBoardFirmware');
  panel.textContent = 'Loading...';
  mainBoard.textContent = 'Loading...';

  fetch('/info', { cache: 'no-store' })
    .then(response => { if (!response.ok) throw new Error('HTTP ' + response.status); return response.json(); })
    .then(info => { panel.textContent = firmwareText(info); })
    .catch(() => { panel.textContent = 'Firmware details unavailable'; });

  fetch('http://192.168.4.200/info', { cache: 'no-store' })
    .then(response => { if (!response.ok) throw new Error('HTTP ' + response.status); return response.json(); })
    .then(info => { mainBoard.textContent = firmwareText(info); })
    .catch(() => { mainBoard.textContent = 'Unavailable: main board is not reachable on panel Wi-Fi'; });
}

// ---- Home tab: live Running page ----
let timer = null, gen = 0;   // gen: bumped on every tab change, so an old request can not restart polling
let menuData = null, activeMenuPage = 'main', latestRunning = null;
let commandBusy = false;
let logTimer = null;                                         // main-board log auto-refresh chain
let panelLogTimer = null;                                    // panel log auto-refresh chain

function txt(id, t) { document.getElementById(id).textContent = t; }
function chip(id, on, bad) { document.getElementById(id).className = 'chip' + (on ? ' on' : (bad ? ' bad' : '')); }

function menuRow(parent, label, value) {
  const row = document.createElement('div');
  row.className = 'menu-row';
  const name = document.createElement('span');
  name.textContent = label;
  const val = document.createElement('b');
  val.textContent = value;
  row.append(name, val);
  parent.appendChild(row);
}

function menuSection(parent, title) {
  const label = document.createElement('div');
  label.className = 'menu-section-title';
  label.textContent = title;
  parent.appendChild(label);
}

function menuTile(parent, title, detail, page) {
  const button = document.createElement('button');
  button.type = 'button';
  button.className = 'nav-tile';
  const name = document.createElement('strong');
  name.textContent = title;
  button.append(name, document.createTextNode(detail));
  button.onclick = () => menuPage(page);
  parent.appendChild(button);
}

function menuCommandButton(parent, label, action, fields, confirmText, onDone) {
  const button = document.createElement('button');
  button.type = 'button';
  button.className = 'nav-tile';
  button.dataset.webAction = '1';
  button.textContent = label;
  button.onclick = () => {
    if (confirmText && !window.confirm(confirmText)) return;
    sendCommand(action, typeof fields === 'function' ? fields() : fields, onDone);
  };
  parent.appendChild(button);
}

function menuSetting(parent, label, which, value, min, max) {
  const wrap = document.createElement('div');
  wrap.className = 'control-line';
  const field = document.createElement('label');
  field.textContent = label;
  const input = document.createElement('input');
  input.type = 'number';
  input.min = String(min);
  input.max = String(max);
  input.step = '1';
  input.value = String(value);
  field.appendChild(input);
  const save = document.createElement('button');
  save.type = 'button';
  save.textContent = 'Save';
  save.dataset.webAction = '1';
  save.onclick = () => {
    const next = Number(input.value);
    if (!Number.isInteger(next) || next < min || next > max) { txt('commandNotice', 'Enter a value from ' + min + ' to ' + max + '.'); return; }
    sendCommand('setting', { which: String(which), value: String(next) });
  };
  wrap.append(field, save);
  parent.appendChild(wrap);
}

function renderMenuContent() {
  if (activeMenuPage === 'main') return;
  const content = document.getElementById('menuContent');
  const titles = {
    mode: 'Running Mode', files: 'File Manager', folders: 'Folder Selection',
    deleteFolder: 'Delete Folder', deleteFileFolders: 'Choose Folder', deleteFile: 'Delete File', usb: 'USB Copy', settings: 'Settings',
    tests: 'Test Files', finger: 'Finger', about: 'About'
  };
  document.getElementById('menuTitle').textContent = titles[activeMenuPage] || 'Panel';
  content.replaceChildren();
  if (!menuData || !menuData.valid) {
    const loading = document.createElement('div');
    loading.className = 'menu-note';
    loading.textContent = 'Machine menu data is not available yet.';
    content.appendChild(loading);
    return;
  }
  latestRunning = latestRunning || {};
  latestRunning.link = menuData.link;

  if (activeMenuPage === 'mode') {
    menuCommandButton(content, 'Body only' + (menuData.runmode === 1 ? ' (Current)' : ''), 'runmode', { value: '1' });
    menuCommandButton(content, 'Body & Border' + (menuData.runmode === 2 ? ' (Current)' : ''), 'runmode', { value: '2' });
  } else if (activeMenuPage === 'files') {
    const folder = menuData.folders[menuData.foldernum] || '-';
    menuRow(content, 'Active folder', folder);
    menuRow(content, 'Files', String(menuData.files.length));
    menuRow(content, 'Folders', String(menuData.folders.length));
    menuTile(content, 'Folder Select', 'Browse folders', 'folders');
    menuTile(content, 'USB Copy', menuData.usb ? 'USB drive connected' : 'USB drive not detected', 'usb');
    menuTile(content, 'Delete Folder', 'Review folders', 'deleteFolder');
    menuTile(content, 'Delete File', 'Choose a folder and file', 'deleteFileFolders');
  } else if (activeMenuPage === 'folders') {
    menuSection(content, 'Folders');
    menuData.folders.forEach((folder, index) =>
      menuCommandButton(content, (index === menuData.foldernum ? 'Current: ' : 'Select: ') + (folder || '(unnamed)'), 'folder', { value: String(index) }));
  } else if (activeMenuPage === 'deleteFolder') {
    menuSection(content, 'Select a folder to delete');
    menuData.folders.forEach((folder, index) =>
      menuCommandButton(content, 'Delete: ' + (folder || '(unnamed)'), 'delete-folder', { value: String(index) },
        'Permanently delete folder "' + folder + '"?'));
  } else if (activeMenuPage === 'deleteFileFolders') {
    menuSection(content, 'Choose the folder containing the file');
    menuData.folders.forEach((folder, index) =>
      menuCommandButton(content, (index === menuData.foldernum ? 'Current: ' : 'Open: ') + (folder || '(unnamed)'), 'folder', { value: String(index) }, null,
        () => menuPage('deleteFile')));
  } else if (activeMenuPage === 'deleteFile') {
    menuSection(content, 'Files in ' + (menuData.folders[menuData.foldernum] || 'active folder'));
    menuData.files.forEach((file, index) =>
      menuCommandButton(content, 'Delete: ' + (file || '(unnamed)'), 'delete-file', { value: String(index) },
        'Permanently delete file "' + file + '"?'));
  } else if (activeMenuPage === 'usb') {
    menuRow(content, 'Panel USB drive', menuData.usb ? 'Connected' : 'Not detected');
    menuRow(content, 'Copy workflow', 'Use the TFT panel');
  } else if (activeMenuPage === 'settings') {
    menuSetting(content, 'Number of Ribbon', 0, menuData.nr, 1, 32);
    menuSetting(content, 'Number of Card', 1, menuData.nc, 1, 32);
    menuRow(content, 'Invert Design', menuData.invert ? 'ON' : 'OFF');
    menuCommandButton(content, 'Set Invert ON', 'setting', { which: '2', value: '1' });
    menuCommandButton(content, 'Set Invert OFF', 'setting', { which: '2', value: '0' });
    menuRow(content, 'Jac Profile', String(menuData.profile));
    for (let profile = 1; profile <= 4; profile++)
      menuCommandButton(content, 'Set Profile ' + profile + (menuData.profile === profile ? ' (Current)' : ''), 'setting', { which: '3', value: String(profile) });
    menuRow(content, 'New Password', 'Set on panel');
  } else if (activeMenuPage === 'tests') {
    const testNames = ['Plain File', 'All Up File', 'All Down File', 'Ciel Card Plain'];
    if (menuData.test_mode > 0 && menuData.test_mode <= testNames.length) {
      menuSection(content, 'Test pattern running');
      menuRow(content, 'Active pattern', testNames[menuData.test_mode - 1]);
      menuCommandButton(content, 'Stop Test', 'test-stop', {});
    } else {
      testNames.forEach((name, index) =>
        menuCommandButton(content, 'Start: ' + name, 'test-start', { value: String(index + 1) }));
    }
  } else if (activeMenuPage === 'finger') {
    menuRow(content, 'Finger', 'Coming in next version');
  } else if (activeMenuPage === 'about') {
    const about = document.createElement('div');
    about.className = 'menu-note';
    about.textContent = 'A Jacquard machine automates complex woven patterns by controlling individual warp threads.';
    content.appendChild(about);
  }
  updateCommandButtons();
}

function menuPage(page) {
  activeMenuPage = page;
  const main = page === 'main';
  document.getElementById('menuHome').style.display = main ? '' : 'none';
  document.getElementById('menuDetail').style.display = main ? 'none' : '';
  renderMenuContent();
  if (page === 'tests') pollTestMode(gen);
}

function pollTestMode(g) {
  if (g !== gen || activeMenuPage !== 'tests') return;
  fetch('/running', { cache: 'no-store' }).then(r => r.json()).then(data => {
    if (g !== gen || activeMenuPage !== 'tests') return;
    if (menuData && menuData.test_mode !== data.test_mode) {
      menuData.test_mode = data.test_mode;
      renderMenuContent();
    }
    setTimeout(() => pollTestMode(g), 500);
  }).catch(() => { setTimeout(() => pollTestMode(g), 1000); });
}

function setCommandBusy(busy) {
  commandBusy = busy;
  updateCommandButtons();
}

function updateCommandButtons() {
  const linkOk = latestRunning && latestRunning.link;
  document.querySelectorAll('[data-web-action]').forEach(button => { button.disabled = commandBusy || !linkOk; });
}

function sendCommand(action, fields, onDone) {
  if (commandBusy) return;
  setCommandBusy(true);
  txt('commandNotice', 'Sending command...');
  const body = new URLSearchParams({ action, ...fields });
  fetch('/command', { method: 'POST', headers: { 'Content-Type': 'application/x-www-form-urlencoded' }, body })
    .then(r => r.json().then(data => {
      if (!r.ok) throw new Error(data.error || 'Command was rejected');
      return data.id;
    }))
    .then(id => pollCommand(id, onDone))
    .catch(err => { setCommandBusy(false); txt('commandNotice', err.message); });
}

function pollCommand(id, onDone) {
  fetch('/command?id=' + encodeURIComponent(id), { cache: 'no-store' }).then(r => r.json().then(data => {
    if (!r.ok) throw new Error(data.error || 'Command status unavailable');
    return data;
  })).then(status => {
    if (status.state === 'queued' || status.state === 'running') {
      setTimeout(() => pollCommand(id, onDone), 250);
      return;
    }
    setCommandBusy(false);
    txt('commandNotice', status.ok ? 'Command completed.' : 'Command failed or was not accepted by the machine.');
    fetch('/running', { cache: 'no-store' }).then(r => r.json()).then(render).catch(() => {});
    fetch('/menu', { cache: 'no-store' }).then(r => r.json()).then(data => {
      menuData = data;
      renderControlFiles();
      renderMenuContent();
      if (onDone) onDone();
    }).catch(() => {});
  }).catch(err => {
    setCommandBusy(false);
    txt('commandNotice', err.message);
  });
}

function sendColumnCommand(action, col) {
  if (!menuData || !menuData.valid) { txt('commandNotice', 'Machine data is not ready.'); return; }
  const input = document.getElementById(action === 'pick' ? 'webPick' + col : action === 'repeat' ? 'webRepeat' + col : 'webFile' + col);
  const value = Number(input.value);
  if (!Number.isInteger(value)) { txt('commandNotice', 'Enter a whole number.'); return; }
  sendCommand(action, { col: String(col), value: String(value) });
}

function renderControlFiles() {
  if (!menuData) return;
  for (let col = 0; col < 2; col++) {
    const select = document.getElementById('webFile' + col);
    const selected = menuData.selected_file[col];
    select.replaceChildren();
    menuData.files.forEach((file, index) => {
      const option = document.createElement('option');
      option.value = String(index);
      option.textContent = file || '(unnamed)';
      select.appendChild(option);
    });
    if (selected < menuData.files.length) select.value = String(selected);
  }
}

function syncControlValues(m) {
  for (let col = 0; col < 2; col++) {
    const pick = document.getElementById('webPick' + col);
    const repeat = document.getElementById('webRepeat' + col);
    pick.max = String(m.col[col].total);
    if (document.activeElement !== pick) pick.value = String(m.col[col].pick);
    if (document.activeElement !== repeat) repeat.value = String(m.col[col].repeat);
  }
  document.getElementById('borderControls').style.display = m.runmode === 2 ? '' : 'none';
  updateCommandButtons();
}

function tab(t) {
  document.getElementById('home').style.display = t === 'home' ? '' : 'none';
  document.getElementById('menu').style.display = t === 'menu' ? '' : 'none';
  document.getElementById('setup').style.display = t === 'setup' ? '' : 'none';
  document.getElementById('tabHome').className = t === 'home' ? 'act' : '';
  document.getElementById('tabMenu').className = t === 'menu' ? 'act' : '';
  document.getElementById('tabSetup').className = t === 'setup' ? 'act' : '';
  history.replaceState(null, '', '#' + t);             // a reload stays on the same tab
  clearTimeout(timer);
  timer = null;
  clearTimeout(logTimer);
  clearTimeout(panelLogTimer);
  gen++;
  if (t === 'home') { poll(gen); pollMenu(gen); refreshMainLogs(); refreshPanelLogs(); }
  if (t === 'menu') { menuPage('main'); pollMenu(gen); }
  if (t === 'setup') { loadInfo(); loadFirmwareDetails(); }
}

// setTimeout chain, not setInterval: the next request starts only after this one ends, and the
// panel says in poll_ms how fast it reads the main board right now (300 / 700 / 1000 ms).
function poll(g) {
  const next = ms => { if (g === gen) timer = setTimeout(() => poll(g), ms); };
  fetch('/running', { cache: 'no-store' }).then(r => r.json())
    .then(m => { render(m); next(Math.max(250, m.poll_ms || 1000)); })
    .catch(() => { txt('st', 'PANEL NOT ANSWERING'); chip('icLink', false, true); next(1000); });
  fetch('/link', { cache: 'no-store' }).then(r => r.json()).then(renderLink).catch(() => {});
}

function renderLink(data) {
  const mode = data && data.active ? data.active : '-';
  const joined = data && data.main_board_joined ? 'YES' : 'NO';
  const polls = data ? (data.poll_ok || 0) + ' OK / ' + (data.poll_fail || 0) + ' FAIL' : '-';
  const rtt = data ? (data.rtt_avg_ms || 0) + ' ms avg / ' + (data.rtt_max_ms || 0) + ' ms max' : '-';
  txt('linkMode', mode);
  txt('linkJoined', joined);
  txt('linkPolls', polls);
  txt('linkRtt', rtt);
  txt('linkReconnects', data ? String(data.reconnects || 0) : '0');
  const box = document.getElementById('linkFrames');
  if (!data || !Array.isArray(data.frames)) { box.textContent = 'No frames yet'; return; }
  const lines = data.frames.filter(f => f && f.hex).slice(0, 8).map(f => (f.dir || '?') + '  ' + f.hex);
  box.textContent = lines.length ? lines.join('\n') : 'No frames yet';
}

function refreshMainLogs() {
  const box = document.getElementById('mainBoardLogs');
  clearTimeout(logTimer);
  fetch('http://192.168.4.200/logs', { cache: 'no-store' })
    .then(response => {
      if (!response.ok) throw new Error('HTTP ' + response.status);
      return response.text();
    })
    .then(text => { box.textContent = text || 'No logs recorded yet'; })
    .catch(() => { box.textContent = 'Could not read logs. Connect to the panel Wi-Fi and refresh again.'; })
    .finally(() => {                       // chain, not setInterval: next read starts only after this one ends,
      if (document.getElementById('home').style.display === '')   // and only while the Home tab is open
        logTimer = setTimeout(refreshMainLogs, 3000);
    });
}

function refreshPanelLogs() {
  const box = document.getElementById('panelLogs');
  clearTimeout(panelLogTimer);
  fetch('/logs', { cache: 'no-store' })                // the panel itself serves this: same origin, no CORS
    .then(response => {
      if (!response.ok) throw new Error('HTTP ' + response.status);
      return response.text();
    })
    .then(text => { box.textContent = text || 'No logs recorded yet'; })
    .catch(() => { box.textContent = 'Panel log not available.'; })
    .finally(() => {
      if (document.getElementById('home').style.display === '')
        panelLogTimer = setTimeout(refreshPanelLogs, 3000);
    });
}

function pollMenu(g) {
  fetch('/menu', { cache: 'no-store' }).then(r => r.json())
    .then(data => { if (g !== gen) return; menuData = data; latestRunning = latestRunning || {}; latestRunning.link = data.link; renderControlFiles(); renderMenuContent(); updateCommandButtons(); })
    .catch(() => { if (g !== gen) return; menuData = null; renderMenuContent(); });
}

function render(m) {
  latestRunning = m;
  if (!m.valid) { txt('st', 'Panel is starting, connecting to main board...'); return; }
  syncControlValues(m);
  const two = m.runmode === 2;
  document.getElementById('c1').style.display = two ? '' : 'none';   // same as the panel: border only in mode 2
  for (let c = 0; c < 2; c++) {
    const k = m.col[c];
    const pct = k.total ? Math.floor(k.pick * 100 / k.total) : 0;
    txt('f' + c, k.file || '-');
    txt('p' + c, k.pick);
    txt('t' + c, '/ ' + k.total);
    txt('pc' + c, pct + ' %');
    txt('r' + c, k.repeat);
    document.getElementById('b' + c).style.width = pct + '%';
  }
  txt('rc', 'R-' + m.nr + ' / C-' + m.nc);
  txt('fold', m.folder || '-');
  txt('mode', two ? 'Body + Border' : 'Body only');
  document.getElementById('s1').className = 'dot' + (m.sensors & 1 ? ' on' : '');
  document.getElementById('s2').className = 'dot' + (m.sensors & 2 ? ' on' : '');
  chip('icLink', m.link, !m.link);
  chip('icUsb', m.usb);

  const st = document.getElementById('st');
  let s = 'Ready', color = '#38bdf8';
  if (!m.link)            { s = 'MAIN BOARD LINK LOST'; color = '#f87171'; }
  else if (m.busy === 1)  { s = 'Loading SD card...';   color = '#f59e0b'; }
  else if (m.busy === 2)  { s = 'Waiting for init';     color = '#f59e0b'; }
  else if (m.running)     { s = 'Running';              color = '#34d399'; }
  st.textContent = s;
  st.style.color = color;

  const routerRssi = (m.router_rssi === 0 || m.router_rssi === undefined) ? 'N/A' : (m.router_rssi + ' dBm');
  const mainBoardRssi = (m.mainboard_rssi === -127 || m.mainboard_rssi === undefined) ? 'N/A' : (m.mainboard_rssi + ' dBm');
  txt('rssiRouter', routerRssi);
  txt('rssiMain', mainBoardRssi);
  document.getElementById('wifiReadout').innerHTML = '<b>P:</b> ' + routerRssi + '   <b>M:</b> ' + mainBoardRssi;

  const routerGood = m.router_rssi && m.router_rssi < 0;
  const mainGood = m.mainboard_rssi && m.mainboard_rssi < 0;
  document.getElementById('sigRouter').className = 'sig' + (routerGood ? ' on' : ' bad');
  document.getElementById('sigMain').className = 'sig' + (mainGood ? ' on' : ' bad');
}

function scan() {
  const box = document.getElementById('nets');
  box.textContent = 'Scanning...';
  fetch('/scan').then(r => r.json()).then(list => {
    box.textContent = '';
    if (!list.length) box.textContent = 'No networks found.';
    list.forEach(n => {
      const row = document.createElement('div');
      row.className = 'net';
      const name = document.createElement('span');
      name.textContent = n.ssid;
      const rssi = document.createElement('span');
      rssi.textContent = n.rssi + ' dBm';
      rssi.style.color = '#94a3b8';
      row.appendChild(name);
      row.appendChild(rssi);
      row.onclick = () => { document.getElementById('ssid').value = n.ssid; };
      box.appendChild(row);
    });
  }).catch(() => { box.textContent = 'Scan failed. Try again.'; });
}

function save(e) {
  e.preventDefault();
  const body = 'ssid=' + encodeURIComponent(document.getElementById('ssid').value) +
               '&password=' + encodeURIComponent(document.getElementById('pass').value);
  show('saveMsg', 'Saving...');
  fetch('/save', { method: 'POST', headers: { 'Content-Type': 'application/x-www-form-urlencoded' }, body: body })
    .then(r => r.text().then(t => show('saveMsg', t, r.ok)))
    .catch(() => show('saveMsg', 'Panel did not answer.', false));
}

function upload() {
  const f = document.getElementById('fw').files[0];
  if (!f) { show('otaMsg', 'Choose a .bin file first.', false); return; }
  const btn = document.getElementById('otaBtn');
  const bar = document.getElementById('bar');
  const fill = document.getElementById('fill');
  btn.disabled = true;
  bar.style.display = 'block';
  fill.style.width = '0%';
  show('otaMsg', 'Uploading...');

  const xhr = new XMLHttpRequest();
  xhr.open('POST', '/update', true);
  xhr.upload.onprogress = ev => {
    if (!ev.lengthComputable) return;
    const pct = Math.round(ev.loaded * 100 / ev.total);
    fill.style.width = pct + '%';
    show('otaMsg', 'Writing: ' + pct + '% (' + Math.round(ev.loaded / 1024) + ' / ' + Math.round(ev.total / 1024) + ' KB)');
  };
  xhr.onload = () => {
    if (xhr.status === 200) {
      show('otaMsg', 'Update OK. Panel is restarting... wait 60 s before power-off.', true);
      setTimeout(() => location.reload(), 15000);
    } else {
      show('otaMsg', 'Update failed: ' + xhr.responseText, false);
      btn.disabled = false;
    }
  };
  xhr.onerror = () => { show('otaMsg', 'Connection lost during upload.', false); btn.disabled = false; };
  const data = new FormData();
  data.append('firmware', f);
  xhr.send(data);
}

function uploadMainBoard() {
  const file = document.getElementById('mainFw').files[0];
  if (!file) { show('mainOtaMsg', 'Choose the main-board .bin file first.', false); return; }
  const button = document.getElementById('mainOtaBtn');
  const bar = document.getElementById('mainBar');
  const fill = document.getElementById('mainFill');
  button.disabled = true;
  bar.style.display = 'block';
  fill.style.width = '0%';
  show('mainOtaMsg', 'Uploading to main board...');

  const xhr = new XMLHttpRequest();
  xhr.open('POST', 'http://192.168.4.200/update', true);
  xhr.upload.onprogress = event => {
    if (!event.lengthComputable) return;
    const pct = Math.round(event.loaded * 100 / event.total);
    fill.style.width = pct + '%';
    show('mainOtaMsg', 'Uploading: ' + pct + '% (' + Math.round(event.loaded / 1024) + ' / ' + Math.round(event.total / 1024) + ' KB)');
  };
  xhr.onload = () => {
    show('mainOtaMsg', xhr.responseText || (xhr.status === 200 ? 'Update accepted; main board is restarting.' : 'Main-board update failed.'), xhr.status === 200);
    button.disabled = false;
  };
  xhr.onerror = () => {
    show('mainOtaMsg', 'Upload failed. Connect to the panel access point and try again.', false);
    button.disabled = false;
  };
  const form = new FormData();
  form.append('firmware', file);
  xhr.send(form);
}

loadInfo();
tab(location.hash === '#setup' ? 'setup' : location.hash === '#menu' ? 'menu' : 'home');
</script>
</body>
</html>
)rawliteral";
