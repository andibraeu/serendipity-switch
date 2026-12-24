#pragma once

static const char INDEX_HTML[] PROGMEM = R"HTML(<!DOCTYPE html>
<html lang="de">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<meta name="robots" content="noindex">
<title>Grobhandtaster</title>
<style>
:root {
  --bg: #14110e;
  --ink: #f4ecdf;
  --dim: #b3a18a;
  --line: #3c332a;
  --amber: #e6a23c;
  --amber-2: #ffd98a;
  --panel: #221c16;
  --bad: #ff7a5c;
}
* { box-sizing: border-box; }
body {
  margin: 0;
  background: radial-gradient(1200px 500px at 10% -10%, #3a2a16, transparent 50%), var(--bg);
  color: var(--ink);
  font: 16px/1.45 "Segoe UI", system-ui, sans-serif;
}
main { max-width: 42rem; margin: 0 auto; padding: 1.3rem 1rem 7rem; }
h1 { font-size: 1.7rem; line-height: 1.1; margin: 0 0 .35rem; letter-spacing: -.03em; }
h2 { font-size: 1rem; margin: 0 0 .2rem; }
.lede, .hint, label { color: var(--dim); }
.lede { margin: 0 0 1rem; }
.panel {
  background: var(--panel);
  border: 1px solid var(--line);
  border-radius: 16px;
  padding: 1rem;
  margin: 0 0 .75rem;
}
.banner {
  border-color: var(--amber);
  color: var(--amber-2);
}
label { display: block; font-size: .82rem; margin: .75rem 0 .3rem; }
input, select {
  width: 100%;
  background: #100e0b;
  color: var(--ink);
  border: 1px solid var(--line);
  border-radius: 10px;
  padding: .7rem .75rem;
  font: inherit;
}
.row { display: flex; gap: .6rem; }
.row > div { flex: 1; }
.prob {
  font-variant-numeric: tabular-nums;
  font-size: 1.8rem;
  margin: .2rem 0;
}
.history {
  font-family: ui-monospace, "Cascadia Code", monospace;
  letter-spacing: .18em;
  font-size: 1.15rem;
  min-height: 1.4em;
  word-break: break-all;
}
.hit { color: var(--amber-2); }
.lock { color: #8d94ff; }
.miss { color: #5a5046; }
button {
  appearance: none;
  border: 0;
  border-radius: 999px;
  padding: .75rem 1rem;
  font: inherit;
  font-weight: 650;
  background: var(--amber);
  color: #1b1206;
  cursor: pointer;
}
button.ghost { background: transparent; color: var(--ink); border: 1px solid var(--line); }
button.tiny { padding: .45rem .7rem; margin: .3rem .3rem 0 0; font-size: .85rem; }
.check { display: flex; gap: .6rem; align-items: center; margin: .55rem 0; color: var(--ink); }
.check input { width: 1.1rem; height: 1.1rem; }
.bar {
  position: fixed; inset: auto 0 0 0;
  display: flex; gap: .5rem;
  padding: .7rem 1rem calc(.75rem + env(safe-area-inset-bottom));
  background: rgba(20, 17, 14, .94);
  border-top: 1px solid var(--line);
}
.bar button { flex: 1; }
.error { color: var(--bad); min-height: 1.2em; margin: .4rem 0 0; }
.ok { color: #c6e27a; }
#funcs { margin-top: .4rem; }
</style>
</head>
<body>
<main>
  <h1>Grobhandtaster</h1>
  <p class="lede">Die meisten Drücke bleiben stumm. Nur ein Treffer schickt eine Aktion an QLC+.</p>
  <p id="banner" class="panel banner" hidden>Einrichtungsmodus. Verbinde dich mit dem offenen WLAN „Grobhand“ und speichere hier das Show-Netz. Beim nächsten Start den Taster nicht gedrückt halten.</p>

  <section class="panel">
    <div id="net" class="prob">…</div>
    <div id="ip" class="hint"></div>
    <div id="qlc" class="hint"></div>
    <p id="last" class="prob" style="font-size:1.25rem">noch kein Druck</p>
    <div id="history" class="history"></div>
    <p id="counts" class="hint"></p>
    <p id="odds" class="hint"></p>
  </section>

  <form id="show">
    <section class="panel">
      <h2>Zufall</h2>
      <label for="prob">Trefferwahrscheinlichkeit in Prozent</label>
      <input id="prob" name="prob" type="number" min="0" max="100" step="0.1" inputmode="decimal" value="5">
      <div class="row">
        <div>
          <label for="lockout_s">Sperre nach Treffer (Sekunden)</label>
          <input id="lockout_s" name="lockout_s" type="number" min="0" max="3600" step="1" value="30">
        </div>
        <div>
          <label for="pity_after">Spätestens nach N Fehlversuchen (0 = aus)</label>
          <input id="pity_after" name="pity_after" type="number" min="0" max="500" step="1" value="0">
        </div>
      </div>
      <p class="hint">Die Sperre gilt nur nach einem Treffer, damit eine Gruppe den Effekt nicht sofort wiederholt.</p>
    </section>

    <section class="panel">
      <h2>QLC+</h2>
      <label for="mode">Was ein Treffer auslöst</label>
      <select id="mode" name="mode">
        <option value="function">Funktion starten</option>
        <option value="pulse">Funktion starten und wieder stoppen</option>
        <option value="widget">Virtual-Console-Button drücken</option>
        <option value="osc">OSC-Taste senden</option>
      </select>
      <div class="row">
        <div>
          <label for="host">Adresse von QLC+</label>
          <input id="host" name="host" autocomplete="off" placeholder="192.168.1.50" spellcheck="false">
        </div>
        <div>
          <label for="port">Web-Port</label>
          <input id="port" name="port" type="number" min="1" max="65535" value="9999">
        </div>
      </div>
      <div class="row">
        <div>
          <label for="qlc_user">Benutzer, nur bei --web-auth</label>
          <input id="qlc_user" name="qlc_user" autocomplete="off">
        </div>
        <div>
          <label for="qlc_pass">Passwort</label>
          <input id="qlc_pass" name="qlc_pass" type="password" autocomplete="new-password" placeholder="leer lassen = behalten">
        </div>
      </div>
      <label class="check"><input type="checkbox" name="clear_qlc_pass" value="1">QLC+-Passwort löschen</label>
      <div id="actBox">
        <label for="actions">Aktions-IDs, kommagetrennt</label>
        <input id="actions" name="actions" inputmode="numeric" placeholder="12, 15, 18" spellcheck="false">
        <p class="hint">Bis zu 16 verschiedene IDs. Bei mehreren IDs wird bei jedem Treffer eine andere genommen. Eine ID mehrfach eintragen erhöht ihre Chance, z. B. 12, 12, 15 (höchstens 32 Einträge). Eine schon laufende Funktion startet QLC+ nicht erneut.</p>
        <div id="loadBox">
          <button type="button" class="ghost tiny" id="loadFns">Funktionen laden</button>
          <button type="button" class="ghost tiny" id="loadWidgets">Widgets laden</button>
          <div id="funcs"></div>
        </div>
      </div>
      <div id="oscBox">
        <div class="row">
          <div>
            <label for="osc_path">OSC-Pfad</label>
            <input id="osc_path" name="osc_path" value="/grobhand/hit" spellcheck="false">
          </div>
          <div>
            <label for="osc_port">OSC-Port</label>
            <input id="osc_port" name="osc_port" type="number" min="1" max="65535" value="7700">
          </div>
        </div>
        <p class="hint">Universe 1 hört in QLC+ auf UDP 7700. Im Eingangsprofil den Assistenten laufen lassen und hier „Test“ drücken.</p>
        <p class="hint">Mit Aktions-IDs geht ein Treffer an Pfad/ID, bei /retro/aktion und 1, 2, 3 also an /retro/aktion/1 bis /3. Ohne IDs an den Pfad selbst.</p>
      </div>
      <label for="miss_action">Nieten-Aktion, eine ID</label>
      <input id="miss_action" name="miss_action" inputmode="numeric" placeholder="leer = Stille" spellcheck="false">
      <p class="hint">Wird bei jedem Druck ohne Treffer ausgelöst, genauso wie eine Treffer-Aktion (bei OSC also an Pfad/ID). Während der Sperrzeit nach einem Treffer bleibt es still.</p>
      <label for="pulse_ms">Impulsdauer (ms)</label>
      <input id="pulse_ms" name="pulse_ms" type="number" min="30" max="60000" value="200">
      <p class="hint">So lange bleibt ein Button, ein OSC-Wert oder eine Impuls-Funktion aktiv. „Funktion starten“ wartet diese Zeit nicht ab.</p>
    </section>

    <section class="panel">
      <h2>Taster und Lampen</h2>
      <label class="check"><input id="button_nc" type="checkbox" name="button_nc" value="1">Öffner-Kontakt statt Schließer</label>
      <label class="check"><input id="led_diag" type="checkbox" name="led_diag" value="1">Bord-LED bei Treffer und im Einrichtungsmodus</label>
      <label class="check"><input id="led_active_low" type="checkbox" name="led_active_low" value="1">Bord-LED leuchtet bei LOW</label>
      <label class="check"><input id="led_hit" type="checkbox" name="led_hit" value="1">Lampe an GPIO 26 nur beim Treffer</label>
      <label class="check"><input id="led_wifi" type="checkbox" name="led_wifi" value="1" checked>Netz-LED an GPIO 33</label>
      <label class="check"><input id="beep" type="checkbox" name="beep" value="1" checked>Klick bei jedem Druck, GPIO 32</label>
      <label class="check"><input id="beep_passive" type="checkbox" name="beep_passive" value="1">Piezo ohne Elektronik, kurzer Ton statt Schaltsignal</label>
      <p class="hint">Die Power-LED hängt an 3V3 und leuchtet mit der Versorgung. Die Netz-LED leuchtet im Show-Netz (LAN oder WLAN), blinkt beim Verbinden und zuckt bei Verkehr kurz aus. Der Klick kommt bei jedem Druck und klingt immer gleich. Fehlversuche lassen das Licht aus.</p>
    </section>
  </form>

  <form id="wifi">
    <section class="panel">
      <h2>Show-WLAN</h2>
      <label for="ssid">Name</label>
      <input id="ssid" name="ssid" autocomplete="off">
      <label for="wifi_pass">Passwort</label>
      <input id="wifi_pass" name="password" type="password" autocomplete="new-password" placeholder="leer lassen = behalten">
      <label class="check"><input type="checkbox" name="clear_password" value="1">WLAN-Passwort löschen</label>
      <p class="hint">Steckt ein LAN-Kabel mit DHCP, läuft alles darüber und das WLAN bleibt aus. Das WLAN springt ein, sobald das Kabel fehlt.</p>
      <p class="hint">Gastnetze mit Client-Isolation trennen den Taster von QLC+. Beide müssen sich sehen können.</p>
      <button type="submit">WLAN speichern</button>
      <button type="button" class="ghost" id="reset">Werkseinstellungen</button>
    </section>
  </form>
  <p id="error" class="error"></p>
</main>
<div class="bar">
  <button type="button" class="ghost" id="test">Test, immer auslösen</button>
  <button type="submit" form="show" id="save">Speichern</button>
</div>
<script>
const $ = (id) => document.getElementById(id);
let filled = false;

function odds(text) {
  const v = Number(String(text).replace(",", "."));
  if (!Number.isFinite(v) || v <= 0) return "Bei 0 % bleibt jeder Druck stumm.";
  if (v >= 100) return "Bei 100 % löst jeder Druck aus.";
  const n = Math.max(1, Math.round(100 / v));
  return "Im Schnitt etwa 1 von " + n + " Drücken. Punkt ist Stille, Stern ist Treffer, Strich ist Sperre.";
}

function syncMode() {
  const mode = $("mode").value;
  $("oscBox").hidden = mode !== "osc";
  $("loadBox").hidden = mode === "osc";
}
$("mode").addEventListener("change", syncMode);
$("prob").addEventListener("input", () => { $("odds").textContent = odds($("prob").value); });

function fill(s) {
  $("prob").value = s.prob;
  $("lockout_s").value = s.lockout_s;
  $("pity_after").value = s.pity_after;
  $("mode").value = s.mode;
  $("host").value = s.host;
  $("port").value = s.port;
  $("osc_port").value = s.osc_port;
  $("osc_path").value = s.osc_path;
  $("actions").value = s.actions;
  $("miss_action").value = s.miss_action || "";
  $("pulse_ms").value = s.pulse_ms;
  $("qlc_user").value = s.user;
  $("ssid").value = s.ssid;
  $("button_nc").checked = !!s.button_nc;
  $("led_diag").checked = !!s.led_diag;
  $("led_active_low").checked = !!s.led_active_low;
  $("led_hit").checked = !!s.led_hit;
  $("led_wifi").checked = !!s.led_wifi;
  $("beep").checked = !!s.beep;
  $("beep_passive").checked = !!s.beep_passive;
  syncMode();
  $("odds").textContent = odds(s.prob);
}

function renderHistory(text) {
  const el = $("history");
  el.replaceChildren();
  if (!text) {
    el.textContent = "noch kein Druck";
    return;
  }
  for (const ch of text) {
    const span = document.createElement("span");
    span.textContent = ch;
    span.className = ch === "*" ? "hit" : ch === "-" ? "lock" : "miss";
    el.appendChild(span);
  }
}

function renderStatus(s) {
  const online = s.link === "lan" ? "LAN" : (s.ssid || "im WLAN");
  const netName = {ap: "Einrichtung", joining: "verbinde …", online: online}[s.net] || s.net;
  $("net").textContent = netName;
  const lan = s.net === "ap" && s.lan_ip ? "  ·  LAN http://" + s.lan_ip : "";
  $("ip").textContent = s.ip ? ("Seite unter http://" + s.ip + "  ·  grobhand.local" + lan) : "";
  $("qlc").textContent = s.mode === "osc"
    ? ("OSC nach " + (s.host || "—") + ":" + s.osc_port)
    : ("QLC+ " + (s.qlc ? "verbunden" : "nicht verbunden") + (s.host ? " · " + s.host : ""));
  $("last").textContent = s.last || "noch kein Druck";
  renderHistory(s.history);
  $("counts").textContent = "seit Start: " + s.presses + " Drücke, " + s.hits + " Treffer, " +
    s.misses + " still, " + s.locked + " gesperrt, " + s.failures + " nicht gesendet" +
    (s.streak ? " · Fehlversuche in Folge: " + s.streak : "");
  $("banner").hidden = s.net !== "ap";
  if (!filled) {
    fill(s);
    filled = true;
  }
}

async function tick() {
  try {
    const res = await fetch("/api/status", {cache: "no-store"});
    renderStatus(await res.json());
  } catch (err) {
    $("net").textContent = "keine Verbindung zum Taster";
  }
}

async function readError(res) {
  try {
    const body = await res.json();
    return body.error || ("Fehler " + res.status);
  } catch (err) {
    return "Fehler " + res.status;
  }
}

$("show").addEventListener("submit", async (ev) => {
  ev.preventDefault();
  $("error").textContent = "speichere …";
  $("error").className = "hint";
  const res = await fetch("/api/show", {method: "POST", body: new URLSearchParams(new FormData(ev.target))});
  if (!res.ok) {
    $("error").className = "error";
    $("error").textContent = await readError(res);
    return;
  }
  $("error").className = "ok";
  $("error").textContent = "gespeichert";
  $("qlc_pass").value = "";
  filled = false;
  tick();
});

$("wifi").addEventListener("submit", async (ev) => {
  ev.preventDefault();
  $("error").textContent = "WLAN wird übernommen …";
  $("error").className = "hint";
  const res = await fetch("/api/wifi", {method: "POST", body: new URLSearchParams(new FormData(ev.target))});
  if (!res.ok) {
    $("error").className = "error";
    $("error").textContent = await readError(res);
    return;
  }
  $("error").className = "ok";
  $("error").textContent = "WLAN gespeichert. Die Seite wechselt gleich die Adresse.";
});

$("test").addEventListener("click", async () => {
  const res = await fetch("/api/test", {method: "POST"});
  $("error").className = res.ok ? "ok" : "error";
  $("error").textContent = res.ok ? "Test gesendet" : await readError(res);
  tick();
});

$("reset").addEventListener("click", async () => {
  if (!confirm("Alle Einstellungen auf dem Taster löschen?")) return;
  await fetch("/api/reset", {method: "POST"});
  $("error").textContent = "Taster startet neu.";
});

function renderList(raw, kind) {
  const box = $("funcs");
  box.replaceChildren();
  const parts = (raw || "").split("|");
  const start = parts[0] === "QLC+API" ? 2 : 0;
  if (parts.length < start + 2) {
    const empty = document.createElement("p");
    empty.className = "hint";
    empty.textContent = "QLC+ hat nichts zurückgegeben.";
    box.appendChild(empty);
    return;
  }
  for (let i = start; i + 1 < parts.length; i += 2) {
    const id = parts[i];
    const name = parts[i + 1];
    if (!id) continue;
    const button = document.createElement("button");
    button.type = "button";
    button.className = "ghost tiny";
    button.textContent = id + "  " + name;
    button.addEventListener("click", () => toggleId(id));
    box.appendChild(button);
  }
}

function toggleId(id) {
  const field = $("actions");
  const ids = field.value.split(/[,;\s]+/).map((s) => s.trim()).filter(Boolean);
  const rest = ids.filter((x) => x !== id);
  if (rest.length === ids.length) rest.push(id);
  field.value = rest.join(",");
}

async function queryQlc(cmd) {
  $("error").className = "hint";
  $("error").textContent = "frage QLC+ …";
  const res = await fetch("/api/qlc", {method: "POST", body: new URLSearchParams({cmd})});
  if (!res.ok) {
    $("error").className = "error";
    $("error").textContent = await readError(res);
    return;
  }
  for (let i = 0; i < 10; i++) {
    await new Promise((r) => setTimeout(r, 300));
    const list = await fetch("/api/qlc-cache");
    const text = await list.text();
    if (text.indexOf(cmd) >= 0) {
      renderList(text, cmd);
      $("error").textContent = "";
      return;
    }
  }
  $("error").className = "error";
  $("error").textContent = "QLC+ hat nicht geantwortet.";
}

$("loadFns").addEventListener("click", () => queryQlc("getFunctionsList"));
$("loadWidgets").addEventListener("click", () => queryQlc("getWidgetsList"));

tick();
setInterval(tick, 1000);
</script>
</body>
</html>)HTML";
