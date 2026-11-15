// The web page served by wifi_portal.cpp at "/".
// Scope: machine status, the run-screen keys, firmware update (OTA), Wi-Fi setup. Those are the
// endpoints this build actually implements: /running, /command, /info, /scan, /save, /wifi/reset, /update.
// /menu, /link and /logs are stubs in this firmware, so the Log page is a placeholder.
// One document, one <section> per screen: Running, Menu, Current design, New design, Firmware,
// Wi-Fi and Log. Only one section is visible at a time and data-go buttons switch between them.
// Network names come from outside, so they are always written with textContent (never innerHTML):
// an SSID like <img onerror=...> must show as text, not run as code.
// Everything (CSS, JS) is inside this page: a phone on the drop box's own access point has no internet.
#pragma once

static const char PORTAL_HTML[] = R"rawliteral(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<meta name="theme-color" content="#f2f2f7">
<title>TilT Loom Drop Box</title>
<style>
:root {
  --bg: #f2f2f7;
  --win: #ffffff;
  --tbar: rgba(246,246,248,.92);
  --text: #1d1d1f;
  --muted: #6e6e73;
  --line: rgba(0,0,0,.11);
  --hair: rgba(0,0,0,.07);
  --field: #ffffff;
  --inset: #f5f5f9;
  --inner: rgba(120,120,128,.16);
  --accent: #007aff;
  --ok: #1f8a3b;
  --ok-dot: #34c759;
  --warn: #a05a00;
  --err: #d70015;
  --err-dot: #ff3b30;
  --fill: rgba(120,120,128,.14);
  --shadow: 0 1px 2px rgba(0,0,0,.05), 0 12px 32px rgba(0,0,0,.07);
}
body[data-theme="dark"] {
  --bg: #000000;
  --win: #1c1c1e;
  --tbar: rgba(28,28,30,.92);
  --text: #f5f5f7;
  --muted: #a1a1a6;
  --line: rgba(255,255,255,.13);
  --hair: rgba(255,255,255,.08);
  --field: #2c2c2e;
  --inset: #2c2c2e;
  --inner: rgba(255,255,255,.14);
  --accent: #0a84ff;
  --ok: #30d158;
  --ok-dot: #30d158;
  --warn: #ff9f0a;
  --err: #ff453a;
  --err-dot: #ff453a;
  --fill: rgba(120,120,128,.24);
}
* { box-sizing: border-box; }
html { -webkit-text-size-adjust: 100%; }
html, body { margin: 0; padding: 0; }
body {
  min-height: 100vh;
  background: var(--bg);
  color: var(--text);
  font: 16px/1.45 -apple-system, BlinkMacSystemFont, "SF Pro Text", "Segoe UI", system-ui, Roboto, sans-serif;
  -webkit-font-smoothing: antialiased;
  padding: env(safe-area-inset-top) env(safe-area-inset-right) env(safe-area-inset-bottom) env(safe-area-inset-left);
}
.win { display: flex; flex-direction: column; max-width: 680px; min-height: 100vh; margin: 0 auto; background: var(--win); }

/* Title bar */
.tbar {
  display: grid;
  grid-template-columns: auto minmax(0, 1fr) auto;
  align-items: center;
  gap: 10px;
  padding: 10px 12px;
  background: var(--tbar);
  -webkit-backdrop-filter: saturate(180%) blur(18px);
  backdrop-filter: saturate(180%) blur(18px);
  border-bottom: 1px solid var(--line);
}
.tl { display: flex; gap: 6px; }
.tl i { display: block; width: 11px; height: 11px; border-radius: 50%; }
.tl i:nth-child(1) { background: #ff5f57; }
.tl i:nth-child(2) { background: #febc2e; }
.tl i:nth-child(3) { background: #28c840; }
.ttl {
  font-size: 1rem;
  font-weight: 600;
  letter-spacing: -.01em;
  white-space: nowrap;
  overflow: hidden;
  text-overflow: ellipsis;
}
.ttl span { color: var(--muted); font-weight: 400; }
.tright { display: flex; align-items: center; gap: 8px; }

.pill {
  display: inline-flex;
  align-items: center;
  gap: 5px;
  padding: 4px 9px;
  border-radius: 999px;
  background: var(--fill);
  color: var(--muted);
  font-size: .78rem;
  font-weight: 700;
  letter-spacing: .07em;
  white-space: nowrap;
  font-variant-numeric: tabular-nums;
}
.pill::before { content: ""; width: 6px; height: 6px; border-radius: 50%; background: currentColor; flex: 0 0 auto; }
.pill.on { color: var(--ok); background: rgba(52,199,89,.15); }
.pill.off { color: var(--err); background: rgba(255,59,48,.14); }

.seg { display: flex; gap: 2px; padding: 2px; border-radius: 8px; background: var(--fill); }
.seg button {
  min-height: 0;
  padding: 4px 9px;
  border: 0;
  border-radius: 6px;
  background: transparent;
  color: var(--muted);
  font: inherit;
  font-size: .8rem;
  font-weight: 600;
  line-height: 1.3;
  cursor: pointer;
  -webkit-tap-highlight-color: transparent;
}
.seg button[aria-pressed="true"] { background: var(--win); color: var(--text); box-shadow: 0 1px 2px rgba(0,0,0,.14); }
body[data-theme="dark"] .seg button[aria-pressed="true"] { background: #48484a; }

/* Pages */
.hidden { display: none !important; }
.page { padding: 18px 16px 28px; }
.phead { display: flex; align-items: center; gap: 10px; margin: 0 0 14px; min-height: 30px; }
.phead > div { min-width: 0; }
.phead h2 { margin: 0; font-size: 1.4rem; font-weight: 700; letter-spacing: -.02em; }
.phead .sub { margin: 3px 0 0; color: var(--muted); font-size: .9rem; }
.back {
  display: inline-flex;
  align-items: center;
  gap: 3px;
  flex: 0 0 auto;
  min-height: 30px;
  padding: 4px 9px 4px 4px;
  border: 0;
  border-radius: 7px;
  background: transparent;
  color: var(--accent);
  font: inherit;
  font-size: .9rem;
  font-weight: 600;
  cursor: pointer;
  -webkit-tap-highlight-color: transparent;
}
.back::before { content: "\2039"; font-size: 1.15rem; line-height: 1; }
.back:active { background: var(--fill); }

.state {
  display: flex;
  align-items: center;
  gap: 10px;
  margin: 0 0 14px;
  font-size: 1.65rem;
  font-weight: 700;
  letter-spacing: -.02em;
  line-height: 1.1;
}
.state .dot { width: 11px; height: 11px; border-radius: 50%; background: var(--muted); flex: 0 0 auto; }
.state.run { color: var(--ok); }
.state.run .dot { background: var(--ok-dot); box-shadow: 0 0 0 4px rgba(52,199,89,.16); }
.state.stop { color: var(--muted); }
.state.jam { color: var(--err); }
.state.jam .dot { background: var(--err-dot); box-shadow: 0 0 0 4px rgba(255,59,48,.16); }

/* Inset running panel */
.inset {
  background: var(--inset);
  border: 1px solid var(--line);
  border-radius: 12px;
  padding: 10px 14px 4px;
  box-shadow: inset 0 1px 2px rgba(0,0,0,.04);
}
body[data-theme="dark"] .inset { box-shadow: inset 0 1px 3px rgba(0,0,0,.5); }
.inset-top { display: flex; align-items: center; gap: 8px; padding-bottom: 9px; }
.inset-top .ilabel {
  font-size: .78rem;
  font-weight: 700;
  letter-spacing: .09em;
  text-transform: uppercase;
  color: var(--muted);
}
.ibox {
  margin-left: auto;
  font-size: 1.45rem;
  font-weight: 700;
  letter-spacing: -.01em;
  font-variant-numeric: tabular-nums;
}
.irow {
  display: flex;
  align-items: baseline;
  justify-content: space-between;
  gap: 12px;
  padding: 8px 0;
  border-top: 1px solid var(--hair);
}
.irow span { color: var(--muted); font-size: .9rem; }
.irow b { font-size: 1rem; font-weight: 600; font-variant-numeric: tabular-nums; }
.meter { height: 3px; margin: 0 0 8px; border-radius: 2px; background: var(--inner); overflow: hidden; }
.meter i { display: block; width: 0; height: 100%; border-radius: 2px; background: var(--accent); transition: width .25s ease; }

/* Info groups */
.group {
  margin-top: 14px;
  padding: 2px 14px;
  background: var(--inset);
  border: 1px solid var(--line);
  border-radius: 12px;
}
.phead + .group { margin-top: 0; }
.kv {
  display: flex;
  align-items: baseline;
  justify-content: space-between;
  gap: 16px;
  padding: 10px 0;
  border-top: 1px solid var(--hair);
}
.kv:first-child { border-top: 0; }
.kv span { color: var(--muted); font-size: .92rem; }
.kv b { font-size: 1rem; font-weight: 600; text-align: right; overflow-wrap: anywhere; font-variant-numeric: tabular-nums; }

/* Tiles and menu rows */
.tiles { display: grid; grid-template-columns: 1fr 1fr; gap: 10px; margin-top: 14px; }
/* Run-screen pad: the same five keys the panel accepts */
.pad { display: grid; grid-template-columns: 1fr 1fr; gap: 10px; margin-top: 14px; }
.pad .wide { grid-column: 1 / -1; }
/* Direct pick jump */
.jump { display: grid; grid-template-columns: 1fr auto; gap: 10px; margin-top: 14px; }
.jump input {
  width: 100%;
  min-height: 44px;
  padding: 10px 12px;
  border: 1px solid var(--line);
  border-radius: 10px;
  background: var(--field);
  color: var(--text);
  font-size: 16px;
}
.jump .btn { width: auto; padding: 0 22px; }
.tile {
  display: grid;
  align-content: center;
  gap: 3px;
  min-height: 72px;
  padding: 13px 14px;
  text-align: left;
  border: 1px solid var(--line);
  border-radius: 12px;
  background: var(--inset);
  color: var(--text);
  font: inherit;
  cursor: pointer;
  -webkit-tap-highlight-color: transparent;
}
.tile b { font-size: 1.05rem; font-weight: 600; }
.tile span { font-size: .86rem; color: var(--muted); }
.tile:active, .row:active, .net:active { background: var(--fill); }

.list { display: grid; gap: 8px; }
.row {
  display: flex;
  align-items: center;
  gap: 12px;
  min-height: 54px;
  padding: 11px 13px;
  text-align: left;
  border: 1px solid var(--line);
  border-radius: 11px;
  background: var(--inset);
  color: var(--text);
  font: inherit;
  cursor: pointer;
  -webkit-tap-highlight-color: transparent;
}
.row b { font-size: 1.02rem; font-weight: 600; }
.row .num {
  display: flex;
  align-items: center;
  justify-content: center;
  flex: 0 0 auto;
  width: 22px;
  height: 22px;
  border-radius: 6px;
  background: var(--accent);
  color: #fff;
  font-size: .8rem;
  font-weight: 700;
}
.row .chev { margin-left: auto; color: var(--muted); font-style: normal; font-size: 1.15rem; line-height: 1; }

/* Buttons and fields */
.btn {
  width: 100%;
  min-height: 44px;
  padding: 10px 14px;
  border: 1px solid var(--line);
  border-radius: 10px;
  background: var(--field);
  color: var(--text);
  font: inherit;
  font-size: 1rem;
  font-weight: 600;
  cursor: pointer;
  box-shadow: 0 1px 1px rgba(0,0,0,.05);
  -webkit-tap-highlight-color: transparent;
}
body[data-theme="dark"] .btn { background: #2c2c2e; }
.btn.primary { background: var(--accent); border-color: transparent; color: #fff; box-shadow: none; }
.btn.danger { color: #d70015; }
body[data-theme="dark"] .btn.danger { color: #ff453a; }
.btn:active { filter: brightness(.93); }
.btn:disabled { opacity: .5; cursor: default; filter: none; }

input[type="password"], input[type="file"], input[type="text"], textarea {
  width: 100%;
  border: 1px solid var(--line);
  border-radius: 10px;
  background: var(--field);
  color: var(--text);
  font-size: 16px;
}
input[type="password"], input[type="file"], input[type="text"] {
  min-height: 44px;
  margin: 10px 0;
  padding: 10px 12px;
}
input[type="file"] { padding: 10px; }
input::placeholder { color: var(--muted); opacity: .8; }
textarea {
  min-height: 150px;
  margin: 10px 0 0;
  padding: 10px 12px;
  resize: vertical;
  font-family: ui-monospace, SFMono-Regular, Menlo, "Cascadia Mono", Consolas, monospace;
  line-height: 1.55;
}
input:focus, textarea:focus, button:focus-visible { outline: 2px solid rgba(0,122,255,.45); outline-offset: 1px; }

.design-list {
  padding: 8px 12px;
  margin-bottom: 2px;
  background: var(--inset);
  border: 1px solid var(--line);
  border-radius: 11px;
  font: .95rem/1.7 ui-monospace, SFMono-Regular, Menlo, "Cascadia Mono", Consolas, monospace;
  overflow-x: auto;
}
.design-row { display: flex; align-items: center; gap: 8px; }
.design-row span { white-space: pre; }
.chip { flex: 0 0 auto; width: 11px; height: 11px; border-radius: 3px; box-shadow: 0 0 0 1px rgba(0,0,0,.14); }

.palette { display: grid; grid-template-columns: repeat(4, 1fr); gap: 8px; margin: 0 0 12px; }
.palette label { display: grid; gap: 6px; font-size: .8rem; font-weight: 600; color: var(--muted); }
.palette input[type="color"] {
  width: 100%;
  height: 36px;
  padding: 2px;
  margin: 0;
  border: 1px solid var(--line);
  border-radius: 8px;
  background: var(--field);
}

.stack { display: grid; gap: 10px; margin-top: 12px; }
.bar { height: 6px; margin-top: 12px; border-radius: 999px; background: var(--inner); overflow: hidden; }
.bar i { display: block; width: 0; height: 100%; border-radius: 999px; background: var(--accent); transition: width .15s linear; }

.note { margin: 10px 0 0; color: var(--muted); font-size: .9rem; line-height: 1.5; }
#dstate { font-size: 1.15rem; font-weight: 600; line-height: 1.45; }
.note.warn { color: var(--warn); }
.note.ok { color: var(--ok); }
.note.ok::before {
  content: "\2714";
  display: inline-block;
  margin-right: 7px;
  font-size: 1.15rem;
  line-height: 1;
  vertical-align: -.1em;
}
.note.err { color: var(--err); }
.note.err::before {
  content: "\2716";
  display: inline-block;
  margin-right: 7px;
  font-size: 1.15rem;
  line-height: 1;
  vertical-align: -.1em;
}

.nets { display: grid; gap: 8px; margin-top: 12px; }
.net {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 12px;
  min-height: 44px;
  padding: 11px 13px;
  text-align: left;
  border: 1px solid var(--line);
  border-radius: 10px;
  background: var(--inset);
  color: var(--text);
  font: inherit;
  cursor: pointer;
  -webkit-tap-highlight-color: transparent;
}
.net span { font-size: .98rem; font-weight: 500; overflow-wrap: anywhere; }
.net b { color: var(--muted); font-size: .86rem; font-variant-numeric: tabular-nums; white-space: nowrap; }

.empty { padding: 38px 12px; text-align: center; color: var(--muted); font-size: .95rem; }
.empty b { display: block; margin-bottom: 4px; color: var(--text); font-size: 1.05rem; font-weight: 600; }

/* Log viewer */
.logbar { display: flex; align-items: center; gap: 8px; margin: 0 0 10px; }
.logstate { font-size: .8rem; font-weight: 700; letter-spacing: .07em; color: var(--ok); }
.logstate.paused { color: var(--warn); }
.logstate.offline { color: var(--err); }
.logspacer { flex: 1; }
.lbtn {
  min-height: 32px;
  padding: 4px 12px;
  border: 1px solid var(--line);
  border-radius: 8px;
  background: var(--field);
  color: var(--text);
  font: inherit;
  font-size: .88rem;
  font-weight: 600;
  cursor: pointer;
  -webkit-tap-highlight-color: transparent;
}
body[data-theme="dark"] .lbtn { background: #2c2c2e; }
.logview {
  margin: 0;
  padding: 12px;
  min-height: 55vh;
  max-height: 62vh;
  overflow: auto;
  background: #0d1117;
  color: #d7e3f4;
  border: 1px solid var(--line);
  border-radius: 12px;
  font: 13.5px/1.5 ui-monospace, SFMono-Regular, Menlo, Consolas, monospace;
  white-space: pre-wrap;
  overflow-wrap: anywhere;
  -webkit-overflow-scrolling: touch;
}
.logview:empty::before { content: "Waiting for log lines\2026"; color: #6b7a90; }

.foot { margin-top: auto; padding: 14px 16px 26px; color: var(--muted); font-size: .8rem; text-align: center; }

@media (min-width: 720px) {
  body { padding: 24px 16px; }
  .win {
    min-height: calc(100vh - 48px);
    border: 1px solid var(--line);
    border-radius: 14px;
    box-shadow: var(--shadow);
    overflow: hidden;
  }
}
@media (max-width: 420px) {
  .ttl span { display: none; }
  .tbar { gap: 8px; padding: 9px 10px; }
  .page { padding: 16px 14px 24px; }
  .phead h2 { font-size: 1.35rem; }
}
</style>
</head>
<body>
<div class="win">
  <div class="tbar">
    <div class="tl" aria-hidden="true"><i></i><i></i><i></i></div>
    <div class="ttl">TilT Loom <span>Drop Box</span></div>
    <div class="tright">
      <div id="rstar" class="pill">&mdash;</div>
      <div id="conn" class="pill off">OFFLINE</div>
      <div class="seg" role="group" aria-label="Appearance">
        <button id="thLight" type="button" aria-pressed="true">Light</button>
        <button id="thDark" type="button" aria-pressed="false">Dark</button>
      </div>
    </div>
  </div>

  <section class="page" id="page-running">
    <div class="phead">
      <div>
        <h2>Running screen</h2>
      </div>
    </div>

    <div id="state" class="state stop">
      <i class="dot"></i><span id="stext">—</span>
    </div>

    <div class="inset">
      <div class="inset-top">
        <span class="ilabel">Box</span>
        <span id="lcdbox" class="ibox">—</span>
      </div>
      <div class="irow"><span>Set</span><b id="lcdset">— / —</b></div>
      <div class="meter" aria-hidden="true"><i id="setbar"></i></div>
      <div class="irow"><span>Pick</span><b id="lcdpick">— / —</b></div>
      <div class="meter" aria-hidden="true"><i id="pickbar"></i></div>
      <div class="irow"><span>Next box</span><b id="lcdnext">— : —</b></div>
    </div>

    <div class="jump">
      <input id="pickgo" type="number" inputmode="numeric" min="1" placeholder="Jump to pick #" aria-label="Pick number">
      <button class="btn" id="pickgobtn" type="button">Go</button>
    </div>

    <div class="pad">
      <button class="btn" type="button" data-cmd="jog_back">&minus; Pick</button>
      <button class="btn" type="button" data-cmd="jog_fwd">+ Pick</button>
      <button class="btn" type="button" data-cmd="block_prev">&lsaquo; Prev box</button>
      <button class="btn" type="button" data-cmd="block_next">Next box &rsaquo;</button>
      <button class="btn wide" type="button" data-cmd="pick_first">Pick 1</button>
    </div>
    <p class="note" id="cmdnote">Same as the panel: A/B step one pick, L/R jump to the previous or next box. Type a pick number to jump straight there. Works while weaving.</p>

    <div class="tiles">
      <button class="tile" type="button" data-go="menu">
        <b>Menu</b>
      </button>
      <button class="tile" type="button" data-go="log">
        <b>Log</b>
      </button>
    </div>
  </section>

  <section class="page hidden" id="page-menu">
    <div class="phead">
      <button class="back" type="button" data-go="running">Running</button>
      <h2>Menu</h2>
    </div>
    <div class="list">
      <button class="row" type="button" data-go="current">
        <span class="num">1</span><b>Current design</b><em class="chev">&#8250;</em>
      </button>
      <button class="row" type="button" data-go="designs">
        <span class="num">2</span><b>Designs</b><em class="chev">&#8250;</em>
      </button>
      <button class="row" type="button" data-go="new">
        <span class="num">3</span><b>New design</b><em class="chev">&#8250;</em>
      </button>
      <button class="row" type="button" data-go="firmware">
        <span class="num">4</span><b>Firmware upload</b><em class="chev">&#8250;</em>
      </button>
      <button class="row" type="button" data-go="wifi">
        <span class="num">5</span><b>Wi-Fi</b><em class="chev">&#8250;</em>
      </button>
    </div>
  </section>

  <section class="page hidden" id="page-current">
    <div class="phead">
      <button class="back" type="button" data-go="menu">Menu</button>
      <h2>Current design</h2>
    </div>
    <div id="designlist" class="design-list">—</div>
    <div class="group">
      <div class="kv"><span>Design</span><b id="dname">—</b></div>
      <div class="kv"><span>Totals</span><b id="dtotal">—</b></div>
      <div class="kv"><span>Picks woven</span><b id="dwoven">—</b></div>
      <div class="kv"><span>Source</span>
        <div class="seg" role="group" aria-label="Design source">
          <button id="dsrcUser" type="button" aria-pressed="false">Stored</button>
          <button id="dsrcFactory" type="button" aria-pressed="false">Factory</button>
        </div>
      </div>
    </div>
    <p class="note">This is the pattern the machine is running now. Switching source replaces the running pattern and resets to pick 1 without restarting. Saving a design in New design selects Stored.</p>
  </section>

  <section class="page hidden" id="page-designs">
    <div class="phead">
      <button class="back" type="button" data-go="menu">Menu</button>
      <h2>Designs</h2>
    </div>
    <div id="dslist" class="list">—</div>
    <div class="group">
      <div class="kv"><span>Selected</span><b id="dssel">—</b></div>
      <input id="dsname" type="text" maxlength="16" spellcheck="false"
             placeholder="Design name" aria-label="Design name">
    </div>
    <div class="stack">
      <button id="dsuse" class="btn primary" type="button">Use this design</button>
      <button id="dsren" class="btn" type="button">Save name</button>
      <button id="dscsv" class="btn" type="button">Download .csv</button>
      <button id="dsdel" class="btn danger" type="button">Delete</button>
    </div>
    <div class="stack">
      <button id="dsadd" class="btn primary" type="button">Add running design</button>
    </div>
    <p class="note" id="dsstate"></p>
    <p class="note">Factory is built in. Stored is the design saved from New design. Named designs live in flash. Use replaces the running pattern and resets to pick 1; the machine must be idle. Add copies the running design into a free slot using the name above.</p>
  </section>

  <section class="page hidden" id="page-new">
    <div class="phead">
      <button class="back" type="button" data-go="menu">Menu</button>
      <h2>New design</h2>
    </div>
    <div class="palette">
      <label>Box 1<input type="color" id="cbox1" value="#e05252" aria-label="Box 1 colour"></label>
      <label>Box 2<input type="color" id="cbox2" value="#e0a52c" aria-label="Box 2 colour"></label>
      <label>Box 3<input type="color" id="cbox3" value="#3d7bd6" aria-label="Box 3 colour"></label>
      <label>Box 4<input type="color" id="cbox4" value="#2fa36b" aria-label="Box 4 colour"></label>
    </div>
    <textarea id="designtext" spellcheck="false" autocapitalize="off" aria-label="Design blocks, one box,picks per line"></textarea>
    <div class="stack">
      <button id="dreload" class="btn" type="button">Load current</button>
      <button id="dsave" class="btn primary" type="button">Save design</button>
    </div>
    <p class="note" id="dstate"></p>
    <p class="note">One block per line: box,picks (box 1–4, max <span id="dlim">device limits</span>). Saving rewrites flash, rebuilds the pattern and resets to pick 1. Stop the machine before saving.</p>
  </section>

  <section class="page hidden" id="page-firmware">
    <div class="phead">
      <button class="back" type="button" data-go="menu">Menu</button>
      <h2>Firmware</h2>
    </div>
    <div class="group">
      <div class="kv"><span>Build</span><b id="build">—</b></div>
      <div class="kv"><span>Slot</span><b id="slot">—</b></div>
      <div class="kv"><span>State</span><b id="fwstate">—</b></div>
      <div class="kv"><span>Free heap</span><b id="heap">—</b></div>
      <div class="kv"><span>NVS store</span><b id="nvs">—</b></div>
      <div class="kv"><span>PSRAM</span><b id="psram">—</b></div>
    </div>
    <div class="stack">
      <input type="file" id="fwfile" accept=".bin,application/octet-stream" aria-label="Firmware file">
      <button id="fwbtn" class="btn primary" type="button">Upload firmware</button>
    </div>
    <div class="bar" aria-hidden="true"><i id="fwbar"></i></div>
    <p class="note" id="fwnote">Keep the loom stopped and powered during the update. The drop box restarts by itself when the upload is written and verified.</p>
  </section>

  <section class="page hidden" id="page-wifi">
    <div class="phead">
      <button class="back" type="button" data-go="menu">Menu</button>
      <h2>Wi-Fi</h2>
    </div>
    <div class="group">
      <div class="kv"><span>Access point</span><b>http://192.168.4.1</b></div>
      <div class="kv"><span>Joined network</span><b id="wifi">—</b></div>
      <div class="kv"><span>Device IP</span><b id="ip">—</b></div>
      <div class="kv"><span>Router RSSI</span><b id="rssi">—</b></div>
    </div>
    <div class="stack">
      <button id="scanbtn" class="btn" type="button">Scan networks</button>
    </div>
    <div id="nets" class="nets" aria-live="polite"></div>
    <div id="joinbox" class="hidden">
      <div class="group">
        <div class="kv"><span>Network</span><b id="joinnet">—</b></div>
      </div>
      <input id="pw" type="password" placeholder="Password (leave empty if open)" autocomplete="off" autocapitalize="off" spellcheck="false">
      <button id="savebtn" class="btn primary" type="button">Save and restart</button>
    </div>
    <p class="note" id="wifinote">Saving makes the drop box restart and join the chosen network. The access point stays available.</p>
    <div class="stack">
      <button id="wifireset" class="btn danger" type="button">Reset Wi-Fi</button>
    </div>
    <p class="note" id="resetnote">Reset forgets the saved network and restarts the drop box into setup mode.</p>
  </section>

  <section class="page hidden" id="page-log">
    <div class="phead">
      <button class="back" type="button" data-go="running">Running</button>
      <h2>Log</h2>
    </div>
    <div class="logbar">
      <span id="logstate" class="logstate">LIVE</span>
      <span class="logspacer"></span>
      <button id="logpause" class="lbtn" type="button" aria-pressed="false">Pause</button>
      <button id="logclear" class="lbtn" type="button">Clear</button>
      <button id="logdownload" class="lbtn" type="button">Download</button>
    </div>
    <pre id="logview" class="logview" aria-live="polite" aria-label="Panel log"></pre>
    <p class="note" id="lognote">Live view follows the RAM ring; the last 3904 KB (~3.8 MB) is kept in flash and survives a reset.</p>
  </section>

  <footer class="foot">PowerLoom Drop Box · Wi-Fi setup and firmware update</footer>
</div>

<script>
(function () {
  "use strict";

  var $ = function (id) { return document.getElementById(id); };
  var joinSsid = "";
  var busy = false;
  var statusInflight = false;
  var designTimer = 0;
  var PAGES = ["running", "menu", "current", "designs", "new", "firmware", "wifi", "log"];

  function setConn(ok) {
    var el = $("conn");
    el.textContent = ok ? "ONLINE" : "OFFLINE";
    el.className = "pill " + (ok ? "on" : "off");
  }

  function getJSON(url) {
    return fetch(url, { cache: "no-store" }).then(function (r) {
      if (!r.ok) throw new Error(String(r.status));
      return r.json();
    });
  }

  function kb(bytes) {
    if (typeof bytes !== "number") return "\u2014";
    return Math.round(bytes / 1024) + " KB";
  }

  function dBm(value) {
    if (typeof value !== "number" || value <= -127) return "\u2014";
    return value + " dBm";
  }

  function num3(value) {
    if (typeof value !== "number") return "\u2014";
    return String(value).padStart(3, "0");
  }

  function plain(value) {
    return typeof value === "number" ? String(value) : "\u2014";
  }

  function setMeter(id, value, total) {
    var pct = 0;
    if (typeof value === "number" && typeof total === "number" && total > 0) {
      pct = Math.round((value * 100) / total);
      if (pct < 0) pct = 0;
      if (pct > 100) pct = 100;
    }
    $(id).style.width = pct + "%";
  }

  function pollStatus() {
    if (busy || statusInflight) return;
    statusInflight = true;
    getJSON("/running").then(function (r) {
      setConn(true);
      var running = r.running === true;
      var jam = r.jam === true;
      $("state").className = "state " + (jam ? "jam" : running ? "run" : "stop");
      $("stext").textContent = jam ? "JAM" : running ? "RUNNING" : "STOPPED";
      $("rstar").className = "pill " + (jam ? "off" : running ? "on" : "");
      $("rstar").textContent = running ? "R*" : "S*";
      var col = (r.col && r.col[0]) || {};
      $("lcdbox").textContent = plain(r.box);
      $("lcdset").textContent = num3(r.set_pos) + " / " + num3(r.set_len);
      $("lcdpick").textContent = num3(col.pick) + " / " + num3(col.total);
      $("lcdnext").textContent = plain(r.next_box) + " : " + plain(r.next_len);
      $("dwoven").textContent = plain(col.repeat);
      setMeter("setbar", r.set_pos, r.set_len);
      setMeter("pickbar", col.pick, col.total);
      $("pickgo").max = col.total || "";
      $("rssi").textContent = dBm(r.router_rssi);
    }).catch(function () {
      setConn(false);
    }).then(function () {
      statusInflight = false;
    });
  }

  function pollInfo() {
    if (busy) return;
    getJSON("/info").then(function (i) {
      setConn(true);
      $("build").textContent = i.build || "\u2014";
      $("slot").textContent = i.slot || "\u2014";
      $("fwstate").textContent = i.state || "\u2014";
      $("heap").textContent = kb(i.freeHeap);
      $("nvs").textContent = i.nvsTotal ? kb(i.nvsUsed) + " / " + kb(i.nvsTotal) : "\u2014";
      $("psram").textContent = i.freePsram ? kb(i.freePsram) : "disabled";
      $("wifi").textContent = i.sta ? (i.ssid || "joined") + " (" + dBm(i.rssi) + ")" : "not joined";
      $("ip").textContent = i.sta ? (i.ip || "\u2014") : "192.168.4.1 (access point)";
    }).catch(function () {
      setConn(false);
    });
  }

  var logSince = 0;
  var logPaused = false;
  var logInflight = false;
  var logLines = [];
  var LOG_MAX_LINES = 8000;

  function logSetState(text, cls) {
    var el = $("logstate");
    el.textContent = text;
    el.className = "logstate" + (cls ? " " + cls : "");
  }

  function logAtBottom() {
    var view = $("logview");
    return view.scrollHeight - view.scrollTop - view.clientHeight < 48;
  }

  function logAppend(text) {
    if (!text) return;
    var view = $("logview");
    var follow = logAtBottom();
    var parts = text.split("\n");
    if (parts.length && parts[parts.length - 1] === "") parts.pop();
    if (!parts.length) return;
    logLines = logLines.concat(parts);
    if (logLines.length > LOG_MAX_LINES) {
      logLines = logLines.slice(logLines.length - LOG_MAX_LINES);
      view.textContent = logLines.join("\n") + "\n";
    } else {
      view.appendChild(document.createTextNode(parts.join("\n") + "\n"));
    }
    if (follow) view.scrollTop = view.scrollHeight;
  }

  function pollLogs() {
    if (logPaused || logInflight || document.hidden ||
        $("page-log").classList.contains("hidden"))
      return;
    logInflight = true;
    var pendingSeq = 0;
    var url = logSince > 0 ? "/logs?since=" + logSince : "/logs";
    fetch(url, { cache: "no-store" }).then(function (r) {
      if (!r.ok) throw new Error(String(r.status));
      pendingSeq = parseInt(r.headers.get("X-Log-Next") || "", 10);
      return r.text();
    }).then(function (text) {
      if (text.indexOf("No panel log ring") === 0) {
        logSetState("NO RING", "offline");
        $("lognote").textContent = text;
        return;
      }
      logSetState("LIVE");
      /* Only move the cursor once the whole body arrived, so a dropped
       * stream (large flash history) is fetched again next poll. */
      if (pendingSeq > logSince) logSince = pendingSeq;
      logAppend(text);
    }).catch(function () {
      logSetState("OFFLINE", "offline");
    }).then(function () {
      logInflight = false;
    });
  }

  $("logpause").addEventListener("click", function () {
    logPaused = !logPaused;
    this.textContent = logPaused ? "Resume" : "Pause";
    this.setAttribute("aria-pressed", logPaused ? "true" : "false");
    logSetState(logPaused ? "PAUSED" : "LIVE", logPaused ? "paused" : "");
    if (!logPaused) pollLogs();
  });

  $("logclear").addEventListener("click", function () {
    logLines = [];
    $("logview").textContent = "";
  });

  $("logdownload").addEventListener("click", function () {
    window.location.href = "/logs/download";
  });

  var DESIGN_COLORS_DEFAULT = ["#e05252", "#e0a52c", "#3d7bd6", "#2fa36b"];
  var designBlocks = [];
  var designColors = DESIGN_COLORS_DEFAULT.slice();

  function renderDesignRows() {
    var host = $("designlist");
    host.textContent = "";
    if (!designBlocks.length) {
      host.textContent = "\u2014";
      return;
    }
    designBlocks.forEach(function (b, i) {
      var row = document.createElement("div");
      row.className = "design-row";
      var chip = document.createElement("i");
      chip.className = "chip";
      chip.style.background = designColors[b.box - 1] || "#8b93a5";
      var text = document.createElement("span");
      text.textContent = "B" + String(i + 1).padStart(2, "0") + " Box" + b.box +
        " x " + String(b.picks).padStart(3, " ");
      row.appendChild(chip);
      row.appendChild(text);
      host.appendChild(row);
    });
  }

  function showColors() {
    for (var i = 0; i < 4; i++) {
      $("cbox" + (i + 1)).value = designColors[i];
    }
  }

  function saveColors() {
    var body = new URLSearchParams();
    body.append("colors", designColors.map(function (c) {
      return c.replace("#", "");
    }).join(","));
    fetch("/design/colors", { method: "POST", body: body, cache: "no-store" })
      .then(function (r) {
        return r.json().then(function (j) { return { ok: r.ok, j: j }; });
      })
      .then(function (res) {
        setDstate(res.ok ? "Box colours saved." :
          "Colour save failed: " + (res.j.error || "unknown error"),
          res.ok ? "ok" : "err");
      })
      .catch(function () {
        setDstate("Offline \u2014 box colours not saved.", "err");
      });
  }

  function setDstate(text, kind) {
    var el = $("dstate");
    el.className = "note" + (kind ? " " + kind : "");
    el.textContent = text;
  }

  function showDesignSource(id) {
    $("dsrcUser").setAttribute("aria-pressed", id === 0 ? "true" : "false");
    $("dsrcFactory").setAttribute("aria-pressed", id === 1 ? "true" : "false");
  }

  function setDesignSource(source) {
    var factory = source === "FACTORY";
    var showing = $("dsrcFactory").getAttribute("aria-pressed") === "true";
    if (factory === showing) return;
    if (!window.confirm(factory ?
      "Switch to the factory design? The running pattern is replaced and the pick resets to 1." :
      "Switch to the stored design? The running pattern is replaced and the pick resets to 1."))
      return;
    var body = new URLSearchParams();
    body.append("source", factory ? "factory" : "user");
    fetch("/design/source", { method: "POST", body: body, cache: "no-store" })
      .then(function (r) {
        return r.json().then(function (j) { return { ok: r.ok, j: j }; });
      })
      .then(function (res) {
        if (!res.ok) {
          setDstate("Rejected: " + (res.j.error || "unknown error"), "err");
          return;
        }
        if (res.j.queued === true) {
          setDstate("Queued \u2014 waiting for the machine loop\u2026");
          designTimer = setTimeout(loadDesign, 700);
        } else {
          setDstate("Source already set.", "ok");
          loadDesign();
        }
      })
      .catch(function () {
        setDstate("Offline \u2014 source not changed.", "err");
      });
  }

  /* ---- Designs page: NVS slots ---- */
  var dsItems = [];
  var dsSel = null;
  var dsNext = -1;

  function dsNote(text, kind) {
    var el = $("dsstate");
    el.className = "note" + (kind ? " " + kind : "");
    el.textContent = text || "";
  }

  function dsFind(slot) {
    for (var i = 0; i < dsItems.length; i++)
      if (dsItems[i].slot === slot) return dsItems[i];
    return null;
  }

  function dsPost(path, params) {
    var body = new URLSearchParams();
    Object.keys(params).forEach(function (k) { body.append(k, params[k]); });
    return fetch(path, { method: "POST", body: body, cache: "no-store" })
      .then(function (r) {
        return r.json().then(function (j) { return { ok: r.ok, j: j }; });
      });
  }

  function dsSelect(slot) {
    dsSel = slot;
    var item = slot === null ? null : dsFind(slot);
    var nameLocked = !item || item.slot <= 0;
    $("dssel").textContent = item ? item.name : "\u2014";
    $("dsname").value = nameLocked ? "" : item.name;
    $("dsren").disabled = nameLocked;
    $("dscsv").disabled = !item || !item.stored;
    $("dsdel").disabled = !item || item.slot <= 0;
    $("dsuse").disabled = !item || item.active;
    renderDsList();
  }

  function renderDsList() {
    var host = $("dslist");
    host.textContent = "";
    if (!dsItems.length) {
      host.textContent = "\u2014";
      return;
    }
    dsItems.forEach(function (d) {
      var row = document.createElement("button");
      row.type = "button";
      row.className = "row";
      var num = document.createElement("span");
      num.className = "num";
      num.textContent = d.slot < 0 ? "F" : String(d.slot);
      var label = document.createElement("b");
      label.textContent = d.name;
      var meta = document.createElement("em");
      meta.className = "chev";
      var bits = [];
      if (d.active) bits.push("ACTIVE");
      bits.push(d.stored ? d.blocks + " blk \u00b7 " + d.picks + " picks" :
        (d.slot < 0 ? "built-in" : "empty"));
      meta.textContent = bits.join(" \u00b7 ");
      if (d.slot === dsSel) row.style.borderColor = "var(--accent)";
      row.appendChild(num);
      row.appendChild(label);
      row.appendChild(meta);
      row.addEventListener("click", function () { dsSelect(d.slot); });
      host.appendChild(row);
    });
  }

  function loadDesigns() {
    getJSON("/designs").then(function (r) {
      setConn(true);
      dsItems = r.designs || [];
      dsNext = typeof r.next_slot === "number" ? r.next_slot : -1;
      var stored = 0;
      var activeSlot = null;
      dsItems.forEach(function (d) {
        if (d.stored) stored++;
        if (d.active) activeSlot = d.slot;
      });
      var usable = Math.max(0, (r.available || 0) - (r.reserve || 0));
      var freeKb = typeof r.available === "number" ?
        Math.round(usable * 32 / 1024) : "\u2014";
      dsNote(stored + " stored \u00b7 " + freeKb + " KB free" +
        (dsNext >= 0 ? " \u00b7 next slot " + dsNext : " \u00b7 no free slot"));
      var keep = dsSel === null ? null : dsFind(dsSel);
      dsSelect(keep ? dsSel : activeSlot);
    }).catch(function () {
      setConn(false);
      dsNote("Offline \u2014 design list not loaded.", "err");
    });
  }

  function dsUse() {
    var item = dsFind(dsSel);
    if (!item) return;
    dsNote("Switching\u2026");
    dsPost("/design/source", { source: item.source }).then(function (res) {
      if (!res.ok) {
        dsNote("Rejected: " + (res.j.error || "unknown error"), "err");
        return;
      }
      dsNote("Queued \u2014 the machine applies it on its next idle pass.");
      setTimeout(function () {
        loadDesigns();
        loadDesign();
      }, 700);
    }).catch(function () {
      dsNote("Offline \u2014 design not switched.", "err");
    });
  }

  function dsRename() {
    if (dsSel === null) return;
    dsPost("/designs/rename", { slot: dsSel, name: $("dsname").value }).then(function (res) {
      if (!res.ok) {
        dsNote("Rename failed: " + (res.j.error || "unknown error"), "err");
        return;
      }
      dsNote("Name saved.", "ok");
      loadDesigns();
    }).catch(function () {
      dsNote("Offline \u2014 name not saved.", "err");
    });
  }

  function dsAdd() {
    var name = $("dsname").value.trim();
    if (!name) name = "Design " + (dsNext >= 0 ? dsNext : "");
    dsNote("Saving\u2026");
    dsPost("/designs/add", { name: name }).then(function (res) {
      if (!res.ok) {
        dsNote("Add failed: " + (res.j.error || "unknown error"), "err");
        return;
      }
      dsNote("Saved to slot " + res.j.slot + ".", "ok");
      dsSel = res.j.slot;
      $("dsname").value = "";
      loadDesigns();
    }).catch(function () {
      dsNote("Offline \u2014 design not saved.", "err");
    });
  }

  function dsDelete() {
    var item = dsFind(dsSel);
    if (!item) return;
    if (!window.confirm("Delete \"" + item.name + "\" from flash? This cannot be undone."))
      return;
    dsPost("/designs/delete", { slot: item.slot }).then(function (res) {
      if (!res.ok) {
        dsNote("Delete failed: " + (res.j.error || "unknown error"), "err");
        return;
      }
      dsSel = null;
      dsNote("Deleted.", "ok");
      loadDesigns();
    }).catch(function () {
      dsNote("Offline \u2014 nothing deleted.", "err");
    });
  }

  function designStatus(r) {
    var last = r.last || {};
    var age = Math.round((last.age_ms || 0) / 1000);
    if (r.pending === true)
      return ["In RAM \u2014 waiting for the machine loop to save it."];
    if (last.state === "ok")
      return ["New design stored in flash (" + age + " s ago).", "ok"];
    if (last.state === "flash_failed")
      return ["Applied in RAM but NOT stored in flash (" + age + " s ago).", "err"];
    if (last.state === "dropped")
      return ["Last save: dropped because the machine was moving.", "warn"];
    return [""];
  }

  function loadDesign() {
    if (designTimer) {
      clearTimeout(designTimer);
      designTimer = 0;
    }
    getJSON("/design").then(function (r) {
      setConn(true);
      designBlocks = r.blocks || [];
      designColors = (Array.isArray(r.colors) && r.colors.length === 4 ?
        r.colors : DESIGN_COLORS_DEFAULT).map(function (c) {
        return String(c).toLowerCase();
      });
      renderDesignRows();
      showColors();
      showDesignSource(r.source_id);
      $("dname").textContent = r.source_name || "\u2014";
      $("dtotal").textContent =
        (typeof r.total === "number" ? r.total : "\u2014") + " picks / " +
        (typeof r.count === "number" ? r.count : "\u2014") + " blocks";
      if (typeof r.max_blocks === "number" && typeof r.max_picks === "number")
        $("dlim").textContent =
          r.max_blocks + " blocks and " + r.max_picks + " picks";
      var awaiting = r.pending === true;
      if (awaiting)
        designTimer = setTimeout(loadDesign, 500);
      if (!awaiting) {
        $("designtext").value = designBlocks.map(function (b) {
          return b.box + "," + b.picks;
        }).join("\n");
      }
      setDstate.apply(null, designStatus(r));
    }).catch(function () {
      setConn(false);
    });
  }

  function saveDesign() {
    var btn = $("dsave");
    btn.disabled = true;
    btn.textContent = "Saving\u2026";
    var body = new URLSearchParams();
    body.append("blocks", $("designtext").value);
    fetch("/design", { method: "POST", body: body, cache: "no-store" })
      .then(function (r) {
        return r.json().then(function (j) { return { ok: r.ok, j: j }; });
      })
      .then(function (res) {
        if (res.ok) {
          setDstate("Queued \u2014 waiting for the machine loop\u2026");
          setTimeout(loadDesign, 700);
        } else {
          setDstate("Rejected: " + (res.j.error || "unknown error"), "err");
        }
      })
      .catch(function () {
        setDstate("Offline \u2014 design not saved.", "err");
      })
      .then(function () {
        btn.disabled = false;
        btn.textContent = "Save design";
      });
  }

  function go(name) {
    if (PAGES.indexOf(name) < 0) name = "running";
    for (var i = 0; i < PAGES.length; i++) {
      $("page-" + PAGES[i]).classList.toggle("hidden", PAGES[i] !== name);
    }
    if (name === "current" || name === "new") loadDesign();
    if (name === "designs") loadDesigns();
    if (name === "firmware" || name === "wifi") pollInfo();
    if (name === "log") pollLogs();
    window.scrollTo(0, 0);
  }

  document.addEventListener("click", function (e) {
    var node = e.target;
    while (node && node !== document) {
      if (node.hasAttribute && node.hasAttribute("data-go")) {
        go(node.getAttribute("data-go"));
        return;
      }
      node = node.parentNode;
    }
  });

  var CMD_NOTE_DEFAULT = $("cmdnote").textContent;
  var cmdNoteTimer = 0;
  function cmdNote(text) {
    $("cmdnote").textContent = text;
    if (cmdNoteTimer) clearTimeout(cmdNoteTimer);
    cmdNoteTimer = setTimeout(function () {
      $("cmdnote").textContent = CMD_NOTE_DEFAULT;
    }, 4000);
  }

  function sendCommand(cmd, pick) {
    var url = "/command?cmd=" + encodeURIComponent(cmd);
    if (pick) url += "&pick=" + pick;
    fetch(url, {
      method: "POST",
      cache: "no-store"
    })
      .then(function (r) {
        return r.json().then(function (j) { return { ok: r.ok, j: j }; });
      })
      .then(function (res) {
        if (res.ok) {
          cmdNote(cmd === "pick_at" ? "Jumping to pick " + pick + "." : "Key sent.");
        } else {
          cmdNote(res.j.error || "Rejected.");
        }
        pollStatus();
      })
      .catch(function () {
        setConn(false);
        cmdNote("Could not reach the panel.");
      });
  }

  document.addEventListener("click", function (e) {
    var node = e.target;
    while (node && node !== document) {
      if (node.hasAttribute && node.hasAttribute("data-cmd")) {
        sendCommand(node.getAttribute("data-cmd"));
        return;
      }
      node = node.parentNode;
    }
  });

  $("pickgobtn").addEventListener("click", function () {
    var pick = parseInt($("pickgo").value, 10);
    if (!pick || pick < 1) {
      cmdNote("Type a pick number first.");
      return;
    }
    sendCommand("pick_at", pick);
  });

  $("pickgo").addEventListener("keydown", function (e) {
    if (e.key === "Enter") {
      e.preventDefault();
      $("pickgobtn").click();
    }
  });

  function setTheme(name) {
    document.body.setAttribute("data-theme", name);
    $("thLight").setAttribute("aria-pressed", name === "light" ? "true" : "false");
    $("thDark").setAttribute("aria-pressed", name === "dark" ? "true" : "false");
    var meta = document.querySelector('meta[name="theme-color"]');
    if (meta)
      meta.setAttribute("content", name === "dark" ? "#1c1c1e" : "#f2f2f7");
    try { localStorage.setItem("theme", name); } catch (err) {}
  }

  $("thLight").addEventListener("click", function () { setTheme("light"); });
  $("thDark").addEventListener("click", function () { setTheme("dark"); });

  $("scanbtn").addEventListener("click", function () {
    var btn = $("scanbtn");
    var box = $("nets");
    btn.disabled = true;
    btn.textContent = "Scanning\u2026";
    box.textContent = "";
    $("joinbox").classList.add("hidden");
    getJSON("/scan").then(function (nets) {
      nets.sort(function (a, b) { return b.rssi - a.rssi; });
      if (!nets.length) {
        box.textContent = "No networks found.";
        return;
      }
      nets.forEach(function (n) {
        var row = document.createElement("button");
        row.type = "button";
        row.className = "net";
        var name = document.createElement("span");
        name.textContent = n.ssid;
        var sig = document.createElement("b");
        sig.textContent = n.rssi + " dBm";
        row.appendChild(name);
        row.appendChild(sig);
        row.addEventListener("click", function () {
          joinSsid = n.ssid;
          $("joinnet").textContent = n.ssid;
          $("joinbox").classList.remove("hidden");
          $("pw").focus();
        });
        box.appendChild(row);
      });
    }).catch(function () {
      box.textContent = "Scan failed. Try again.";
    }).then(function () {
      btn.disabled = false;
      btn.textContent = "Scan networks";
    });
  });

  $("savebtn").addEventListener("click", function () {
    if (!joinSsid) return;
    var btn = $("savebtn");
    btn.disabled = true;
    $("wifinote").className = "note";
    $("wifinote").textContent = "Saving\u2026";
    var body = new URLSearchParams();
    body.set("ssid", joinSsid);
    body.set("password", $("pw").value);
    fetch("/save", { method: "POST", body: body }).then(function (r) {
      return r.text().then(function (text) {
        $("wifinote").textContent = text;
        $("wifinote").className = r.ok ? "note" : "note err";
        if (r.ok) {
          btn.textContent = "Restarting\u2026";
          return;
        }
        btn.disabled = false;
      });
    }).catch(function () {
      $("wifinote").textContent = "Save failed. Check the connection and try again.";
      $("wifinote").className = "note err";
      btn.disabled = false;
    });
  });

  $("wifireset").addEventListener("click", function () {
    if (!window.confirm("Forget the saved Wi-Fi network and restart the drop box?")) return;
    var btn = $("wifireset");
    btn.disabled = true;
    btn.textContent = "Resetting\u2026";
    $("resetnote").className = "note";
    $("resetnote").textContent = "Resetting\u2026";
    fetch("/wifi/reset", { method: "POST" }).then(function (r) {
      return r.text();
    }).then(function (text) {
      $("resetnote").textContent = text;
      btn.textContent = "Restarting\u2026";
    }).catch(function () {
      $("resetnote").textContent = "Reset sent. The drop box is restarting into setup mode.";
      btn.textContent = "Restarting\u2026";
    });
  });

  $("fwbtn").addEventListener("click", function () {
    var file = $("fwfile").files[0];
    var btn = $("fwbtn");
    var note = $("fwnote");
    if (!file) {
      note.textContent = "Choose a .bin firmware file first.";
      note.className = "note warn";
      return;
    }
    if (!window.confirm("Upload " + file.name + " and restart the drop box?")) return;

    busy = true;
    btn.disabled = true;
    note.className = "note";
    note.textContent = "Uploading\u2026";
    $("fwbar").style.width = "0%";

    var xhr = new XMLHttpRequest();
    xhr.open("POST", "/update");
    xhr.upload.addEventListener("progress", function (e) {
      if (!e.lengthComputable) return;
      var pct = Math.round((e.loaded * 100) / e.total);
      $("fwbar").style.width = pct + "%";
      note.textContent = "Uploading " + pct + "%";
    });
    xhr.addEventListener("load", function () {
      busy = false;
      btn.disabled = false;
      if (xhr.status === 200) {
        $("fwbar").style.width = "100%";
        note.textContent = "Update written and verified. The drop box is restarting\u2026";
        setTimeout(function () { location.reload(); }, 15000);
      } else {
        $("fwbar").style.width = "0%";
        note.textContent = "Update failed: " + (xhr.responseText || ("HTTP " + xhr.status));
        note.className = "note err";
      }
    });
    xhr.addEventListener("error", function () {
      busy = false;
      btn.disabled = false;
      $("fwbar").style.width = "0%";
      note.textContent = "Upload interrupted. The drop box was not updated.";
      note.className = "note err";
    });
    var data = new FormData();
    data.append("firmware", file);
    xhr.send(data);
  });

  for (var ci = 1; ci <= 4; ci++) {
    $("cbox" + ci).addEventListener("change", (function (index) {
      return function (e) {
        designColors[index] = e.target.value.toLowerCase();
        renderDesignRows();
        saveColors();
      };
    })(ci - 1));
  }

  $("dreload").addEventListener("click", loadDesign);
  $("dsave").addEventListener("click", saveDesign);
  $("dsrcUser").addEventListener("click", function () {
    setDesignSource("USER");
  });
  $("dsrcFactory").addEventListener("click", function () {
    setDesignSource("FACTORY");
  });

  $("dsuse").addEventListener("click", dsUse);
  $("dsren").addEventListener("click", dsRename);
  $("dsadd").addEventListener("click", dsAdd);
  $("dsdel").addEventListener("click", dsDelete);
  $("dscsv").addEventListener("click", function () {
    if (dsSel !== null && dsSel >= 0)
      window.location.href = "/designs/download?slot=" + dsSel;
  });

  var theme = null;
  try { theme = localStorage.getItem("theme"); } catch (err) {}
  if (theme !== "light" && theme !== "dark")
    theme = window.matchMedia && window.matchMedia("(prefers-color-scheme: dark)").matches ? "dark" : "light";
  setTheme(theme);

  loadDesign();
  pollStatus();
  pollInfo();
  setInterval(pollStatus, 500);
  setInterval(pollInfo, 5000);
  setInterval(pollLogs, 1500);
})();
</script>
</body>
</html>
)rawliteral";
