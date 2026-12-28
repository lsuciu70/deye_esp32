#pragma once
#include "config.h"
#include <Arduino.h>

// Dashboard page served at "/". Polls /api/state once per second.
static const char WEB_PAGE_HTML[] PROGMEM = R"HTML(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Deye Hub</title>
<style>
  :root { color-scheme: light dark;
    --bg: #f4f5f7; --card: #ffffff; --text: #1c1e21; --muted: #6b7280;
    --border: #e3e5e8; --accent: #2563eb;
    --pv: #d97706; --bat: #059669; --load: #7c3aed; --buy: #dc2626; --sell: #0891b2; --ev: #db2777;
    --ok: #16a34a; --bad: #dc2626;
  }
  @media (prefers-color-scheme: dark) {
    :root {
      --bg: #111315; --card: #1b1e21; --text: #e8eaed; --muted: #9aa0a6;
      --border: #2c3035; --accent: #60a5fa;
      --pv: #fbbf24; --bat: #34d399; --load: #a78bfa; --buy: #f87171; --sell: #22d3ee; --ev: #f472b6;
      --ok: #4ade80; --bad: #f87171;
    }
  }
  * { box-sizing: border-box; }
  body {
    margin: 0; background: var(--bg); color: var(--text);
    font-family: system-ui, -apple-system, "Segoe UI", Roboto, sans-serif;
  }
  header {
    display: flex; align-items: center; justify-content: space-between;
    padding: 14px 18px; max-width: 900px; margin: 0 auto;
  }
  h1 { font-size: 1.15rem; margin: 0; font-weight: 600; }
  .setup { font-size: .8rem; font-weight: 400; color: var(--accent); margin-left: 10px; text-decoration: none; }
  .status { font-size: .85rem; color: var(--muted); display: flex; align-items: center; gap: 8px; }
  .dot { width: 10px; height: 10px; border-radius: 50%; background: var(--muted); }
  .dot.ok { background: var(--ok); }
  .dot.bad { background: var(--bad); }
  nav { display: flex; gap: 6px; max-width: 900px; margin: 0 auto; padding: 0 18px; }
  nav button {
    flex: 1; padding: 10px; border: 1px solid var(--border); background: var(--card);
    color: var(--text); font-size: .95rem; border-radius: 10px; cursor: pointer;
  }
  nav button.active { border-color: var(--accent); color: var(--accent); font-weight: 600; }
  @media (max-width: 480px) {
    header { flex-wrap: wrap; gap: 8px; }
    nav.four { display: grid; grid-template-columns: 1fr 1fr; }
  }
  main { max-width: 900px; margin: 0 auto; padding: 16px 18px 28px; }
  .grid { display: grid; grid-template-columns: repeat(auto-fill, minmax(200px, 1fr)); gap: 12px; }
  .card {
    background: var(--card); border: 1px solid var(--border); border-radius: 14px;
    padding: 16px; border-top: 4px solid var(--c, var(--border));
  }
  .label { font-size: .85rem; color: var(--muted); text-transform: uppercase; letter-spacing: .04em; }
  .value { font-size: 2.1rem; font-weight: 650; margin-top: 6px; font-variant-numeric: tabular-nums; }
  .unit { font-size: 1rem; color: var(--muted); font-weight: 500; margin-left: 4px; }
  .sub { font-size: .85rem; color: var(--muted); margin-top: 6px; min-height: 1.2em; }
  .table-card { margin-top: 12px; padding: 12px 16px; }
  table { width: 100%; table-layout: fixed; border-collapse: collapse; font-variant-numeric: tabular-nums; }
  th, td { padding: 8px 4px; text-align: right; border-bottom: 1px solid var(--border); }
  th { font-size: .8rem; color: var(--muted); font-weight: 500; text-transform: uppercase; letter-spacing: .04em; }
  th:first-child, td:first-child { text-align: left; }
  th:first-child { width: 40%; }
  td { font-size: 1.05rem; }
  td:first-child { font-size: .9rem; color: var(--muted); }
  tr:last-child td { border-bottom: 0; }
  td .unit { font-size: .8rem; margin-left: 3px; }
  select { width: 100%; margin-top: 10px; padding: 8px; font-size: .95rem; border-radius: 8px;
    border: 1px solid var(--border); background: var(--bg); color: var(--text); }
  .notes ul { font-size: .85rem; color: var(--muted); margin: 6px 0 14px; padding-left: 18px; line-height: 1.5; }
  .notes ul:last-child { margin-bottom: 0; }
  .stale .value, .stale td { opacity: .45; }
  .hidden { display: none; }
</style>
</head>
<body>
<header>
  <h1>Deye Hub <a class="setup" href="/wifi">WiFi</a><a class="setup" href="/mqtt">MQTT</a><a class="setup" href="/evse">Charger</a><a class="setup" href="/update">Update</a></h1>
  <div class="status"><span id="dot" class="dot"></span><span id="status">Connecting…</span></div>
</header>
<nav id="tabs">
  <button id="tab-power" class="active" onclick="show('power')">Power</button>
  <button id="tab-energy" onclick="show('energy')">Energy Today</button>
  <button id="tab-phases" onclick="show('phases')">Phases</button>
  <button id="tab-ev" class="ev-only hidden" onclick="show('ev')">EV Charging</button>
</nav>
<main id="main">
  <section id="sec-power">
   <div class="grid">
    <div class="card" style="--c: var(--pv)">
      <div class="label">PV</div>
      <div class="value"><span id="pv">–</span><span class="unit" id="pv-u">W</span></div>
      <div class="sub" id="pv-sub"></div>
    </div>
    <div class="card" style="--c: var(--bat)">
      <div class="label">Battery</div>
      <div class="value"><span id="soc">–</span><span class="unit">%</span></div>
      <div class="sub" id="bat-sub"></div>
    </div>
    <div class="card" style="--c: var(--load)">
      <div class="label">Load</div>
      <div class="value"><span id="load">–</span><span class="unit" id="load-u">W</span></div>
      <div class="sub"></div>
    </div>
    <div class="card" style="--c: var(--buy)">
      <div class="label">Buying</div>
      <div class="value"><span id="buy">–</span><span class="unit" id="buy-u">W</span></div>
      <div class="sub"></div>
    </div>
    <div class="card" style="--c: var(--sell)">
      <div class="label">Selling</div>
      <div class="value"><span id="sell">–</span><span class="unit" id="sell-u">W</span></div>
      <div class="sub"></div>
    </div>
    <div id="ev-card" class="card ev-only hidden" style="--c: var(--ev)">
      <div class="label">EV charger</div>
      <div class="value"><span id="ev">–</span><span class="unit" id="ev-u">W</span></div>
      <div class="sub"></div>
    </div>
   </div>
  </section>
  <section id="sec-energy" class="grid hidden">
    <div class="card" style="--c: var(--pv)">
      <div class="label">Produced</div>
      <div class="value"><span id="e-prod">–</span><span class="unit">kWh</span></div>
    </div>
    <div class="card" style="--c: var(--load)">
      <div class="label">Consumed</div>
      <div class="value"><span id="e-load">–</span><span class="unit">kWh</span></div>
    </div>
    <div class="card" style="--c: var(--bat)">
      <div class="label">Battery charged</div>
      <div class="value"><span id="e-chg">–</span><span class="unit">kWh</span></div>
    </div>
    <div class="card" style="--c: var(--bat)">
      <div class="label">Battery discharged</div>
      <div class="value"><span id="e-dis">–</span><span class="unit">kWh</span></div>
    </div>
    <div class="card" style="--c: var(--buy)">
      <div class="label">Bought</div>
      <div class="value"><span id="e-buy">–</span><span class="unit">kWh</span></div>
    </div>
    <div class="card" style="--c: var(--sell)">
      <div class="label">Sold</div>
      <div class="value"><span id="e-sell">–</span><span class="unit">kWh</span></div>
    </div>
    <div class="card ev-only hidden" style="--c: var(--ev)">
      <div class="label">EV charged</div>
      <div class="value"><span id="e-ev">–</span><span class="unit">kWh</span></div>
    </div>
  </section>
  <section id="sec-phases" class="hidden">
   <div class="card table-card">
     <div class="label">Power</div>
     <table id="power-table"></table>
   </div>
   <div class="card table-card">
     <div class="label">Current</div>
     <table id="current-table"></table>
   </div>
   <div class="card table-card">
     <div class="label">Voltage</div>
     <table id="voltage-table"></table>
   </div>
   <div class="card table-card notes">
     <div class="label">Signs</div>
     <ul>
       <li>Grid power: + buying, &minus; selling</li>
       <li>Inverter: + supplying, &minus; drawing</li>
     </ul>
     <div class="label">Formulas</div>
     <ul>
       <li>Power, per phase: Load = Grid + Inverter</li>
       <li class="three-only">Power, total: L1 + L2 + L3, with signs</li>
       <li>Current, rough: Load &asymp; Grid + Inverter</li>
       <li>Load current, est. &asymp; load power / load voltage</li>
       <li>Grid reactive, est. &asymp; &radic;((voltage &times; current)&sup2; &minus; power&sup2;)</li>
     </ul>
     <div class="label">Remarks</div>
     <ul>
       <li class="ev-only hidden">The EV charger is part of the load: do not add it again.</li>
       <li>Currents do not add up exactly, because they are not in phase with each other.</li>
       <li class="three-only">The inverter does not measure the load current. The estimate leaves out reactive current, so the real value can be higher.</li>
       <li class="one-only hidden">The load current is estimated without the reactive current, so the real value can be higher.</li>
       <li>Reactive power has no sign here (inductive or capacitive) and is imprecise at low currents.</li>
       <li class="three-only">The inverter can draw from one phase and supply another, which evens out the grid power.</li>
       <li>For buying or selling, go by the sign of the grid power, not of the current.</li>
     </ul>
   </div>
  </section>
  <section id="sec-ev" class="hidden">
   <div class="grid">
    <div class="card" style="--c: var(--ev)">
      <div class="label">Profile</div>
      <select id="ev-profile" aria-label="Charging profile" onchange="this.blur(); setProfile(this.value)">
        <option>Free charging</option>
        <option>Solar only</option>
        <option>Local only</option>
      </select>
      <div class="sub" id="ev-status"></div>
    </div>
    <div class="card ev-only" style="--c: var(--ev)">
      <div class="label">Power</div>
      <div class="value"><span id="c-ev">–</span><span class="unit" id="c-ev-u">W</span></div>
      <div class="sub" id="ev-state"></div>
    </div>
    <div class="card ev-only" style="--c: var(--ev)">
      <div class="label">Limit</div>
      <div class="value"><span id="ev-limit">–</span><span class="unit" id="ev-limit-u">W</span></div>
    </div>
    <div class="card ev-only" style="--c: var(--ev)">
      <div class="label">Charged today</div>
      <div class="value"><span id="c-today">–</span><span class="unit">kWh</span></div>
      <div class="sub">All time <span id="c-total">–</span> kWh</div>
    </div>
   </div>
   <div class="card table-card ev-only">
     <div class="label">Per phase</div>
     <table id="ev-table"></table>
   </div>
   <div class="card table-card notes">
     <div class="label">Profiles</div>
     <ul>
       <li>Free charging: maximum power. Can also draw from the house battery and the grid.</li>
       <li>Solar only: surplus sun, stops when there is not enough.</li>
       <li>Local only: sun and house battery, no grid.</li>
       <li>Solar only and Local only last for one session, then it is Free charging again.</li>
     </ul>
   </div>
  </section>
</main>
<script>
  const $ = (id) => document.getElementById(id);
  const STALE_MS = 30000;

  function show(tab) {
    for (const t of ['power', 'energy', 'phases', 'ev']) {
      // Not the bare name: the browser would scroll to the element matching #tab
      $('sec-' + t).classList.toggle('hidden', t !== tab);
      $('tab-' + t).classList.toggle('active', t === tab);
    }
    location.hash = tab;
  }
  if (['#energy', '#phases', '#ev'].includes(location.hash)) show(location.hash.slice(1));

  // Per-phase tables: [label, state key with % for the phase, unit, decimals, show "+"]
  const POWER_ROWS = [
    ['Grid', 'external_ct_l%_power', 'W', 0, true],
    ['Inverter', 'inverter_l%_power', 'W', 0, true],
    ['Load', 'load_l%_power', 'W', 0, false],
    ['EV charger', 'ev_power_l%', 'W', 0, false],
    ['Grid reactive, est.', 'grid_reactive_l%', 'VAr', 0, false],
  ];
  // Single-phase: the total, and the two places where it is measured
  const POWER_ROWS_ONE = [
    ['Grid', 'total_grid_power', 'W', 0, true],
    ['Grid, external CT', 'external_ct_l%_power', 'W', 0, true],
    ['Grid, internal CT', 'internal_ct_l%_power', 'W', 0, true],
    ...POWER_ROWS.slice(1),
  ];
  const CURRENT_ROWS = [
    ['Grid', 'grid_current_l%', 'A', 2, false],
    ['Inverter', 'current_l%', 'A', 2, false],
    ['Load, est.', 'load_current_l%', 'A', 2, false],
    ['EV charger', 'ev_current_l%', 'A', 1, false],
  ];
  const VOLTAGE_ROWS = [
    ['Grid', 'grid_voltage_l%', 'V', 1, false],
    ['Load', 'load_voltage_l%', 'V', 1, false],
    ['EV charger', 'ev_voltage_l%', 'V', 1, false],
  ];
  const EV_ROWS = [
    ['Power', 'power_l%', 'W', 0, false],
    ['Current', 'current_l%', 'A', 1, false],
    ['Voltage', 'voltage_l%', 'V', 1, false],
  ];
  // unitInLabel: "Grid voltage (V)" instead of a unit after every value
  function buildTable(id, rows, unitInLabel, phases) {
    let h = `<tr><th></th>${phases.map((ph) => `<th>L${ph}</th>`).join('')}</tr>`;
    rows.forEach((r, i) => {
      const lbl = unitInLabel ? ` (<span id="${id}-${i}-u">${r[2]}</span>)` : '';
      h += `<tr${r[1].startsWith('ev_') ? ' class="ev-only hidden"' : ''}><td>${r[0]}${lbl}</td>`;
      const unit = unitInLabel ? '' : `<span class="unit">${r[2]}</span>`;
      for (const ph of phases) h += `<td><span id="${id}-${i}-${ph}">–</span>${unit}</td>`;
      h += '</tr>';
    });
    $(id).innerHTML = h;
  }
  // W rows switch as a whole to kW (2 decimals) when any phase reaches 1 kW
  function fillTable(id, rows, s, phases) {
    rows.forEach((r, i) => {
      const vals = phases.map((ph) => Number(s[r[1].replace('%', ph)]));
      const kw = r[2] === 'W' && vals.some((v) => Math.abs(v) >= 1000);
      const unit = $(`${id}-${i}-u`);
      if (unit) unit.textContent = kw ? 'kW' : r[2];
      vals.forEach((v, k) => {
        const txt = Number.isNaN(v) ? '–' : kw ? (v / 1000).toFixed(2) : v.toFixed(r[3]);
        $(`${id}-${i}-${phases[k]}`).textContent = (r[4] && Number(txt) > 0 ? '+' : '') + txt;
      });
    });
  }
  const THREE = [1, 2, 3];
  buildTable('ev-table', EV_ROWS, true, THREE);

  let phases = [], powerRows = POWER_ROWS;
  function setPhases(n) {
    if (phases.length === n) return;
    phases = THREE.slice(0, n);
    powerRows = n === 1 ? POWER_ROWS_ONE : POWER_ROWS;
    buildTable('power-table', powerRows, true, phases);
    buildTable('current-table', CURRENT_ROWS, true, phases);
    buildTable('voltage-table', VOLTAGE_ROWS, true, phases);
    $('tab-phases').textContent = n === 1 ? 'Details' : 'Phases';
    for (const el of document.querySelectorAll('.three-only')) el.classList.toggle('hidden', n === 1);
    for (const el of document.querySelectorAll('.one-only')) el.classList.toggle('hidden', n !== 1);
  }
  setPhases(3);

  // Watts: below 1 kW as W, otherwise kW with 2 decimals
  function power(id, w) {
    w = Math.round(Number(w));
    if (Math.abs(w) < 1000) { $(id).textContent = w; $(id + '-u').textContent = 'W'; }
    else { $(id).textContent = (w / 1000).toFixed(2); $(id + '-u').textContent = 'kW'; }
  }
  const kwh = (id, v) => { $(id).textContent = Number.isNaN(v) ? '–' : Number(v).toFixed(1); };

  function setStatus(ok, text) {
    $('dot').className = 'dot ' + (ok ? 'ok' : 'bad');
    $('status').textContent = text;
    $('main').classList.toggle('stale', !ok);
  }

  // Keep showing the choice until the board confirms it
  let profileHold = 0;
  async function setProfile(name) {
    profileHold = Date.now() + 5000;
    try {
      const res = await fetch('/evse/profile', { method: 'POST', body: new URLSearchParams({ profile: name }) });
      if (!res.ok) throw 0;
    } catch (e) {
      profileHold = 0;
      alert('The profile was not changed.');
    }
  }

  // ev is null when no charger is configured: everything about it stays hidden
  function renderEv(ev) {
    for (const el of document.querySelectorAll('.ev-only')) {
      el.classList.toggle('hidden', !ev);
      el.classList.toggle('stale', !!ev && !ev.online);
    }
    $('tabs').classList.toggle('four', !!ev);
    if (!ev) {
      if (!$('sec-ev').classList.contains('hidden')) show('power');
      return;
    }
    const sel = $('ev-profile');
    if (ev.profile === sel.value) profileHold = 0;
    if (Date.now() > profileHold && document.activeElement !== sel) sel.value = ev.profile;

    const d = ev.data || {};
    for (const id of ['ev', 'c-ev']) {
      if (ev.data) power(id, d.power);
      else $(id).textContent = '–';
    }
    $('ev-status').textContent = !ev.data ? 'No data from the charger yet'
      : !ev.online ? `Charger offline · last data ${Math.round(ev.age_ms / 1000)}s ago`
      : d.profile_status;
    $('ev-state').textContent = ev.data ? (d.state === 'Unknown' ? `State ${d.state_raw}` : d.state) : '';
    if (ev.data) power('ev-limit', d.power_limit);
    for (const id of ['e-ev', 'c-today']) kwh(id, ev.data ? d.energy_today : NaN);
    $('c-total').textContent = ev.data ? d.energy_total : '–';
    fillTable('ev-table', EV_ROWS, d, THREE);
  }

  function render(r) {
    setPhases(r.phases);
    renderEv(r.evse);
    const s = r.state;
    if (!s) { setStatus(false, 'Waiting for inverter data…'); return; }

    power('pv', s.solar_power);
    $('pv-sub').textContent = 
      Array.from({ length: r.pv_inputs }, (_, i) => `PV${i + 1} ${s[`pv${i + 1}_power`]} W`).join(' · ');

    $('soc').textContent = s.battery_soc;
    const bp = Number(s.battery_power);   // > 0 discharging, < 0 charging
    $('bat-sub').textContent =
      bp > 0 ? `Discharging ${bp} W` : bp < 0 ? `Charging ${-bp} W` : 'Idle';

    power('load', s.total_load_power);
    const g = Number(s.total_grid_power); // > 0 buying, < 0 selling
    power('buy', Math.max(g, 0));
    power('sell', Math.max(-g, 0));
    // The inverter leaves its load current registers (647-649) at 0, so
    // estimate from active power (reactive current is not included)
    for (const ph of phases) {
      const v = Number(s['load_voltage_l' + ph]);
      s['load_current_l' + ph] = v > 0 ? s[`load_l${ph}_power`] / v : 0;
      // Magnitude only: the sign (inductive / capacitive) is not known
      const va = s['grid_voltage_l' + ph] * s['grid_current_l' + ph];
      s['grid_reactive_l' + ph] = Math.sqrt(Math.max(va * va - s[`external_ct_l${ph}_power`] ** 2, 0));
    }
    const ev = (r.evse && r.evse.data) || {};
    for (const ph of phases)
      for (const k of ['power_l', 'current_l', 'voltage_l']) s[`ev_${k}${ph}`] = ev[k + ph];
    fillTable('power-table', powerRows, s, phases);
    fillTable('current-table', CURRENT_ROWS, s, phases);
    fillTable('voltage-table', VOLTAGE_ROWS, s, phases);

    kwh('e-prod', s.daily_production);
    kwh('e-load', s.daily_load_consumption);
    kwh('e-chg', s.daily_battery_charge);
    kwh('e-dis', s.daily_battery_discharge);
    kwh('e-buy', s.daily_energy_bought);
    kwh('e-sell', s.daily_energy_sold);

    const age = Math.round(r.age_ms / 1000);
    const mqtt = ` · MQTT ${r.mqtt}`;
    if (!r.online || r.age_ms > STALE_MS) setStatus(false, `Inverter offline · last data ${age}s ago${mqtt}`);
    else setStatus(true, `Online · updated ${age}s ago${mqtt}`);
  }

  async function poll() {
    try {
      const ctl = new AbortController();
      const t = setTimeout(() => ctl.abort(), 4000);
      const res = await fetch('/api/state', { cache: 'no-store', signal: ctl.signal });
      clearTimeout(t);
      render(await res.json());
    } catch (e) {
      setStatus(false, 'Hub unreachable');
    }
    setTimeout(poll, 1000);
  }
  poll();
</script>
</body>
</html>
)HTML";

// Shared head and styles of the /mqtt, /evse and /update pages
static const char FORM_PAGE_HEAD[] PROGMEM = R"HTML(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Deye Hub</title>
<style>
  :root { color-scheme: light dark; --bg: #f4f5f7; --card: #fff; --text: #1c1e21; --muted: #6b7280;
          --border: #e3e5e8; --accent: #2563eb; --ok: #16a34a; --bad: #dc2626; }
  @media (prefers-color-scheme: dark) {
    :root { --bg: #111315; --card: #1b1e21; --text: #e8eaed; --muted: #9aa0a6;
            --border: #2c3035; --accent: #60a5fa; --ok: #4ade80; --bad: #f87171; }
  }
  * { box-sizing: border-box; }
  body { margin: 0; background: var(--bg); color: var(--text);
         font-family: system-ui, -apple-system, "Segoe UI", Roboto, sans-serif; }
  main { max-width: 480px; margin: 0 auto; padding: 18px; }
  h1 { font-size: 1.15rem; font-weight: 600; margin: 0 0 4px; }
  nav a { color: var(--accent); text-decoration: none; font-size: .9rem; margin-right: 12px; }
  .state { color: var(--muted); font-size: .9rem; }
  .msg { padding: 8px 12px; border-radius: 8px; border: 1px solid; font-size: .9rem; }
  .msg.ok { color: var(--ok); } .msg.err { color: var(--bad); }
  form { background: var(--card); border: 1px solid var(--border); border-radius: 14px; padding: 16px; }
  label { display: block; font-size: .9rem; margin-bottom: 12px; }
  small { color: var(--muted); }
  input:not([type=checkbox]) { display: block; width: 100%; margin-top: 4px; padding: 8px;
          font-size: 1rem; border: 1px solid var(--border); border-radius: 8px;
          background: var(--bg); color: var(--text); }
  .check { display: flex; align-items: center; gap: 8px; }
  button { width: 100%; padding: 10px; font-size: 1rem; border: 0; border-radius: 10px;
           background: var(--accent); color: #fff; cursor: pointer; }
  form.reset { margin-top: 16px; }
  button.danger { background: var(--bad); margin-top: 10px; }
</style>
</head>
<body>
<main>
)HTML" SETUP_NAV_HTML;

static const char MQTT_PAGE_TAIL[] PROGMEM = R"HTML(
<form class="reset" method="post" action="/mqtt/reset"
      onsubmit="return confirm('Delete ALL MQTT settings? MQTT will be disabled until a broker is set again.')">
<small>Deletes host, port, user, password and base topic; MQTT is disabled.</small>
<button class="danger">Reset MQTT</button>
</form>
</main>
</body>
</html>
)HTML";

// Firmware update page (/update), after the head and the version line
static const char UPDATE_PAGE_TAIL[] PROGMEM = R"HTML(
<p id="msg" class="msg" style="display:none"></p>
<form id="form" method="post" action="/update" enctype="multipart/form-data">
<label>Firmware file <small>(.bin)</small>
<input id="file" name="firmware" type="file" accept=".bin" required></label>
<button id="go">Update</button>
</form>
<p class="state">Takes under a minute. Do not power off the board meanwhile.
WiFi and MQTT settings are kept.</p>
</main>
<script>
  const $ = (id) => document.getElementById(id);
  function say(text, cls) {
    $('msg').textContent = text;
    $('msg').className = 'msg ' + (cls || '');
    $('msg').style.display = '';
  }
  if (location.hash === '#done') {
    say('Update finished.', 'ok');
    history.replaceState(null, '', '/update');
  }
  // Wait for the board to come back, then reload to show the new version
  function waitForBoard(tries) {
    if (!tries) {
      say('The board did not come back at this address. Its IP may have changed; check the router.', 'err');
      return;
    }
    setTimeout(() => {
      fetch('/update', { cache: 'no-store', signal: AbortSignal.timeout(3000) })
        .then((r) => { if (!r.ok) throw 0; location.hash = 'done'; location.reload(); })
        .catch(() => waitForBoard(tries - 1));
    }, 2000);
  }
  $('form').onsubmit = (e) => {
    e.preventDefault();
    const x = new XMLHttpRequest();
    const fail = (text) => { say(text, 'err'); $('go').disabled = false; };
    $('go').disabled = true;
    say('Uploading…');
    x.upload.onprogress = (p) => say('Uploading… ' + Math.round(100 * p.loaded / p.total) + '%');
    x.onload = () => {
      if (x.status !== 200) return fail(x.responseText);
      say('Installed, restarting…', 'ok');
      setTimeout(() => waitForBoard(30), 3000);
    };
    x.onerror = () => fail('Connection lost during the upload. The old firmware is still in place; try again.');
    x.open('POST', '/update');
    x.send(new FormData($('form')));
  };
</script>
</body>
</html>
)HTML";
