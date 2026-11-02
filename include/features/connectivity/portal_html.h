// The web page served by wifi_portal.cpp at "/".
// Scope: machine status, firmware update (OTA), Wi-Fi setup. Those are the endpoints this build
// actually implements: /running, /info, /scan, /save, /update. /menu, /command, /link and /logs are
// stubs in this firmware, so the page does not offer File Manager, controls or the link monitor.
// Network names come from outside, so they are always written with textContent (never innerHTML):
// an SSID like <img onerror=...> must show as text, not run as code.
// Everything (CSS, JS) is inside this page: a phone on the drop box's own access point has no internet.
#pragma once

static const char PORTAL_HTML[] = R"rawliteral(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<meta name="theme-color" content="#0f1115">
<title>TilT Loom Drop Box</title>
<style>
:root {
  --bg: #0f1115;
  --card: #171a21;
  --line: #262b36;
  --text: #e6e8ee;
  --muted: #8b93a5;
  --ok: #2fa36b;
  --warn: #d08a2c;
  --err: #c94f4f;
  --accent: #3d7bd6;
}
* { box-sizing: border-box; }
html, body { margin: 0; padding: 0; }
body {
  background: var(--bg);
  color: var(--text);
  font: 16px/1.45 system-ui, -apple-system, "Segoe UI", Roboto, sans-serif;
  padding: env(safe-area-inset-top) env(safe-area-inset-right) env(safe-area-inset-bottom) env(safe-area-inset-left);
}
header {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 12px;
  padding: 16px;
  max-width: 640px;
  margin: 0 auto;
}
header h1 { margin: 0; font-size: 1.15rem; font-weight: 650; letter-spacing: .2px; }
header h1 span { color: var(--muted); font-weight: 500; }
.pill {
  font-size: .75rem;
  font-weight: 700;
  letter-spacing: .08em;
  padding: 6px 10px;
  border-radius: 999px;
  border: 1px solid var(--line);
  color: var(--muted);
  white-space: nowrap;
}
.pill.on { color: #d8f5e5; background: rgba(47,163,107,.16); border-color: rgba(47,163,107,.5); }
.pill.off { color: #f6d6d6; background: rgba(201,79,79,.14); border-color: rgba(201,79,79,.45); }
main { max-width: 640px; margin: 0 auto; padding: 0 16px 24px; display: grid; gap: 14px; }
.card {
  background: var(--card);
  border: 1px solid var(--line);
  border-radius: 14px;
  padding: 16px;
}
.card h2 {
  margin: 0 0 12px;
  font-size: .8rem;
  text-transform: uppercase;
  letter-spacing: .1em;
  color: var(--muted);
}
.state-row { display: flex; align-items: center; gap: 16px; margin-bottom: 14px; }
.state {
  font-size: 1.7rem;
  font-weight: 750;
  letter-spacing: .02em;
  line-height: 1.1;
  min-width: 150px;
}
.state.run { color: var(--ok); }
.state.stop { color: var(--muted); }
.lcd {
  background: #0b0e13;
  border: 1px solid var(--line);
  border-radius: 10px;
  padding: 12px 14px;
  margin-bottom: 12px;
  font: 600 .95rem/1.6 ui-monospace, "Cascadia Mono", Consolas, monospace;
  letter-spacing: .06em;
  font-variant-numeric: tabular-nums;
  white-space: pre;
  overflow-x: auto;
}
.lcd-row { display: flex; justify-content: space-between; gap: 12px; }
.kv { display: flex; justify-content: space-between; gap: 16px; padding: 7px 0; border-top: 1px solid var(--line); }
.kv:first-of-type { border-top: 0; }
.kv span { color: var(--muted); }
.kv b { font-weight: 600; text-align: right; overflow-wrap: anywhere; }
.grid2 { display: grid; grid-template-columns: repeat(2, 1fr); gap: 10px; margin: 12px 0; }
.grid2 div {
  background: #12151c;
  border: 1px solid var(--line);
  border-radius: 10px;
  padding: 10px;
  display: grid;
  gap: 4px;
  text-align: center;
}
.grid2 span { color: var(--muted); font-size: .75rem; }
.grid2 b { font-size: 1rem; font-variant-numeric: tabular-nums; }
button {
  font: inherit;
  font-weight: 600;
  color: var(--text);
  background: #1e2430;
  border: 1px solid var(--line);
  border-radius: 10px;
  min-height: 46px;
  padding: 10px 14px;
  cursor: pointer;
  -webkit-tap-highlight-color: transparent;
}
button:active { background: #273040; }
button:disabled { opacity: .5; cursor: default; }
button.primary { background: var(--accent); border-color: var(--accent); color: #fff; }
button.primary:active { background: #356cbd; }
input[type="password"], input[type="file"] {
  width: 100%;
  font: inherit;
  color: var(--text);
  background: #12151c;
  border: 1px solid var(--line);
  border-radius: 10px;
  min-height: 46px;
  padding: 10px 12px;
  margin: 10px 0;
}
input[type="file"] { padding: 10px; }
input::placeholder { color: #5f6779; }
textarea {
  width: 100%;
  min-height: 130px;
  font: .9rem/1.6 ui-monospace, "Cascadia Mono", Consolas, monospace;
  color: var(--text);
  background: #12151c;
  border: 1px solid var(--line);
  border-radius: 10px;
  padding: 10px 12px;
  margin: 10px 0 0;
  resize: vertical;
}
.design-list {
  background: #0b0e13;
  border: 1px solid var(--line);
  border-radius: 10px;
  padding: 10px 12px;
  margin-bottom: 12px;
  font: .85rem/1.55 ui-monospace, "Cascadia Mono", Consolas, monospace;
  overflow-x: auto;
}
.design-row { display: flex; align-items: center; gap: 8px; }
.design-row span { white-space: pre; }
.chip {
  width: 14px;
  height: 14px;
  border-radius: 4px;
  border: 1px solid var(--line);
  flex: 0 0 auto;
}
.palette { display: grid; grid-template-columns: repeat(4, 1fr); gap: 8px; margin: 0 0 12px; }
.palette label { display: grid; gap: 6px; font-size: .72rem; color: var(--muted); }
.palette input[type="color"] {
  width: 100%;
  height: 34px;
  min-height: 34px;
  padding: 2px;
  margin: 0;
  border: 1px solid var(--line);
  border-radius: 8px;
  background: #12151c;
}
.stack { display: grid; gap: 10px; margin-top: 12px; }
.bar { height: 8px; border-radius: 999px; background: #12151c; border: 1px solid var(--line); overflow: hidden; margin-top: 12px; }
.bar i { display: block; height: 100%; width: 0; background: var(--accent); transition: width .15s linear; }
.note { color: var(--muted); font-size: .85rem; margin: 10px 0 0; }
.note.warn { color: var(--warn); }
.note.err { color: var(--err); }
.nets { display: grid; gap: 8px; margin-top: 12px; }
.net {
  display: flex;
  justify-content: space-between;
  align-items: center;
  gap: 12px;
  text-align: left;
  background: #12151c;
}
.net span { overflow-wrap: anywhere; }
.net b { color: var(--muted); font-variant-numeric: tabular-nums; white-space: nowrap; }
.hidden { display: none; }
footer { max-width: 640px; margin: 0 auto; padding: 0 16px 28px; color: #5f6779; font-size: .8rem; }
@media (max-width: 420px) {
  .state-row { flex-direction: column; align-items: flex-start; gap: 8px; }
  .state { min-width: 0; }
  .palette { grid-template-columns: repeat(2, 1fr); }
}
</style>
</head>
<body>
<header>
  <h1>TilT Loom <span>Drop Box</span></h1>
  <div id="conn" class="pill off">OFFLINE</div>
</header>

<main>
  <section class="card" aria-labelledby="status-h">
    <h2 id="status-h">Machine status</h2>
    <div class="state-row">
      <div id="state" class="state stop">—</div>
    </div>
    <div class="lcd" aria-label="Running screen">
      <div class="lcd-row"><span id="lcdbox">BOX —</span><span>R*</span></div>
      <div id="lcdset">SET  —/—</div>
      <div id="lcdpick">PICK —/—</div>
      <div id="lcdnext">NEXT BOX — : —</div>
    </div>
    <div class="grid2">
      <div><span>Router RSSI</span><b id="rssi">—</b></div>
      <div><span>Poll</span><b id="poll">—</b></div>
    </div>
    <div class="kv"><span>Pattern size</span><b id="size">—</b></div>
  </section>

  <section class="card" aria-labelledby="design-h">
    <h2 id="design-h">Design</h2>
    <div id="designlist" class="design-list">—</div>
    <div class="kv"><span>Totals</span><b id="dtotal">—</b></div>
    <div class="palette">
      <label>Box 1<input type="color" id="cbox1" value="#e05252" aria-label="Box 1 colour"></label>
      <label>Box 2<input type="color" id="cbox2" value="#e0a52c" aria-label="Box 2 colour"></label>
      <label>Box 3<input type="color" id="cbox3" value="#3d7bd6" aria-label="Box 3 colour"></label>
      <label>Box 4<input type="color" id="cbox4" value="#2fa36b" aria-label="Box 4 colour"></label>
    </div>
    <textarea id="designtext" spellcheck="false" autocapitalize="off" aria-label="Design blocks, one box,picks per line"></textarea>
    <div class="stack">
      <button id="dreload" type="button">Load current</button>
      <button id="dsave" class="primary" type="button">Save design</button>
    </div>
    <p class="note" id="dstate"></p>
    <p class="note">One block per line: box,picks (box 1–4, max 100 blocks and 512 picks). Saving rewrites flash, rebuilds the pattern and resets to pick 1. Stop the machine before saving.</p>
  </section>

  <section class="card" aria-labelledby="fw-h">
    <h2 id="fw-h">Firmware</h2>
    <div class="kv"><span>Build</span><b id="build">—</b></div>
    <div class="kv"><span>Slot</span><b id="slot">—</b></div>
    <div class="kv"><span>State</span><b id="fwstate">—</b></div>
    <div class="kv"><span>Free heap</span><b id="heap">—</b></div>
    <div class="kv"><span>PSRAM</span><b id="psram">—</b></div>
    <div class="stack">
      <input type="file" id="fwfile" accept=".bin,application/octet-stream" aria-label="Firmware file">
      <button id="fwbtn" class="primary" type="button">Upload firmware</button>
    </div>
    <div class="bar" aria-hidden="true"><i id="fwbar"></i></div>
    <p class="note" id="fwnote">Keep the loom stopped and powered during the update. The drop box restarts by itself when the upload is written and verified.</p>
  </section>

  <section class="card" aria-labelledby="wifi-h">
    <h2 id="wifi-h">Wi-Fi</h2>
    <div class="kv"><span>Access point</span><b id="apip">http://192.168.4.1</b></div>
    <div class="kv"><span>Joined network</span><b id="wifi">—</b></div>
    <div class="kv"><span>Device IP</span><b id="ip">—</b></div>
    <div class="stack">
      <button id="scanbtn" type="button">Scan networks</button>
    </div>
    <div id="nets" class="nets" aria-live="polite"></div>
    <div id="joinbox" class="hidden">
      <div class="kv" style="margin-top:12px"><span>Network</span><b id="joinnet">—</b></div>
      <input id="pw" type="password" placeholder="Password (leave empty if open)" autocomplete="off" autocapitalize="off" spellcheck="false">
      <button id="savebtn" class="primary" type="button">Save and restart</button>
    </div>
    <p class="note" id="wifinote">Saving makes the drop box restart and join the chosen network. The access point stays available.</p>
  </section>
</main>

<footer>PowerLoom Drop Box · Wi-Fi setup and firmware update</footer>

<script>
(function () {
  "use strict";

  var $ = function (id) { return document.getElementById(id); };
  var joinSsid = "";
  var busy = false;
  var statusInflight = false;
  var designQueuedAt = 0;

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
    if (typeof value !== "number") return "  \u2014";
    return String(value).padStart(3, " ");
  }

  function plain(value) {
    return typeof value === "number" ? String(value) : "\u2014";
  }

  function pollStatus() {
    if (busy || statusInflight) return;
    statusInflight = true;
    getJSON("/running").then(function (r) {
      setConn(true);
      var running = r.running === true;
      var jam = r.jam === true;
      var st = $("state");
      st.textContent = jam ? "JAM" : running ? "RUNNING" : "STOPPED";
      st.className = "state " + (running ? "run" : "stop");
      var col = (r.col && r.col[0]) || {};
      $("lcdbox").textContent = "BOX " + plain(r.box);
      $("lcdset").textContent =
        "SET  " + num3(r.set_pos) + "/" + num3(r.set_len);
      $("lcdpick").textContent =
        "PICK " + num3(col.pick) + "/" + num3(col.total);
      $("lcdnext").textContent =
        "NEXT BOX " + plain(r.next_box) + " : " + plain(r.next_len);
      $("rssi").textContent = dBm(r.router_rssi);
      $("poll").textContent =
        typeof r.poll_ms === "number" ? r.poll_ms + " ms" : "\u2014";
      $("size").textContent =
        (typeof r.nr === "number" ? r.nr : "\u2014") + " rows \u00d7 " +
        (typeof r.nc === "number" ? r.nc : "\u2014") + " cols";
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
      $("psram").textContent = i.freePsram ? kb(i.freePsram) : "disabled";
      $("wifi").textContent = i.sta ? (i.ssid || "joined") + " (" + dBm(i.rssi) + ")" : "not joined";
      $("ip").textContent = i.sta ? (i.ip || "\u2014") : "192.168.4.1 (access point)";
    }).catch(function () {
      setConn(false);
    });
  }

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
        $("dstate").textContent = res.ok ? "Box colours saved." :
          "Colour save failed: " + (res.j.error || "unknown error");
      })
      .catch(function () {
        $("dstate").textContent = "Offline \u2014 box colours not saved.";
      });
  }

  function designStatus(r) {
    var last = r.last || {};
    var age = Math.round((last.age_ms || 0) / 1000);
    if (last.state === "ok") return "Last save: applied " + age + " s ago.";
    if (last.state === "flash_failed")
      return "Last save: FLASH SAVE FAILED " + age + " s ago.";
    if (last.state === "dropped")
      return "Last save: dropped because the machine was moving.";
    return "";
  }

  function loadDesign() {
    getJSON("/design").then(function (r) {
      setConn(true);
      designBlocks = r.blocks || [];
      designColors = (Array.isArray(r.colors) && r.colors.length === 4 ?
        r.colors : DESIGN_COLORS_DEFAULT).map(function (c) {
        return String(c).toLowerCase();
      });
      renderDesignRows();
      showColors();
      $("dtotal").textContent =
        (typeof r.total === "number" ? r.total : "\u2014") + " picks / " +
        (typeof r.count === "number" ? r.count : "\u2014") + " blocks";
      var state = designStatus(r);
      var awaiting = false;
      if (state) {
        designQueuedAt = 0;
      } else if (designQueuedAt) {
        if (Date.now() - designQueuedAt < 10000) {
          awaiting = true;
          state = "Queued \u2014 not applied yet; the machine loop has not run it.";
          setTimeout(loadDesign, 1000);
        } else {
          state = "Save was not applied \u2014 the machine loop did not run it.";
          designQueuedAt = 0;
        }
      }
      if (!awaiting) {
        $("designtext").value = designBlocks.map(function (b) {
          return b.box + "," + b.picks;
        }).join("\n");
      }
      $("dstate").textContent = state;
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
          designQueuedAt = Date.now();
          $("dstate").textContent =
            "Queued \u2014 waiting for the machine loop\u2026";
          setTimeout(loadDesign, 700);
        } else {
          $("dstate").textContent =
            "Rejected: " + (res.j.error || "unknown error");
        }
      })
      .catch(function () {
        $("dstate").textContent = "Offline \u2014 design not saved.";
      })
      .then(function () {
        btn.disabled = false;
        btn.textContent = "Save design";
      });
  }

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

  loadDesign();
  pollStatus();
  pollInfo();
  setInterval(pollStatus, 500);
  setInterval(pollInfo, 5000);
})();
</script>
</body>
</html>
)rawliteral";
