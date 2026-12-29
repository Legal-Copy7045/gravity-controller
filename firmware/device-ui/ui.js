// Smoker device page: replaces ESPHome's stock web_server page on the controller itself (http://<ip>/).
// Served by web_server as /0.js (js_include, gzipped in flash) with ui.css as /0.css; js_url is empty, so the
// page never needs the internet. It reads live states from web_server's /events stream and acts through its
// REST API (POST /<domain>/<entity name>/<action>), the same calls ESPHome's own page makes.
// No third-party scripts: the session token lives in this origin's localStorage (ESPHome's stock page, loaded
// from oi.esphome.io, used to be offered as ?classic; gone for that reason).
const Q = new URLSearchParams(location.search);
const doc = document, $ = id => doc.getElementById(id);
const meta = (n, c) => { const m = doc.createElement('meta'); m.name = n; m.content = c; doc.head.appendChild(m); };
meta('viewport', 'width=device-width,initial-scale=1,viewport-fit=cover');

// Brand (brand/ in the repo): favicon, the mark, and the line icons shared with the Home Assistant dashboard.
const FAVICON = 'data:image/svg+xml,%3Csvg%20xmlns%3D%22http%3A//www.w3.org/2000/svg%22%20viewBox%3D%220%200%2064%2064%22%3E%3Cdefs%3E%3ClinearGradient%20id%3D%22t%22%20x1%3D%220%22%20y1%3D%220%22%20x2%3D%221%22%20y2%3D%221%22%3E%3Cstop%20offset%3D%220%22%20stop-color%3D%22%23f97316%22/%3E%3Cstop%20offset%3D%221%22%20stop-color%3D%22%23b4330a%22/%3E%3C/linearGradient%3E%3ClinearGradient%20id%3D%22f%22%20x1%3D%220%22%20y1%3D%221%22%20x2%3D%220%22%20y2%3D%220%22%3E%3Cstop%20offset%3D%220%22%20stop-color%3D%22%23fde68a%22/%3E%3Cstop%20offset%3D%221%22%20stop-color%3D%22%23fff7ed%22/%3E%3C/linearGradient%3E%3C/defs%3E%3Crect%20width%3D%2264%22%20height%3D%2264%22%20rx%3D%2214%22%20fill%3D%22url%28%23t%29%22/%3E%3Cpath%20fill%3D%22url%28%23f%29%22%20d%3D%22M32%208C37%2017%2047%2024%2047%2037C47%2047.5%2040.5%2055%2032%2055C23.5%2055%2017%2047.5%2017%2037C17%2024%2027%2017%2032%208Z%22/%3E%3Cpath%20fill%3D%22%23f97316%22%20opacity%3D%22.55%22%20d%3D%22M32%2033C34.5%2037%2038%2039.5%2038%2044C38%2048%2035.5%2051%2032%2051C28.5%2051%2026%2048%2026%2044C26%2039.5%2029.5%2037%2032%2033Z%22/%3E%3C/svg%3E';
const MARK = '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 256 256" class="mark" aria-hidden="true"><defs><linearGradient id="mk-tile" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#f97316"/><stop offset="1" stop-color="#b4330a"/></linearGradient><linearGradient id="mk-flame" x1="0" y1="1" x2="0" y2="0"><stop offset="0" stop-color="#fde68a"/><stop offset="1" stop-color="#fff7ed"/></linearGradient></defs><rect width="256" height="256" rx="58" fill="url(#mk-tile)"/><g fill="#1c1917"><rect x="167" y="54" width="40" height="138" rx="7"/><rect x="161" y="44" width="52" height="16" rx="6"/><rect x="43" y="100" width="134" height="66" rx="33"/><rect x="66" y="160" width="11" height="52" rx="4"/><rect x="143" y="160" width="11" height="52" rx="4"/><rect x="56" y="190" width="108" height="9" rx="4.5"/></g><path transform="translate(110 133) scale(.74) translate(-108.5 -126.5)" fill="url(#mk-flame)" d="M106 158c-15 0-24-10-24-22 0-11 8-17 12-27 1 7 5 11 9 13 0-11 7-21 15-27-2 10 3 17 9 24 5 6 8 11 8 17 0 13-11 22-29 22z"/></svg>';
const ICONS = `<svg xmlns="http://www.w3.org/2000/svg" style="display:none" aria-hidden="true"><symbol id="i-now" viewBox="0 0 24 24"><path d="M3 12h4l2-6 4 12 2-6h6"/></symbol><symbol id="i-flame" viewBox="0 0 24 24"><g transform="translate(-0.5 -0.2)"><path d="M12 21c-3.9 0-6.5-2.6-6.5-6 0-3.3 2.4-4.8 3.6-7.6.4 2.1 1.3 3.1 2.4 3.6.1-3.2 1.7-5.8 4-7.6-.5 2.8.8 4.7 2.3 6.6 1.2 1.6 1.7 3 1.7 4.6C19.5 18.6 16.4 21 12 21z"/></g></symbol><symbol id="i-food" viewBox="0 0 24 24"><g transform="translate(0 -0.5)"><path d="M10 14.5V5a2 2 0 1 1 4 0v9.5a4 4 0 1 1-4 0z"/><path d="M12 9v7"/></g></symbol><symbol id="i-grill" viewBox="0 0 24 24"><g transform="translate(-0.5 0)"><path d="M3 12a5 5 0 0 1 5-5h6a5 5 0 0 1 5 5H3z"/><path d="M3 12h16M6 12v8M16 12v8M5 17h12"/><path d="M19 4h3v16h-3z"/></g></symbol><symbol id="i-hopper" viewBox="0 0 24 24"><g transform="translate(0 -0.5)"><path d="M7 4h10v17H7zM6 4h12M10 8h4M10 12h4M10 16h4"/></g></symbol><symbol id="i-chart" viewBox="0 0 24 24"><path d="M4 4v16h16"/><path d="M7 15l4-5 3 3 5-6"/></symbol><symbol id="i-plan" viewBox="0 0 24 24"><g transform="translate(0 0.5)"><path d="M4 6h16v14H4zM4 10h16M8 3v4M16 3v4"/></g></symbol><symbol id="i-book" viewBox="0 0 24 24"><path d="M5 4h12a2 2 0 0 1 2 2v14H7a2 2 0 0 1-2-2z"/><path d="M5 18a2 2 0 0 1 2-2h12M9 8h6"/></symbol><symbol id="i-setup" viewBox="0 0 24 24"><path d="M4 7h10M18 7h2M4 17h4M12 17h8"/><circle cx="16" cy="7" r="2"/><circle cx="10" cy="17" r="2"/></symbol><symbol id="i-steps" viewBox="0 0 24 24"><g transform="translate(0.35 0)"><path d="M9 6h11M9 12h11M9 18h11"/><circle cx="4.5" cy="6" r="1.2"/><circle cx="4.5" cy="12" r="1.2"/><circle cx="4.5" cy="18" r="1.2"/></g></symbol><symbol id="i-wifi" viewBox="0 0 24 24"><g transform="translate(0 -1.25)"><path d="M4 9.5a12 12 0 0 1 16 0M7 13a7.5 7.5 0 0 1 10 0M10 16.4a3 3 0 0 1 4 0"/><circle cx="12" cy="19.5" r=".6"/></g></symbol><symbol id="i-bt" viewBox="0 0 24 24"><path d="M7 7l10 10-5 4V3l5 4L7 17"/></symbol><symbol id="i-off" viewBox="0 0 24 24"><path d="M4 4l16 16M9 5.5A12 12 0 0 1 20 9.5M4 9.5a12 12 0 0 1 2.3-1.7M7 13a7.5 7.5 0 0 1 3-1.6"/><circle cx="12" cy="19.5" r=".6"/></symbol><symbol id="i-fan" viewBox="0 0 24 24"><circle cx="12" cy="12" r="1.6"/><path d="M12 10.4C11 7 12 4 15 4c2 0 2.5 3-3 6.4zM13.6 12c3.4-1 6.4 0 6.4 3 0 2-3 2.5-6.4-3zM12 13.6c1 3.4 0 6.4-3 6.4-2 0-2.5-3 3-6.4zM10.4 12C7 13 4 12 4 9c0-2 3-2.5 6.4 3z"/></symbol><symbol id="i-alert" viewBox="0 0 24 24"><path d="M12 4l9 16H3z"/><path d="M12 10v4M12 17.5v.1"/></symbol></svg>`;
const ic = n => `<svg class="ic"><use href="#i-${n}"/></svg>`;
// Both links can be up (Wi-Fi read, Bluetooth standing by); older firmware reports only the one in use.
const bothLinks = () => on(E('binary_sensor', 'Grill on Wi-Fi')) && on(E('binary_sensor', 'Grill on Bluetooth'));

function start() {
  doc.documentElement.classList.add('gx');
  doc.documentElement.lang = 'en';
  doc.title = 'Smoker';
  meta('theme-color', '#c2410c');
  const ico = doc.createElement('link'); ico.rel = 'icon'; ico.href = FAVICON; doc.head.appendChild(ico);
  // No web fonts: nothing on this page comes from another site (the system fonts in ui.css are used).
  const app = doc.querySelector('esp-app'); if (app) app.remove();
  doc.body.insertAdjacentHTML('afterbegin', ICONS + `<div class="wrap">
  <div class="topbar" id="topbar" role="status" aria-live="polite"></div>
  <header class="hero wide" id="s-pit"><div class="htxt" id="hero"></div><div class="pic grillpic" id="grillpic" aria-label="The grill, live"></div></header>
  <section class="sect" id="s-start" hidden><div class="card" id="start"></div></section>
  <nav class="secbar" id="secbar" aria-label="Sections"><a href="#s-food">${ic('food')}Food</a><a href="#s-fuel">${ic('hopper')}Charcoal</a><a href="#s-chart">${ic('chart')}<span class="lg" data-s="Temps">Temperatures</span></a><a href="#s-ai" id="ainav" hidden>${ic('flame')}AI</a><a href="#s-cook">${ic('plan')}Plan</a><a href="#s-journal">${ic('book')}Journal</a></nav>
  <section class="sect" id="s-food" data-sect="food"><h2 class="sec">${ic('food')}Food <small id="foodsub"></small></h2><div class="grid" id="food"></div>
    <p class="note basic-more">More: cook plans, charcoal and the journal are under Advanced <button type="button" class="btn" data-a="advmode">Switch to Advanced</button></p></section>
  <section class="sect" id="s-fuel" data-sect="charcoal"><h2 class="sec">${ic('hopper')}Charcoal</h2><div class="card" id="fuel"></div></section>
  <section class="sect" id="s-chart" data-sect="chart"><h2 class="sec">${ic('chart')}Temperatures <span class="seg" id="range"></span></h2><div class="card"><div class="chart" id="chart"></div><div class="legend" id="legend"></div></div></section>
  <section class="sect" id="s-ai" data-sect="ai" hidden><h2 class="sec">${ic('flame')}AI <small id="aisub"></small></h2><div class="card" id="aiadv"></div></section>
  <section class="sect" id="s-cook" data-sect="cook"><h2 class="sec">${ic('plan')}Plan <small id="cooksub"></small></h2><div class="cookgrid">
    <div class="card ck-what" id="cookfood"><h3><span><span class="ck-n" aria-hidden="true">1</span>Foods</span></h3><div id="ailabel"></div><div id="ckfoods"></div></div>
    <div class="card ck-build" id="prog"><h3 id="proghead"></h3>
      <button type="button" class="btn ck-chg" id="progchg" data-a="chgplan" aria-controls="cookform" hidden></button><div id="cookform">
      <div class="ctabs" role="tablist" aria-label="How to build the cook"><button type="button" role="tab" id="ctab-ai" aria-controls="aiplan" data-a="cooktab" data-t="ai">Plan with AI</button><button type="button" role="tab" id="ctab-build" aria-controls="cookbuild" data-a="cooktab" data-t="build">Build it yourself</button></div>
      <div id="aiplan" role="tabpanel" aria-labelledby="ctab-ai"></div>
      <div id="cookbuild" role="tabpanel" aria-labelledby="ctab-build"><div id="progfrom"></div><div id="progpreset"></div><details id="progadj" class="ck-adj"><summary>Adjust the steps</summary><div id="progedit" class="pe"></div></details></div></div>
      <div id="progstat" class="ck-stat"></div><div id="progbtns"></div></div>
    <div class="card ck-when" id="plan"></div></div>
    <input id="aicam" type="file" accept="image/*" capture="environment" hidden><input id="aifile" type="file" accept="image/*" hidden></section>
  <section class="sect" id="s-journal" data-sect="journal"><h2 class="sec">${ic('book')}Journal</h2><div class="card" id="journal"></div></section>
  <section class="sect" id="s-setup" data-sect="setup"><h2 class="sec">${ic('setup')}Setup</h2>
    <p class="note setup-other">Set in Home Assistant instead: notifications for Home Assistant users (the Smoker package), and charcoal stock and bags and upkeep (its Smoker dashboard).<span id="hapage"></span></p>
    <details class="sgrp" data-g="conn" open><summary><h3>Connection</h3></summary><div class="grid g-pair"><div class="card" id="conn"></div><div class="card" id="sources"></div></div><div class="card" id="pair" hidden></div></details>
    <details class="sgrp adv" data-g="photo"><summary><h3>Grill photo</h3></summary><div class="card" id="gphotoset"></div><input id="gphotofile" type="file" accept="image/*" hidden></details>
    <div class="card sbasic" id="setbasic"></div>
    <details class="sgrp adv" data-g="notify"><summary><h3>Notifications and weather</h3></summary><div class="grid g-pair"><div class="card" id="notif"></div><div class="card" id="place"></div></div></details>
    <details class="sgrp adv" data-g="data"><summary><h3>Cook data</h3></summary><div class="card" id="share"></div></details>
    <details class="sgrp adv" data-g="ai"><summary><h3>AI</h3></summary><div class="card" id="aisetup"></div></details>
    <details class="sgrp adv" data-g="safety"><summary><h3>Safety</h3></summary><div class="grid g-pair"><div class="card" id="lock"></div><div class="card" id="reset"></div></div></details>
    <details class="sgrp adv" data-g="maint"><summary><h3>Maintenance</h3></summary><div class="card" id="dev"></div></details></section>
  <footer id="foot"></footer></div><div id="toast" role="status" aria-live="polite"></div>`);
  SECT.init();
  wire();
  foodWire($('ckfoods'), FENV);
  connect();
  loadLocal(); setInterval(loadLocal, 60000);
  loadHistory(); setInterval(loadHistory, 60000);
  loadJournal(); setInterval(loadJournal, 60000);
  loadCommunity(); setInterval(loadCommunity, 3600e3);
  loadAI(); setInterval(() => { if (!AI || !Object.values(AI.busy || {}).some(Boolean)) loadAI(); }, 60000);
  ['aicam', 'aifile'].forEach(id => { const f = $(id); f.addEventListener('change', () => { aiPhoto(f.files[0]); f.value = ''; }); });
  { const f = $('gphotofile'); f.addEventListener('change', () => { grillPhotoUpload(f.files[0]); f.value = ''; }); }
  setInterval(() => { render(); }, 5000);  // the connection dot and "ago" texts
}

// ---------------------------------------------------------------- state from /events
const ents = {};       // "domain/Entity name" -> merged state + detail (domain, name, uom, option, min_value...)
const alias = {};      // legacy ids ("sensor-pit_temperature") -> key
let cfg = {}, last = 0, es = null, retry = null;
const keyOf = d => {
  const id = d.name_id || d.id; if (!id) return null;
  if (id.includes('/')) return id;
  if (alias[id]) return alias[id];
  if (d.domain && d.name) return (alias[id] = d.domain + '/' + d.name);
  return null;
};
function connect() {
  clearTimeout(retry);
  if (es) es.close();
  es = new EventSource('/events');
  es.addEventListener('ping', e => { last = Date.now(); try { const d = JSON.parse(e.data); if (d.title) cfg = d; } catch (_) {} soon(); });
  es.addEventListener('state', e => {
    last = Date.now();
    let d; try { d = JSON.parse(e.data); } catch (_) { return; }
    const k = keyOf(d); if (!k) return;
    const o = ents[k] || (ents[k] = {});
    Object.assign(o, d);
    if (!o.domain) o.domain = k.split('/')[0];
    if (!o.name) o.name = k.slice(k.indexOf('/') + 1);
    soon();
  });
  es.addEventListener('log', () => { last = Date.now(); });
  // web_server asks for a 30 s reconnect delay; come back sooner (every reconnect resends every entity).
  es.onerror = () => { last = 0; soon(); es.close(); retry = setTimeout(connect, 3000); };
}
let pending = 0;
function soon() { if (!pending) pending = setTimeout(() => { pending = 0; render(); }, 120); }

const E = (dom, name) => ents[dom + '/' + name];
const num = e => { if (!e) return null; const v = e.value, n = typeof v === 'number' ? v : parseFloat(v); return Number.isFinite(n) ? n : null; };
const str = e => (e && typeof e.value === 'string') ? e.value : (e && typeof e.state === 'string' && e.state !== 'NA' ? e.state : '');
const on = e => !!e && (e.value === true || e.state === 'ON');
const S = n => num(E('sensor', n)), T = n => str(E('text_sensor', n));
const esc = v => String(v == null ? '' : v).replace(/[&<>"']/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' })[c]);
const fmt = (v, d = 0) => v == null ? '--' : Number(v).toFixed(d);
const TU = () => { const e = E('sensor', 'Pit temperature'); return (e && e.uom) || '°F'; };
const isF = () => TU().indexOf('F') >= 0;
const mins = m => m == null ? '--' : m < 60 ? Math.round(m) + ' min' : Math.floor(m / 60) + 'h ' + String(Math.round(m % 60)).padStart(2, '0') + 'm';
const clock = m => new Date(Date.now() + m * 60000).toLocaleTimeString([], { hour: '2-digit', minute: '2-digit' });
const EXP = why => `<span class="chip exp" title="${esc(why)}">Experimental</span>`;
const isExp = s => /^Experimental/.test(s || '');
const pullExp = s => /pull-at experimental/.test(s || '');
const opts = (e, cur) => ((e && e.option) || []).map(o => `<option${o === cur ? ' selected' : ''}>${esc(o)}</option>`).join('');
const sel = (dom, name, attrs = '') => { const e = E(dom, name); return e ? `<select data-c="select" data-n="${esc(name)}" aria-label="${esc(name)}"${attrs}>${opts(e, str(e))}${str(e) && !(e.option || []).includes(str(e)) ? `<option selected>${esc(str(e))}</option>` : ''}</select>` : ''; };
// The Bluetooth control switch was "(experimental)" before 0.2.9: accept either name.
const BLE = () => E('switch', 'Control over Bluetooth') ? 'Control over Bluetooth' : 'Control over Bluetooth (experimental)';
const tog = (name, label, note) => { const e = E('switch', name); return e ? `<div class="row"><span>${label}${note ? `<br><span class="muted small">${note}</span>` : ''}</span><button class="tg${on(e) ? ' on' : ''}" data-a="toggle" data-n="${esc(name)}" role="switch" aria-checked="${on(e)}" aria-label="${esc(name)}"></button></div>` : ''; };
const row = (l, r) => `<div class="row"><span>${l}</span><span class="r">${r}</span></div>`;

// ---------------------------------------------------------------- REST actions
function toast(msg) { const t = $('toast'); t.textContent = msg; t.classList.add('show'); clearTimeout(t._h); t._h = setTimeout(() => t.classList.remove('show'), 2600); }
// The device page's PIN (components/standalone) is optional: without one nothing is locked; once one is set, every
// change needs this browser's session token.
const TOK = {
  get() { try { return localStorage.getItem('smokerToken') || ''; } catch (e) { return ''; } },
  set(t) { try { t ? localStorage.setItem('smokerToken', t) : localStorage.removeItem('smokerToken'); } catch (e) { /* private mode */ } },
};
let pinReturn = null;  // what had focus before the PIN panel opened (it gets it back)
// A change needs the PIN: ask for it right here (a small panel), not on the Setup page.
function needPin() {
  let d = $('pinsheet');
  if (!d) {
    doc.body.insertAdjacentHTML('beforeend', `<div id="pinsheet" class="pinsheet" role="dialog" aria-modal="true" aria-labelledby="pinsheet-t">
      <div class="card"><h3 id="pinsheet-t">Enter the PIN to make changes</h3>
      <div class="row"><span class="entry" style="flex:1"><input id="pinsheet-in" type="password" inputmode="numeric" enterkeyhint="go" autocomplete="current-password" placeholder="PIN" aria-label="PIN" style="width:100%"></span></div>
      <p class="note" id="pinsheet-msg"></p>
      <div class="btns"><button class="btn pri" data-a="pinsheetgo">Unlock</button><button class="btn" data-a="pinsheetclose">Cancel</button></div></div></div>`);
    d = $('pinsheet');
    $('pinsheet-in').addEventListener('keydown', e => { if (e.key === 'Enter') ACT.pinsheetgo(); });
    d.addEventListener('keydown', e => {  // a modal: Escape closes it, Tab stays inside
      if (e.key === 'Escape') { e.preventDefault(); ACT.pinsheetclose(); return; }
      if (e.key !== 'Tab') return;
      const f = [...d.querySelectorAll('input,button')], i = f.indexOf(doc.activeElement);
      if (e.shiftKey && i <= 0) { e.preventDefault(); f[f.length - 1].focus(); }
      else if (!e.shiftKey && i === f.length - 1) { e.preventDefault(); f[0].focus(); }
    });
  }
  pinReturn = doc.activeElement;
  d.hidden = false; $('pinsheet-msg').textContent = ''; setTimeout(() => $('pinsheet-in').focus(), 30);
}
async function post(dom, name, action, params) {
  const q = params ? '?' + new URLSearchParams(params) : '';
  try {
    // X-Smoker: every change carries it (components/standalone refuses one without: other websites can't send it).
    const r = await fetch(`/${dom}/${encodeURIComponent(name)}/${action}${q}`, { method: 'POST', headers: { 'Content-Type': 'application/x-www-form-urlencoded', 'X-Smoker': '1', 'X-Smoker-Token': TOK.get() } });
    if (r.status === 401) { if (LOCAL) { LOCAL.pin = true; LOCAL.authed = false; } renderLocal(); needPin(); return false; }
    if (!r.ok) throw new Error(r.status === 404 ? 'not found' : 'HTTP ' + r.status);
    return true;
  } catch (e) { toast('Couldn\'t change ' + name + ': ' + e.message); return false; }
}
// /local/...: the PIN, write-only keys, notifications, location and time zone.
let LOCAL = null;
const labelsAdded = { at: -1, done: new Set() };  // label items already added as foods
async function local(path, body) {
  const r = await fetch('/local/' + path, body === undefined ? { headers: { 'X-Smoker': '1', 'X-Smoker-Token': TOK.get() } }
    : { method: 'POST', headers: { 'Content-Type': 'application/json', 'X-Smoker': '1', 'X-Smoker-Token': TOK.get() }, body: JSON.stringify(body) });
  let d = {}; try { d = await r.json(); } catch (e) { /* empty */ }
  if (!r.ok) { if (r.status === 401 && LOCAL) { LOCAL.authed = false; renderLocal(); } throw new Error(d.error || 'HTTP ' + r.status); }
  return d;
}
async function loadLocal() {
  try { LOCAL = await local('status'); } catch (e) { LOCAL = LOCAL || null; }
  if (LOCAL && LOCAL.pin && !LOCAL.authed && TOK.get()) TOK.set('');
  renderLocal();
  loadOwnPhoto();
}
// Your grill photo, kept on the controller itself (GET /local/photo, with this page's session once a PIN is set):
// shown with or without Home Assistant. Loaded again only when its id changes.
const OWN = { id: '', url: '' };
async function loadOwnPhoto() {
  const id = (LOCAL && LOCAL.own_photo) || '';
  if (id === OWN.id) return;
  if (!id) { if (OWN.url) URL.revokeObjectURL(OWN.url); OWN.id = ''; OWN.url = ''; render(); return; }
  try {
    const r = await fetch('/local/photo', { headers: { 'X-Smoker-Token': TOK.get() } });
    if (!r.ok) return;
    const b = await r.blob();
    if (!/^image\/(jpeg|png|webp)$/.test(b.type)) return;
    if (OWN.url) URL.revokeObjectURL(OWN.url);
    OWN.id = id; OWN.url = URL.createObjectURL(b);
    render();
  } catch (e) { /* next time */ }
}
// Setup › Grill photo: shrunk here first (at most 960 px, under 120 KB: the controller's flash keeps it).
async function grillPhotoUpload(file) {
  if (!file) return;
  toast('Preparing the photo…');
  let b64 = '';
  try {
    // At most 960 px and about 120 KB. A photo with a transparent background stays transparent (WebP, or PNG where
    // the browser can't make WebP): a JPEG would put it on a white box.
    const bmp = await createImageBitmap(file);
    const c = doc.createElement('canvas'), g = c.getContext('2d');
    const draw = side => { const k = Math.min(1, side / Math.max(bmp.width, bmp.height));
      c.width = Math.max(1, Math.round(bmp.width * k)); c.height = Math.max(1, Math.round(bmp.height * k));
      g.clearRect(0, 0, c.width, c.height); g.drawImage(bmp, 0, 0, c.width, c.height); };
    draw(960);
    const px = g.getImageData(0, 0, c.width, c.height).data;
    let clear = false; for (let i = 3; i < px.length; i += 4) if (px[i] < 255) { clear = true; break; }
    const enc = q => { if (!clear) return c.toDataURL('image/jpeg', q);
      const w = c.toDataURL('image/webp', q); return w.startsWith('data:image/webp') ? w : c.toDataURL('image/png'); };
    let side = 960, url = '';
    for (;;) {
      for (let q = 0.85; q > 0.4; q -= 0.1) { url = enc(q); if (url.length <= 160000 || url.startsWith('data:image/png')) break; }
      if (url.length <= 160000 || side < 240) break;
      side = Math.round(side * 0.75); draw(side);
    }
    if (url.length > 160000) throw new Error('too big');
    b64 = url.slice(url.indexOf(',') + 1);
  } catch (e) { toast('Couldn\'t read that photo'); return; }
  try { await local('photo', { image: b64 }); toast('Photo saved on the controller'); loadLocal(); }
  catch (e) { if (/PIN/.test(e.message)) needPin(); else toast(e.message); }
}
// The browser's time zone as offsets and daylight-saving rules (what the controller needs; it can't look zones up).
function tzRules() {
  const y = new Date().getFullYear(), off = t => new Date(t).getTimezoneOffset();
  const ch = []; let prev = off(Date.UTC(y, 0, 1));
  for (let t = Date.UTC(y, 0, 1); t < Date.UTC(y + 1, 0, 1); t += 3600e3) {
    const o = off(t); if (o === prev) continue;
    let lo = t - 3600e3, hi = t;
    while (hi - lo > 60e3) { const m = lo + Math.floor((hi - lo) / 120e3) * 60e3; if (off(m) === prev) lo = m; else hi = m; }
    ch.push({ at: hi, from: prev, to: o }); prev = o;
  }
  const rule = c => { const d = new Date(c.at - c.from * 60e3), day = d.getUTCDate(), dim = new Date(Date.UTC(d.getUTCFullYear(), d.getUTCMonth() + 1, 0)).getUTCDate();
    return { m: d.getUTCMonth() + 1, w: day + 7 > dim ? 5 : Math.ceil(day / 7), d: d.getUTCDay(), t: d.getUTCHours() * 3600 + d.getUTCMinutes() * 60 }; };
  if (ch.length < 2) return { std: off(Date.now()) * 60, dst: off(Date.now()) * 60 };
  const start = ch.find(c => c.to < c.from), end = ch.find(c => c.to > c.from);
  return { std: Math.max(start.from, end.to) * 60, dst: Math.min(start.to, end.from) * 60, start: rule(start), end: rule(end) };
}
// The value to step from: a target just sent counts until the device reports one (rapid taps add up).
const sent = {};
function cur(name) { const s = sent[name]; if (s && Date.now() - s.t < 4000) return s.v; return num(E('number', name)); }
function setNum(name, v) {
  const e = E('number', name); if (!e || v == null || !Number.isFinite(v)) return;
  const lo = parseFloat(e.min_value), hi = parseFloat(e.max_value);
  if (Number.isFinite(lo)) v = Math.max(lo, v); if (Number.isFinite(hi)) v = Math.min(hi, v);
  sent[name] = { v, t: Date.now() };
  post('number', name, 'set', { value: String(v) });
  render();
}
function stepOf(name, dflt) { const e = E('number', name), s = e && parseFloat(e.step); return Math.max(Number.isFinite(s) && s > 0 ? s : 0, dflt); }
const armed = {};
const ACT = {
  pit(el) { const c = cur('Pit target'); if (c == null) return toast('Pit target not known yet'); setNum('Pit target', c + Number(el.dataset.d) * stepOf('Pit target', isF() ? 5 : 2)); },
  power(el) {
    const want = el.dataset.on === '1', now = Date.now();
    const second = powerArm && powerArm.on === want && now - powerArm.t < 10000;
    powerArm = second ? null : { on: want, t: now };
    post('button', want ? 'Turn the grill on' : 'Turn the grill off', 'press').then(() => toast(second ? (want ? 'Turning the grill on' : 'Turning the grill off') : 'Tap again within 10 s to confirm'));
    render(); if (!second) setTimeout(render, 10100);
  },
  timer(el) {
    const v = el && el.dataset && el.dataset.v != null ? 0 : parseFloat(($('timerin') || {}).value);
    if (!Number.isFinite(v) || v < 0 || v > 1440) return toast('Type the minutes (1 to 1440)');
    const i = $('timerin'); if (i) delete i.dataset.dirty;
    setNum('Timer', v);
  },
  heroset() { const i = $('heropit'), v = parseFloat(i && i.value); if (!Number.isFinite(v)) return toast('Type a temperature'); delete i.dataset.dirty; i.blur(); setNum('Pit target', v); },
  tgt(el) { const n = el.dataset.n, c = cur(n); if (c == null) return toast(n + ' not known yet'); setNum(n, c + Number(el.dataset.d) * stepOf(n, isF() ? 1 : 0.5)); },
  toggle(el) { post('switch', el.dataset.n, 'toggle'); },
  fwinstall() {  // the Firmware update entity (http_request: this project's GitHub release), after a second tap
    const k = 'fw';
    if (!armed[k]) { armed[k] = setTimeout(() => { delete armed[k]; render(); }, 4000); return render(); }
    clearTimeout(armed[k]); delete armed[k];
    post('update', 'Firmware', 'install').then(ok => ok && toast('Installing the update: the controller restarts when it\'s done (a minute or two)'));
    render();
  },
  press(el) {
    const n = el.dataset.n;
    if (el.dataset.confirm && !armed[n]) { armed[n] = setTimeout(() => { delete armed[n]; render(); }, 3000); return render(); }
    clearTimeout(armed[n]); delete armed[n];
    post('button', n, 'press').then(ok => ok && toast(n)); render();
  },
  wifipick(el) { const f = $('wifissid'); if (f) { f.value = el.dataset.v; f.dataset.dirty = '1'; } },
  async wifijoin() {
    const ssid = ($('wifissid') || {}).value || '', pass = ($('wifipass') || {}).value || '';
    if (!ssid.trim()) return toast('Pick or type the network name');
    if (!(await post('text', 'Grill Wi-Fi: network name', 'set', { value: ssid.trim() }))) return;
    if (!(await post('text', 'Grill Wi-Fi: password', 'set', { value: pass }))) return;
    await post('button', 'Grill Wi-Fi: set up', 'press');
    ['wifissid', 'wifipass'].forEach(k => { const f = $(k); if (f) { delete f.dataset.dirty; if (k === 'wifipass') f.value = ''; } });
    toast('Sent to the grill: watch "Grill\'s Wi-Fi"');
  },
  async pinset() {
    const a = ($('pin1') || {}).value || '', b = ($('pin2') || {}).value || '';
    if (a !== b) return toast('The two PINs differ');
    try { const d = await local('pin', { pin: a, current: ($('pin0') || {}).value || '' }); TOK.set(d.token); ['pin0', 'pin1', 'pin2'].forEach(k => { const f = $(k); if (f) { f.value = ''; delete f.dataset.dirty; } }); toast('PIN set: this browser stays unlocked for a week'); }
    catch (e) { toast(e.message); }
    loadLocal();
  },
  async login() {
    try { const d = await local('login', { pin: ($('pinin') || {}).value || '' }); TOK.set(d.token); const f = $('pinin'); if (f) { f.value = ''; delete f.dataset.dirty; } toast('Unlocked for a week in this browser'); }
    catch (e) { toast(e.message); }
    loadLocal();
  },
  async logout() { try { await local('logout', {}); } catch (e) { /* gone anyway */ } TOK.set(''); loadLocal(); toast('Locked'); },
  async aiprov(el) { await aiPost('ai/settings', { provider: el.value }); },
  async aimodel() { const f = $('aimodel'); if (f && await aiPost('ai/settings', { model: f.value.trim() })) { delete f.dataset.dirty; toast('Model saved'); } },
  async aiauto(el) { await aiPost('ai/settings', { auto: el.dataset.v === '1' }); },
  async aitest() { await aiPost('ai/test', {}); },
  async aiadvise() { await aiPost('ai/advise', {}); },
  async aiplan() {
    const f = $('aiplanin'), q = f ? f.value.trim() : '';
    if (!q) return toast('Describe the cook first');
    aiAskedPlan = aiPlanSeen || 0;  // (this browser asked: the answer may open in the step editor)
    if (await aiPost('ai/plan', { request: q })) delete f.dataset.dirty;
    else aiAskedPlan = null;
  },
  // The controller loads it in its main loop: ask again a moment later for what happened.
  chgplan() { formOpen = !formOpen; renderProg(); },
  cooktab(el) { showTab(el.dataset.t); const t = $('ctab-' + el.dataset.t); if (t) t.focus({ preventScroll: true }); },
  // The AI's program in the step editor, to check or change before Load (nothing is sent yet).
  aiedit() { const pl = AI && AI.plan; if (!pl || !pl.program) return; fromAI = true; progEd.open(pl.program, true); showTab('build', true); },
  async aiload() {
    if (!await aiPost('ai/load-program', { at: (AI && AI.plan && AI.plan.at) || 0 })) return;
    toast('Loading the program…');
    for (let i = 0; i < 6; i++) {
      await new Promise(r => setTimeout(r, 700));
      try { AI = await local('ai'); } catch (e) { break; }
      if (AI.load && AI.load !== 'loading') break;
    }
    renderAI();
    if (AI && AI.load === 'loaded') { fromAI = true; progEd.open(); showTab('build', true); }
    toast(AI && AI.load === 'loaded' ? 'Program loaded: check the stages, then Start' : (AI && AI.load && AI.load !== 'loading' ? AI.load : 'No answer from the controller yet'));
  },
  async aiassign(el) {
    const i = +el.dataset.i, s = foodFree(FENV.slots());
    if (!s) return toast('All six food slots are in use: remove a food first');
    if (await aiPost('ai/assign', { index: i, probe: s.n, at: (AI && AI.labels && AI.labels.at) || 0 })) {
      labelsAdded.done.add(i); FOODS.fresh.add(s.n); FOODS.open = s.n; renderAI();
      toast('Added: check its weight and probe');
    }
  },
  aidrop(el) { labelsAdded.done.add(+el.dataset.i); renderAI(); },
  // A Food card's "Edit": that food opened in Plan > Foods (the one place for its cut, weight and probe).
  openfood(el) {
    const n = +el.dataset.n; FOODS.open = n; if (!FENV.slots().some(x => x.n === n && foodUsed(x))) FOODS.fresh.add(n);
    renderFoods(); const c = $('s-cook'); if (c && c.classList.contains('folded')) SECT.toggle('cook');
    const t = $('cookfood'); if (t) setTimeout(() => t.scrollIntoView({ behavior: 'smooth', block: 'start' }), 50);
  },
  advmode() { SECT.mode(false); },
  // Setup's "Go to Foods": back from Setup to Plan › Foods (the one place to change which probe a food reads), as on
  // Home Assistant's dashboard.
  tofood() {
    SECT.closeSetup();
    setTimeout(() => { const n = (FENV.slots().find(x => foodUsed(x)) || { n: 1 }).n; ACT.openfood({ dataset: { n } }); }, 250);
  },
  aipick(el) { const f = $(el.dataset.k === 'cam' ? 'aicam' : 'aifile'); if (f) f.click(); },
  opencard(el) { openCard(el.dataset.c); },
  unlock() { needPin(); },
  gphoto() { $('gphotofile').click(); },
  gphotodel(el) {
    if (!armed.gphoto) { armed.gphoto = setTimeout(() => { delete armed.gphoto; renderSetup(); }, 4000); renderSetup(); return; }
    clearTimeout(armed.gphoto); delete armed.gphoto;
    local('photo', { remove: true }).then(() => { toast('Photo removed'); loadLocal(); })
      .catch(e => { if (/PIN/.test(e.message)) needPin(); else toast(e.message); });
  },
  async pinsheetgo() {
    const f = $('pinsheet-in'), m = $('pinsheet-msg');
    m.textContent = 'Checking…';
    try { const d = await local('login', { pin: f.value }); TOK.set(d.token); f.value = ''; ACT.pinsheetclose(); toast('Unlocked for a week in this browser: you can make changes now'); loadLocal(); }
    catch (e) { m.textContent = e.message; f.select(); }
  },
  pinsheetclose() {
    const d = $('pinsheet'); if (d) d.hidden = true;
    if (pinReturn && pinReturn.isConnected && pinReturn.focus) pinReturn.focus(); pinReturn = null;
  },
  hidestart() { try { localStorage.setItem(WIZ_KEY, '1'); } catch (e) { /* shows again next time */ } renderStart(); },
  // ntfy in one tap: a long random topic (anyone who knows it can read it), stored write-only, shown here once to subscribe.
  async quickntfy() {
    const a = new Uint8Array(12); crypto.getRandomValues(a);
    const t = 'smoker-' + [...a].map(b => 'abcdefghijkmnpqrstuvwxyz23456789'[b % 32]).join('');
    try { LOCAL = await local('secret', { name: 'ntfy_topic', value: t }); newTopic = t; renderLocal(); toast('ntfy set up: subscribe to the topic in the app'); }
    catch (e) { if (/PIN/.test(e.message)) needPin(); else toast(e.message); }
  },
  async secret(el) {
    const k = el.dataset.k, f = $('sec-' + k), v = el.dataset.clear ? '' : (f ? f.value.trim() : '');
    if (!el.dataset.clear && !v) return toast('Type it first');
    try { LOCAL = await local('secret', { name: k, value: v }); if (f) { f.value = ''; delete f.dataset.dirty; } toast(v ? 'Saved (it can\'t be read back, only replaced)' : 'Removed'); renderLocal(); }
    catch (e) { if (/PIN/.test(e.message)) needPin(); else toast(e.message); }
  },
  async ntfyserver() {
    const f = $('ntfysrv'), had = LOCAL && LOCAL.set && LOCAL.set.ntfy;
    // A new server drops the stored topic (it was for the old one): say so.
    try { LOCAL = await local('settings', { ntfy_server: f.value.trim() }); delete f.dataset.dirty; toast(had && !LOCAL.set.ntfy ? 'ntfy server saved: enter the topic again' : 'ntfy server saved'); renderLocal(); } catch (e) { toast(e.message); }
  },
  async freset() {  // the controller decides: the first press arms it, a second within 10 s erases everything
    try {
      const d = await local('factory-reset', {});
      if (d.resetting) { resetArm = 0; toast('Erasing everything: the controller restarts with its setup hotspot'); }
      else { resetArm = Date.now(); toast('Tap again within 10 s to erase everything on the controller'); setTimeout(render, 10100); }
    } catch (e) { resetArm = 0; if (/PIN/.test(e.message)) needPin(); else toast(e.message); }
    render();
  },
  async pairto(el) {
    if (await peerPost({ action: 'pair', id: el.dataset.id })) toast('Asked ' + el.dataset.n + ': allow it there');
  },
  async pairallow(el) {
    if (await peerPost({ action: 'allow', id: el.dataset.id, req: el.dataset.req })) toast('Allowing ' + el.dataset.n + '…');
  },
  async pairrefuse(el) {
    if (await peerPost({ action: 'refuse', id: el.dataset.id, req: el.dataset.req })) toast('Refused');
  },
  async peerlook() {  // where to look for the other unit when it doesn't show up by itself (mDNS blocked)
    const a = (($('peeraddr') || {}).value || '').trim();
    if (a && !/^\d{1,3}(\.\d{1,3}){3}$/.test(a)) return toast('Type its address like 192.168.1.20');
    if (await peerPost({ action: 'look', address: a })) toast(a ? 'Looking at ' + a + '…' : 'Looking on the network only');
  },
  async forgetpair() {
    if (!(forgetArm && Date.now() - forgetArm < 10000)) { forgetArm = Date.now(); renderPeer(); setTimeout(renderPeer, 10100); return; }
    forgetArm = 0;
    if (await peerPost({ action: 'forget' })) toast('Pairing forgotten');
  },
  async testnotify() { try { LOCAL = await local('test-notify', {}); toast('Test sent: check your phone'); renderLocal(); setTimeout(loadLocal, 8000); } catch (e) { toast(e.message); } },
  async geo() {
    const q = (($('geoq') || {}).value || '').trim(); if (!q) return toast('Type a town or postcode');
    const m = q.match(/^\s*(-?\d+(?:\.\d+)?)\s*,\s*(-?\d+(?:\.\d+)?)\s*$/);
    if (m) return ACT.place({ dataset: { lat: m[1], lon: m[2], n: 'that spot' } });
    try {  // the search goes from this browser to Open-Meteo, not through the controller
      const r = await fetch('https://geocoding-api.open-meteo.com/v1/search?count=5&name=' + encodeURIComponent(q));
      geoHits = ((await r.json()).results || []).map(x => ({ n: [x.name, x.admin1, x.country].filter(Boolean).join(', '), lat: Number(x.latitude), lon: Number(x.longitude) }))
        .filter(h => Number.isFinite(h.lat) && Number.isFinite(h.lon));  // (numbers only: the answer is outside data)
      if (!geoHits.length) toast('Nothing found: try a nearby town, or type "latitude, longitude"');
    } catch (e) { toast('Search needs internet on this phone; or type "latitude, longitude"'); }
    renderLocal();
  },
  async place(el) {
    try { LOCAL = await local('settings', { lat: parseFloat(el.dataset.lat), lon: parseFloat(el.dataset.lon) }); geoHits = []; const f = $('geoq'); if (f) { f.value = ''; delete f.dataset.dirty; } toast('Weather for ' + el.dataset.n + ' (rounded to about 1 km)'); renderLocal(); }
    catch (e) { if (/PIN/.test(e.message)) needPin(); else toast(e.message); }
  },
  async clearplace() { try { LOCAL = await local('settings', { clear_location: true }); toast('Location removed: weather comes from Home Assistant again'); renderLocal(); } catch (e) { toast(e.message); } },
  async tz() { try { LOCAL = await local('settings', { tz: tzRules() }); toast('Time zone set from this browser'); renderLocal(); } catch (e) { if (/PIN/.test(e.message)) needPin(); else toast(e.message); } },
  range(el) { chartHours = +el.dataset.h; loadHistory(); },
  fuelmode(el) { fuelMode = el.dataset.m; renderFuel(); },
  async fuel(el) {
    const words = { check: 'Level', refill: 'Topped up to', end: 'Finished with' };
    try { await local('fuel', { mode: fuelMode, percent: +el.dataset.p }); toast(words[fuelMode] + ' ' + el.dataset.p + '%'); } catch (e) { if (/PIN/.test(e.message)) needPin(); else toast(e.message); }
  },
  async jrate(el) { await jpost(el.dataset.id, { rating: +el.dataset.n }); },
  async jtag(el) {
    const e = (JOURNAL.entries || []).find(x => x.id === el.dataset.id); if (!e) return;
    const t = new Set(e.tags || []); t.has(el.dataset.t) ? t.delete(el.dataset.t) : t.add(el.dataset.t);
    e.tags = TASTE.flat().filter(x => t.has(x)); renderJournal();
    await jpost(e.id, { tags: e.tags });
  },
  async jdel(el) {
    const k = 'del' + el.dataset.id;
    // (Never one tap: the first arms it, a second within 10 s removes the cook.)
    if (!armed[k]) { armed[k] = setTimeout(() => { delete armed[k]; renderJournal(); }, 10000); toast('Tap again within 10 s to remove this cook'); return renderJournal(); }
    clearTimeout(armed[k]); delete armed[k]; await jpost(el.dataset.id + '/delete', {}); toast('Removed from the journal');
  },
  // Replay a cook (curves, scrubber, events, compare) and its summary as a picture: the shared "cook replay" block.
  async jreplay(el) {
    const id = el.dataset.id; toast('Loading the cook…');
    try { RP.show(await replayCook(id), { others: replayOthers(id), load: replayCook, toast }); } catch (e) { toast('Couldn\'t load the cook: ' + e.message); }
  },
  async jimg(el) {
    toast('Making the picture…');
    try { const r = await RP.shareImage(await replayCook(el.dataset.id)); toast(r === 'shared' ? 'Shared' : r === 'downloaded' ? 'Picture saved' : 'Not shared'); }
    catch (e) { toast('Couldn\'t make the picture: ' + e.message); }
  },
  async jshare(el) { if (await sharePost('share/' + el.dataset.id)) toast('Sharing, anonymously… thank you!'); setTimeout(loadJournal, 4000); },
  async jdecline(el) { await sharePost('share/' + el.dataset.id + '/decline'); },
  async sharecfg(el) { const o = {}; o[el.dataset.k] = el.dataset.v === '1'; if (await sharePost('share/settings', o)) toast(el.dataset.k === 'enabled' ? (o.enabled ? 'Sharing on: the journal asks after each cook' : 'Sharing off') : o.auto ? 'Cooks are shared once rated (or after 12 h)' : 'The journal asks after each cook'); },
  async sharewithdraw() {
    if (!armed.wd) { armed.wd = setTimeout(() => { delete armed.wd; renderShare(); }, 4000); return renderShare(); }
    clearTimeout(armed.wd); delete armed.wd;
    try { const d = await local('share/withdraw', {}); toast(`Removing ${d.removing} shared cook${d.removing === 1 ? '' : 's'}…`); setTimeout(loadJournal, 5000); } catch (e) { if (/PIN/.test(e.message)) needPin(); else toast(e.message); }
  },
  sharedl() {
    const recs = (JOURNAL.entries || []).filter(e => e.record).map(e => Object.assign({}, e.record, { id: undefined }));
    const a = doc.createElement('a'); a.href = URL.createObjectURL(new Blob([JSON.stringify({ v: 1, records: recs }, null, 1)], { type: 'application/json' }));
    a.download = 'smoker-cooks-anonymised.json'; doc.body.appendChild(a); a.click(); setTimeout(() => { URL.revokeObjectURL(a.href); a.remove(); }, 1000);
  },
  async plansave(which) {
    const v = ($('servein') || {}).value, r = parseInt(($('restin') || {}).value, 10);
    // Serve by is time-only: re-sent only when it changed itself, or a rest change could move it to tomorrow
    const o = {}; const at = which === 'restin' ? null : nextAt(v); if (at) o.serve_by = Math.round(at.getTime() / 1000); if (Number.isFinite(r)) o.rest_min = r;
    // (Saved as it changes: the field is left, or the plan wouldn't redraw while it has the focus.)
    try { await local('plan', o); ['servein', 'restin'].forEach(k => { const f = $(k); if (f) { delete f.dataset.dirty; if (doc.activeElement === f) f.blur(); } }); toast('Plan saved'); loadLocal(); } catch (e) { if (/PIN/.test(e.message)) needPin(); else toast(e.message); }
  },
  async planclear() { try { await local('plan', { serve_by: 0 }); toast('Plan cleared'); loadLocal(); } catch (e) { if (/PIN/.test(e.message)) needPin(); else toast(e.message); } },
  ip() { const v = $('ipin').value.trim(); post('text', 'Grill IP address', 'set', { value: v }).then(ok => { if (ok) { delete $('ipin').dataset.dirty; toast(v ? 'Grill address set' : 'Finding the grill automatically'); } }); },
};
function wire() {
  doc.addEventListener('toggle', e => { const d = e.target; if (d && d.matches && d.matches('#journal details.jtaste')) tasteToggle(d); }, true);
  doc.addEventListener('click', e => {  // a part of the grill drawing -> its section
    const g = e.target.closest('#grillpic [data-go]'); if (!g) return;
    const el = $(g.dataset.go), bar = $('secbar');
    if (el) window.scrollTo({ top: el.getBoundingClientRect().top + scrollY - (bar ? bar.offsetHeight : 0) - 10, behavior: 'smooth' });
  });
  doc.addEventListener('keydown', e => { const g = e.target.closest && e.target.closest('#grillpic [data-go]'); if (g && (e.key === 'Enter' || e.key === ' ')) { e.preventDefault(); g.dispatchEvent(new MouseEvent('click', { bubbles: true })); } });
  doc.addEventListener('click', e => { const b = e.target.closest('[data-a]'); if (b && !b.disabled && ACT[b.dataset.a]) { if (b.tagName === 'A') e.preventDefault(); ACT[b.dataset.a](b); } });
  doc.addEventListener('change', e => {
    const t = e.target, n = t.dataset && t.dataset.n;
    if (t.dataset && t.dataset.jn) { jnoteSave(t); return; }
    if (t.dataset && t.dataset.c === 'aiprov') { ACT.aiprov(t); return; }
    if (t.id === 'servein' || t.id === 'restin') { ACT.plansave(t.id); return; }  // (saved as it changes, as on Home Assistant)
    if (t.dataset && t.dataset.c === 'route') { local('settings', { route: t.value }).then(d => { LOCAL = d; renderLocal(); toast('Notifications: ' + t.selectedOptions[0].text); }).catch(err => { if (/PIN/.test(err.message)) needPin(); else toast(err.message); }); return; }
    if (!n) return;
    if (n === 'Program preset') { progEd.state.touched = false; progEd.state.mode = 'steps'; progEd.state.sent = null; }  // the editor follows the preset
    if (t.dataset.c === 'select') post('select', n, 'set', { option: t.value }).then(ok => ok && toast(n + ': ' + t.value));
    else if (t.dataset.c === 'number') { delete t.dataset.dirty; setNum(n, parseFloat(t.value)); }
  });
  doc.addEventListener('input', e => {
    const t = e.target; if (t.id) t.dataset.dirty = '1';
    if (t.dataset && t.dataset.jn) { const st = $('jns-' + t.dataset.jn); if (st) st.textContent = 'Saving…'; clearTimeout(jnWait[t.dataset.jn]); jnWait[t.dataset.jn] = setTimeout(() => jnoteSave(t), 1500); }
  });
  doc.addEventListener('keydown', e => { if (e.key !== 'Enter') return; const k = { heropit: 'heroset', timerin: 'timer', ipin: 'ip', pinin: 'login', pin2: 'pinset', geoq: 'geo', aimodel: 'aimodel', peeraddr: 'peerlook' }[e.target.id]; if (k) ACT[k](); });
  doc.addEventListener('focusout', () => setTimeout(render, 0));  // redraw what was held back while a field had focus
  // (the section bar marks the section in view: SECT)
}

// ---------------------------------------------------------------- drawing
// Redraw a section only when its HTML changed, never while someone is in one of its fields or menus; typed text
// (marked dirty) and open folds survive a redraw.
function put(id, html) {
  const el = $(id); if (!el || el._h === html) return;
  const a = doc.activeElement;
  if (a && el.contains(a) && /INPUT|TEXTAREA|SELECT/.test(a.tagName)) return;
  const keep = {}; el.querySelectorAll('input[id],textarea[id]').forEach(f => { if (f.dataset.dirty) keep[f.id] = f.value; });
  const open = [...el.querySelectorAll('details[data-k]')].filter(d => d.open).map(d => d.dataset.k);
  el._h = html; el.innerHTML = html;
  for (const k in keep) { const f = $(k); if (f) { f.value = keep[k]; f.dataset.dirty = '1'; } }
  open.forEach(k => { const d = el.querySelector(`details[data-k="${k}"]`); if (d) d.open = true; });
}

function link() {
  const conn = on(E('binary_sensor', 'Grill connected')), via = T('Grill link');
  const bleE = E('switch', BLE()), ble = on(bleE), br = E('switch', 'Bridge enabled');
  if (br && !on(br)) return { cls: 'warn', txt: 'Read-only', why: 'The bridge is turned off (Setup), so the Char-Griller app can use the grill.' };
  if (!conn) return { cls: 'warn', txt: 'Read-only', why: 'Not connected to the grill.' };
  if (via === 'wifi') return { cls: 'ok', txt: 'Controlling over Wi-Fi' };
  if (via === 'bluetooth') return ble || !bleE ? { cls: 'ok', txt: 'Controlling over Bluetooth' }
    : { cls: 'warn', txt: 'Read-only', why: 'Connected over Bluetooth with control turned off: turn on "Control over Bluetooth" in Setup.' };
  return { cls: 'ok', txt: 'Connected to the grill' };
}

// The pit target, first thing on the page: − / type it / + (the same steps as the Pit section).
function heroTarget(u, tgt, L) {
  const n = E('number', 'Pit target'); if (!n) return '';
  const ro = L.cls === 'warn', dis = ro ? ' disabled' : '';
  return `<div class="hero-tgt" role="group" aria-label="Pit target"><span class="l">Target</span>
    <button class="btn" data-a="pit" data-d="-1" aria-label="Lower pit target"${dis}>−</button>
    <span class="hv"><input id="heropit" type="number" inputmode="numeric" enterkeyhint="go" min="${esc(n.min_value || '')}" max="${esc(n.max_value || '')}" step="${esc(n.step || 1)}" value="${tgt != null ? fmt(tgt) : ''}" aria-label="Pit target"${dis}><span>${esc(u)}</span></span>
    <button class="btn" data-a="pit" data-d="1" aria-label="Raise pit target"${dis}>+</button>
    <button class="btn pri" data-a="heroset"${dis}>Set</button>
    ${E('switch', 'Turbo') ? `<button class="btn turbo${on(E('switch', 'Turbo')) ? ' on' : ''}" data-a="toggle" data-n="Turbo" aria-pressed="${on(E('switch', 'Turbo'))}" title="The panel's Turbo: the fan runs flat out"${dis}>Turbo</button>` : ''}
    ${powerBtn(dis)}
    ${T('Grill power') ? `<p class="small hero-msg warn-text" role="status">${esc(T('Grill power'))}</p>` : ''}
</div>`;
}
// What the old "Pit & program" card added: the target the grill reports, how steady the pit held and the last lid
// opening; and, while it isn't cooking, that the grill takes a new target only then. One line (it wraps on phones).
function heroFacts(u, tgt, active) {
  const rep = S('Pit target (reported)') ?? S('Pit target reported'), f = [];
  if (rep != null) f.push(`<span class="hf"><span class="muted">The grill reports</span> ${fmt(rep)}${esc(u)}${active ? '' : ' <span class="muted">(it takes a new target only while it\'s cooking)</span>'}</span>`);
  if (T('Pit stability')) f.push(`<span class="hf adv"><span class="muted">Held steady</span> ${esc(T('Pit stability'))}</span>`);
  if (T('Last lid opening')) f.push(`<span class="hf adv"><span class="muted">Last lid opening</span> ${esc(T('Last lid opening'))}</span>`);
  // (What the old "Now" section added: the weather; the cook time is on the Cooking chip.)
  const out = S('Outdoor temperature');
  if (out != null) f.push(`<span class="hf"><span class="muted">Outside</span> ${fmt(out)}${esc(u)}</span>`);
  return f.length ? `<p class="small hero-facts">${f.join('')}</p>` : '';
}
// On a phone the grill picture sits below the fold: the food temperatures as one line under the target (tap: Food).
function foodStrip(u) {
  const f = [];
  for (let i = 1; i <= 6; i++) {
    const t = S('Food ' + i + ' temperature'); if (t == null) continue;
    const tg = cur('Food ' + i + ' target'), nm = str(E('text', 'Food ' + i + ' name'));
    f.push(`<span style="--c:${FOODC[i - 1]}">${esc(nm ? nm.split(' ')[0] : 'F' + i)} ${fmt(t)}${tg != null ? '/' + fmt(tg) : ''}${esc(u)}</span>`);
  }
  return f.length ? `<a class="food-strip" href="#s-food" data-go="s-food">${f.join('')}</a>` : '';
}
// Turn the grill on/off: never one tap. The first tap arms it (the controller waits 10 s for a second press of the
// same button), the button then says so, and a second tap does it.
let powerArm = null;
function powerBtn(dis) {
  const offB = E('button', 'Turn the grill off'), onB = E('button', 'Turn the grill on'); if (!offB && !onB) return '';
  const isOn = on(E('binary_sensor', 'Grill on')), want = !isOn, armed = powerArm && powerArm.on === want && Date.now() - powerArm.t < 10000;
  return `<button class="btn power${armed ? ' armed' : ''}" data-a="power" data-on="${want ? 1 : 0}" title="${want ? 'Turn the grill on' : 'Turn the grill off'}: tap twice"${dis}>${armed ? (want ? 'Tap again to turn on' : 'Tap again to turn off') : (want ? '⏻ Turn on' : '⏻ Turn off')}</button>`;
}

function render() {
  const u = TU(), live = Date.now() - last < 25000;
  const pit = S('Pit temperature'), tgt = cur('Pit target') ?? S('Pit target (reported)') ?? S('Pit target reported');
  const L = link(), active = on(E('binary_sensor', 'Cook active')), el = S('Cook elapsed');
  const pst = T('Program state');
  put('hero', `<div class="eyebrow"><span class="brandline">${MARK}${esc(cfg.title || 'Smoker')} · Gravity 980</span><span><i class="dot ${live ? 'on' : 'off'}"></i>${live ? 'Live' : 'Reconnecting…'}</span></div>
    <div class="big"><span>${fmt(pit)}<small>${esc(u)}</small></span>${tgt != null ? `<span class="to">→ ${fmt(tgt)}${esc(u)}</span>` : ''}</div>
    <div class="chips"><span class="chip ${L.cls}">${esc(L.txt)}</span>${L.exp ? EXP('Setting targets over Bluetooth is new on the 980: check the grill follows the first change.') : ''}
      ${active ? `<span class="chip hot">Cooking${el != null ? ' · ' + mins(el) : ''}</span>` : '<span class="chip">No cook running</span>'}
      ${/Running|Paused/.test(pst) ? `<span class="chip ${pst === 'Paused' ? 'warn' : 'hot'}">Program ${esc(pst.toLowerCase())}</span>` : ''}
      ${on(E('binary_sensor', 'Fan')) ? '<span class="chip">Fan on</span>' : ''}${on(E('binary_sensor', 'Fan turbo')) ? '<span class="chip hot">Turbo (panel)</span>' : ''}
      ${on(E('binary_sensor', 'Lid')) ? '<span class="chip warn">Lid open</span>' : ''}
      ${on(E('binary_sensor', 'Grill alarm')) ? '<span class="chip bad">Grill alarm</span>' : ''}</div>
    ${L.why ? `<p class="why">${esc(L.why)}</p>` : ''}
    ${heroTarget(u, tgt, L)}
    ${foodStrip(u)}
    ${T('Program status') ? `<p class="small hero-st adv">${esc(T('Program status'))}</p>` : ''}
    ${heroFacts(u, tgt, active)}`);
  // Status strip, first on the page: connected? controlling? anything wrong?
  const conn = on(E('binary_sensor', 'Grill connected')), via = T('Grill link');
  const al = [], add = (c, t) => al.push(`<span class="chip ${c}">${esc(t)}</span>`);
  if (on(E('binary_sensor', 'Grill alarm'))) add('bad', 'Grill alarm');
  if (on(E('binary_sensor', 'Lid'))) add('warn', 'Lid open');
  if (active && pit != null && tgt != null && Math.abs(pit - tgt) > (isF() ? 25 : 14)) add('warn', pit > tgt ? 'Running hot' : 'Running cold');
  for (let i = 1; i <= 6; i++) if (on(E('binary_sensor', `Food ${i} probe warning`))) add('warn', `Food ${i}: check the probe`);
  const hl = S('Charcoal hours left');
  if (hl != null && hl < 1.5 && active) add(hl < 0.75 ? 'bad' : 'warn', `Charcoal ~${fmt(hl, 1)} h left`);
  if (pst === 'Paused') add('warn', 'Program paused');
  if (!live) add('warn', 'Page reconnecting to the controller');
  const ok = conn && via !== 'none';
  const how = bothLinks() ? ' · Wi-Fi + Bluetooth' : via === 'wifi' ? ' · Wi-Fi' : via === 'bluetooth' ? ' · Bluetooth' : '';
  const head = ok ? `<span class="t">Grill connected${how}<small>${L.cls === 'ok' ? 'this page controls it' : esc(L.why || 'read-only')}</small></span>`
    : `<span class="t">Grill not connected<small>${esc(T('Grill link status') || (L.why && /bridge/i.test(L.why) ? 'the bridge is turned off (Setup)' : 'is the grill on and in range?'))}</small></span>`;
  const tb = $('topbar');
  if (tb) tb.className = 'topbar' + (!ok || al.some(x => /chip bad/.test(x)) ? ' bad' : L.cls !== 'ok' || al.length ? ' warn' : '');
  put('topbar', `<span class="conn"><i class="dot ${!ok ? 'off' : L.cls === 'ok' ? 'on' : 'stale'}"></i>${!ok ? ic('off') : bothLinks() ? ic('wifi') + ic('bt') : ic(via === 'wifi' ? 'wifi' : via === 'bluetooth' ? 'bt' : 'grill')}${head}</span>
    <span class="alerts">${al.join('') || (ok ? '<span class="chip ok">All good</span>' : '')}</span>`);
  renderGrill(u, pit, tgt); renderFood(u); renderFuel(); renderProg(); renderFoods(); renderSetup(u);
  placeSections();
}
// Which sections start folded, and what their headings say while folded (the shared SECT block does the rest).
function placeSections() {
  const cooking = on(E('binary_sensor', 'Cook active')) || /Running|Paused/.test(T('Program state') || '');
  SECT.order(cooking);
  const conn = on(E('binary_sensor', 'Grill connected')), L = LOCAL;
  // Decided before the controller has answered, so the page doesn't jump once it does: Setup starts folded, the chart
  // open (it folds only once its history is known to be empty).
  SECT.want('setup', true, `${conn ? 'grill connected' : 'grill not connected'}${L && L.pin ? ' · PIN set' : ''}${T('Release') ? ' · ' + T('Release') : ''}`);
  SECT.want('chart', !!HIST && !(HIST.series && HIST.series[0] && HIST.series[0].length > 1), 'fills in as the controller records');
  SECT.want('journal', cooking, (JOURNAL.entries || []).length + ' cooks');
}

// The grill, drawn (ported from the HA panel's renderGrill(), page.html): controller (left shelf) · barrel
// (pit, food) · hopper tower (charcoal) · ash box (fan). Tap a part to jump to its section.
const photoBad = {};
// The grill photo is loaded by the owner's browser, so only from this controller or the Smoker integration's own
// photo URL (/api/smoker/grill_photo/image/...) on a host in the home network: "Grill photo URL" (which anyone who can
// change it could set) can't send the browser to a server on the internet.
const localHost = h => /^(localhost|127(\.\d+){3}|10(\.\d+){3}|192\.168(\.\d+){2}|172\.(1[6-9]|2\d|3[01])(\.\d+){2}|169\.254(\.\d+){2}|\[(fd[0-9a-f]{2}|fe80):[0-9a-f:]*\])$/i.test(h)
  || /^[a-z0-9-]+$/i.test(h) || /\.(local|lan|home\.arpa|internal|home)$/i.test(h);
const photoOk = u => {
  try {
    const x = new URL(u, location.href);
    if (!/^https?:$/.test(x.protocol) || x.username || x.password) return false;
    return x.origin === location.origin || (x.pathname.startsWith('/api/smoker/grill_photo/image/') && localHost(x.hostname));
  } catch (e) { return false; }
};
window.__gxPhotoBad = url => { if (url && !photoBad[url]) { photoBad[url] = true; render(); } };  // unreachable: the drawing
const FOODC = ['var(--food1)', 'var(--food2)', 'var(--g1)', 'var(--g2)', 'var(--g3)', 'var(--g4)'];
// The suspicious goose, the owner's own artwork (a 542 x 1000 drawing space).
const GOOSE = '<image width="542" height="1000" href="data:image/webp;base64,UklGRshQAABXRUJQVlA4WAoAAAAQAAAADwEA8wEAQUxQSLkeAAAR8Ids27ct0f5tG/uBN4nhcCdKYTIyqBSGg0mUNDgyMjhRGIUjhWESJUk+P3xoZGjoCSfCBx+aMAmjcHBGiqEoLAqLSJmhSEySsMHBMAx/EIphYtxyHGzbH/ft7Xlf13ke1/wZEROAOgwAk5euf3HP4a+PHXhj8+P3zwEAJmIwJzFp2e6jIx7vmYOvrJwHgDGIBXDfZ7adi8bMWbZ9+cP1MwAGBywS89+1VSSPUyql2P7h1eUAEgcpEuu+t4qbVJHtQw8PA8GBieA2O7txFdv/fHYGEByMiOH3XOSJlIp9dvN1QHAAIq7/zNkTrmKf2DgViIGHHD7o7F5Uto/cTzAGGzLec3aPqth7lwHBCeEVa42BF53du5L12gIg2BAjJVwxBass8Jizesgu9o8v/hQIXg0jEWNec93wjOGfAABZX8T8i5J7W8X+/n+nAsGxSEYERs9YsXHbnkMnT1749uu9W397LRCsLHLoc8s9r2IfWzMEpDGJ0dPufHDHV+c9/pNb5gKsq4StLu5HFfuLNVMx9tTZ923/+GuPWXLRmCXLPvcUwZoKLFFRX9iSfXTb1q1bt257+0jx6Fwkedwq9ltTwXpiTPrEct9KHqdKkdyksj8cIqspsN7F/aw8ZpEnMnsHopbIG85KfdWbyn4UUUt41cXtr3J+DllFxJ25uAuL/4wqItPf3Q3W5flgBQXus9QN2S8jKoiTjri4G6VzM8HqCay13JXFGxG1Q046oi45OMTaCfyX5c6UyhJE3ZDDJ9Qhzt5cO4ENLu5Q+SDqlhw+aXXLpevBmknY4OJOlR9AVAwxdETqluwtSBUTeMRy17xN1guZPlfpGPmbaWC1BO6V3LXKcyuG6TN3kO9B1ErgPsudW/xcvXDoy276oFoSnrDcRYdJVgk57bi6SP5uNuok8D8u7qRyJ6LzeOXxkNNOS13k4nuRuouRUhDjZkRKQQa2ubiTsx/rKEaQGDulNOXaayenhCsT836UumoL2D2MhNGzlq39ry2v7v3i8OELFy+eOXTk47de/r8/rlu9fMGUSe+6uJuLd3VPEMC0RRv3fHXGTV88dsxyR8v70a0MAsNr/3LMY+acS9E4S8k5F3e6fJBdwgTgrp3nbKsUSW5WkrrsVHRIADMePWBbWa5V+fspncHAlE3HbRe5YuVLc8BuIPCbQ3aRXLVyXtwRgWtfsotcu5LvQ3QBMecTS65geT1SBxA/O+os/9uAmHrY2XWc/Wwn8G1nV9PzHRD4L2f/G4Gc+b1UUa+DbLnAVhdXc/GHRMsRw8elepI/n9x2gZUurqmT09uO+HNV2Xl2+x20akqe03LElBO1taj1pp2srd+23uyztfUUouVmnK6r4pdab/qp2noHqeWmfFtb+1sOxKe1dSjIltviUlPyt9ej3QL31tbIrYhWI6YdtyrKxXchtRoSdjnXVPY6RLsFfm3VVPGLnBRki4HxmVRR8icAwBQkWyrwoEtF2dq9ZslsjJkS2wgcOmTV1Ogzn+xau2AGAYAp2DaBO0eKaqpkefTZD7asmQsADLJVEHjOpaZsqxTJti9+/cqqnwNABFuETPtc6mpMlSzbvnRgx9IZABhsCxCzvrXqa7RUsm2f2vnwNADBlkDg9hGpykarFNn+fuevAwi2AxLWuKjWRivL9uGN1wOMVmDgKUsVZ1tF9qn/vwkItgAQ+IOlqrOlYo+8egcQbAEGHpFVd7ZV7JGd8wD2Hxh4eMSl9mwV++LTCew/MOFXp5xVe7aK/fEw2X9A4OYDVqk+W9nbEW2AwNQX7aLqs7JXI9oABJbts7Nqz0X/msJWAIm0/oRdVHkuXou2DGDGppOufumryW0BBjC86bRUd5Yfbw2AAbzoXHs62SIgbz5jVZ7tFiG518X/RgiscXHty4fbgxw+adWf7muPhE0urv2iT9ga5NSvNQD4brRmYKXl2i/+LLE1iA9Vak8690u0RmDhj1LtXfYfkdAef3R23StbdzDagoijVtWp2IfuAtEed6rqVOxTf5gMojUTtjq72pXt8/8/Ewi0Jom36k3FvvzSzUAiWgRDn1p1pmxf2LEACKJNiWu/GEOqK2XZZ7fNAUi0K3Ht4VHFVj2pyPa3m+cAQbQtOfSPkiWf3XDCqiGpZNvnX1s1BQiihRM22fa7Ny66rApStu2Tb62aCSCIVian7Pr+8Gpgu7OrViqS7fN/e3AmAAbR4tcHOHTcqhZJJXv0P5+9exqACKLNSSDxFrlGpVKyPLoceePJRVMBMIjWJxKedqkNSR47nz3wwoO3TQGAFEQ3Bt5xro3Rl77++5tbHl0yjNEpSHQlceNZqy6ki7//xc0zpiaMJiOILg3cbrkuiz/EmEyJROcG1qlUx15GkCQ6mdjj+tgDEp1NHLYqI3sHEjqbmPJ1hTzTbbPPVof8IKLLFl6sDXnkp2B3BZZJlVH0IYkuu9u1IT+G1Gl31YZ8bibYaXfXRvHLCHTar1UX0sWbyS4j5l9wVWRvwxC6bdq3dVH8yU/B6LQpx+vC8sm1RLCzQByuDMv+YCGQ2F17XOrCkn/cOgwEuynwO9WGLfvEuiEgkZ201KoOq9hfrZsFILFziJlnreqwJfv0zjsmA4xgpyD4tnKF2Mq2v9g0FwCD7BKstmwX1YatIvuHA0/cBgBM7ApiynHJcp2q2C6fvrBkBgBEsAsQWOOc/c7ZKrGlbNtnX980HwCCHQBiu/1W2m9ViW2VItuXDv1+MQFGBxD3PngNdjnXymjlYluHnpwFINpuTHJz3diWsu0fXruHINuOEZOwsXpsq8j2gbsAthwA4rYRq3psK8veORXRekA6WUe2JR9ZiGg94nWVSrKzzywH2y6w0vXk7PxbRMsRM09Z1WR55JeIdkPgXeV6cvE308m2e9SqKBf/te2Iqd9YFeXiZYhWQ8JW57r6gGw3Yv4lqaIs3w62GojtLjVV/ApSy3HOBamqvphCthqI51wqSh6Zj2g5TjshtYvUZi5e3HYIrHNpF6uoxbJXth7IT1xa5YJtFbVV8foOwMKLRe0hb1z8yknbKm31WPsh8JRze2RvA6Y+tPuiXYpaaV0HMCZ9aLVG8bHhADBr0yHbWa2TfVcHgLj+pNUWlu9DSgQmL9v1ne1SWkW6vLALEFh+uagtiveTBBOAmev3Z1tFao3io1PBDkDCf7m0haRlSAAYBHjTM/tsK6s1XkCgEwOvubSEiz8midFMALBo6xHbzmoB6dIcsBvI4aNWS1j+LWIMgEwAcPe2E7ZVinpPpWgc2c+B6MjAgh+klij6ajI5FgBGELjm1zu+sO1cpN6RSrHtLNmWsv8+mZ2BwAMqagcXb0SMY3QQwJRFz/zjB9tWliZOyrLt439777xtFdl+dwaI7kzY7NwS0tmZ5PgAMgHAgtWvnrhs21IpUjNSKZJtXz724sqfAPM2/GPE9o+fP0IQHcrADud2cPFfEFcDgAwCmLRgw85D2aOVcykad8lZHvPiwZ0bFiQAEQDmPfrkI3MIEJ1Kpndd2sHySsTVjWYiAEyZs+yPew+fd7MXvv77n/9z6U8nAwATAQbGDqJjiesOu7TF2VlgIwDIFBhz3vI1T7301ieffXd2zFMH9u16dt0984cxZkokrshIQXQwMe+81Qou3sPEhkaTjMCV0xVxxYggiSpMWJ6lVnD2RsQEjEmmFCTGTaZEoiYTVruoFaQfF4ETVMdM2OLSCi4+NETWHxjpY6sVXLwNwfoDMfus1ArKfhxpAEBgtYvawFJejhgAkPCySytYOr8IMQCQw8esVnDxv2aR9YfA0lzUCi7ey2D9IbDVpR1c/DxiACCnHLbawcX/g1R/CPxSbaGiB5Hqj4FXXNrB0o9LkaoP5IzTUjtYPjsXUX0IrHdpCRcfm4OoPsbkL6yWcPHR6WDtIXBPe7j47z8Baw/kBy5t4ey/D4PVh9ul1nD2ngRWHog3XVrD2bsTWXnBRSNSa7h4N8m6A/GBSns4eyuCdRe422oRZz+LqDty6JBLi7h4A1LVIWFju0h+AlF1xMwLVotY8hOImgOxU6VNLHk9Us0lrnS7WMr3IVUcOe241SqWLi1BqjcEXlRpF8tnbkPUG7nUahnLp29F1BumnbRaxsUnfoqoNQRfd24bF391A1hrCZtcWsfF/xgmK41YJKt1nP1BAmtt6HQbOfsvQVYZiJ0uLST5L4mssoR1zi1kZ7+CYI0FfiOpjZy9GVFjxKzv3E6SH0VU2dDRlrKU70bUFwIHXdrJ0oVbETW2p7UsH7sBrLAX28vZHw+R9fX7FnPxTgSr6+E2c/YzSNW1otWU9VtEbS1qNUs/LAAr69Z2c/HRGeS/E1z8PoNVtajtnL0ZqaoWtp6KVyJqamnrWTo3D6yoNe3n4k+vIevpmQ5w8Q5EPe3uAhU/jKgk4kAXWLqwAKwiYupxqwNc/Ekiayjwi6xOcPGziBpKXOvsTlTJdyIqiPirSzdYPjKVrB5y2nmrI1y8HVE9gd9Z7koVr0BUDmP4a3WHpW+GySphRHA0sMnFHVr8IqI2yEjElafe9p3UJdLIIrAmmAKjb7z93j/s2n/s2LGTI+7Y4k+HyFpgEMDkWatf+eikx6mOcfHjiCpgBICpq7Yelm0rl6Ix3bXSmRvA7mMAmLv6vTO2rVIkd3fxXxBdFwSmrXnvvG1lufOlO8EuIwks2HradpZcg8X/GAp2VwBYsvuSrSLXYvFqREcxgKHlH9jOckXKx6eSXcQA8MAntopcl8VPIXUQCa78zFaRa1M6cx3ZNSSw4qAtuUblpxHdwgBu3WsXuU6lM9PJLiFw44uXreJqLd6C6A4G0vrTdnHFSj/MIbsigMX77SJXbfE2dAQD07ZmF7ly5YszwS4I4O5/2cX1W/w0ogUYDE4EA1O221muIR27juw7YjSbI7DkkCXXcfEqRL8FJj/0+lPXg00FpmzNLq5laR/ZZ4H5h2wfn0c2QmLx57ZcUfkORF8l/PK0sy57LxoJYP2PznJFZ/9ffwWWXnC2VfKtjKtLmPa6XVzV8snJYP8EfvG9ZdvFr+CqGFjytYtc2fIqRN8QN5508ZgauRkcXwBPjri4urPf6B/G0D4Xj138biSOJ2Ha61ZxfUvfXQ/2SeAZZ1+5+GGkKzGw+KiLq7z4AUZ/EEtHpHFI525BGiuAdRecXWl6D+wLcupRF49XPjIXDILE9N22XOnyqRlgX2Czi8dffPpujHn/cUuudnkVUh8EbrokXYVlv73yhrR4t11c8dlbwT4g3nLxVUv2hbPZkmtePhxgzwWWWm6yyHZx3csjN/YeibecG7ElufblhxA9h/mXpIYGwewXkHot8EcXD6zFHwXZW+TQV9bgIn83Ez0WWFY0wFi+pdcSNjp7gC2+G9FbxNsug80zPUZMOmENNm9OSKTEqxseGXQ+nQASAMirWZQ90MpfDZENEfjVk0/MBjmuwIPWgHPqBjRETt4t++xGII0n4UmXAefSoqYCL1k522/PAmM8vxt4vAzRDG4aybJVfGINEByYilciNbTFxaOL/e5CIDgq8JA10Dh7bVM8oLEseeSleQAiGLjLA272w03deNIayy72pZ13AkCkOdkazJbn8VjFzoeeWjoNwD8GtXUuHreybX/96Rtbjw9qTziPz5ayPABPwBaXq7EtlVI0qG1rZCCegBcGt7VNbXIezIpXNvX4gCZ7GaKZVZYGs8uLwWaWXvaAdmZWU8NfD2r/vIYN4XOXQaz4IALNcrsGtH2NYbk1mL3a3Mxz1kC2trGEl50HssWNET+XBi85zwMbAvGuywD2r+HmAotGigat7NcRaJx4wXnw2oI0AZxyxBqwpPsRzYH4xSVpoJJHpoMTgIR1HrQOcUKIGX/WYJX9PIjmyWlHLA/UxQ8iTUDgMWcP1PL388AJIP6mMlgVfw5iQt7ywLUZ8W8F+Y6Jem3AKj40mZyIwOZBS39CwsQ8MGDZC8EJmj8iDVDyAU4QMXTAZYDK/k8EJjZhp/LgJJ+fBU4Q8RtrcCp+A8SETTljDUzyrxkThcB250Gp6PBksgd+JWlQ8pMITDzjYw9I8oVpYA8ElmtAyn4ZRA+S3OcyCEkjtyB6AYEl0iBU/DcQvRl42WXwURm5jdEj5IwT1sBT/DcQvRq4x0UDjnRpXg8h8H/OA072DhC9y0h7XQYa6fxs9hKIaV86DzR+GoGeJn72rfPgIh2fSvYWAnd86zy4+LcI9Hpg3lceVOW9IHsOgRlvWQOJdH4uiD4k8JrzIFK8AYG+iMn7XAaQ4g8Z7A/MtTx4St/NBdEn8zSIZK9BQr/M9QBS/BoCfXPdCWvQKD4+TPYLiL8oDxjSpSUg+jbhIWvAyF6PQD9PPSENFNmvItDPgY3Og0T2x1OCfUXOOCENDsXHbgDR34ENLgND8bHZIPqcHPrcZUCQv1uAhL4nbh+RBgJpZAkSWjCwwXkQkPNKBNqQiW851588cj8C7UgOH3KpPXnkfiS0JTH7tFV3cr4fgfYM3Pq9S83Jl+5HQpsm3HXRpd6yzy5GQrsGlp91rrXif96MQNsm3PKli2pM2R/PRKB9A9e9Yau+ZO+YhEAbB/D4Sau2skc2gkQ7k5h1TKoqZZ9aDhJtzYT3nWtK8vtzkIj2TnxbNZXtZ4lAmweesKpJ8skVANHqxHVnpUoq9ttzkIiWDzzjUkWSzzwMBFqf/Mk3Vv2o2H+bBRIdGLi7FNWO5KOrgEA3JjznUjcqLlt/AhIdSaYPnStGxd7/CyDQncR1h52rRfY364AgupSY/alzpUh52zQw0LGBye+7qEYk/RYIdC8x5WW7VEjxFiSiiwmsPmmpNuQDkxPRzSRm7ralqpAuLADR2QGs+MwuUj0U/xcCHU4iPX7EVlElFH8MotsDmLrusG0VVYB0fj67DgiAy3f/YFvqvOKNCHQ/A8ANT7xz0Z1fvG9SsAIABgHMXvqG1WnSxQUgapGJwDS507M3IlCRDE49bnVY8f6hYE0A5J+du0u6cDOIukx4zKWzVLwagcokZl+wuip7BwLVSXyqrpI/nUzWR2C9S28pqyXkUz8DUZ/ET89bvSTbyqVo9Lg0Zi9J+S4EajTwuksPFZ/b862vrJLHltzrKt6IQJUSi7N6p/ift2Dm4nv+963Pjp/90eMuI+e++Xqkh7KfR7BOQOxy7hEV7/spJmHsG25dvmrdpjH/a9WqpYtuTFjv0ivZ2xlErXDeBaknZG9PCDCCJBokZ3wn9Yb8F5Co1sCTzr1QrN8BxJXJSOMNEoG/uvSCsncMkahXxtAe5wlT9sllIDGhxM+zNHGStwNEzRLTj7hMkORP5yERE0y84jJhsreARN0S845bE1LsrdcgYcLJWeekCcrO/wkStRu4+ZTUnLLPrASIHiQed54QZX+7DEHU7yR85NKUsr3/JgTRE8TrzhMg+/3ZCNQw02eNyT65cRICPUoOH3RuTL60iQjUMDF0xGpGPr/5BoDoWeL6gy4NSf9aCBCVNHysIfnkXCCIHiaue8Nqpvg5JKKWbrrQUPGzmET0dgDvujS0M4hKTlhmuVnNJ9HrCSstNfM2Kuph50aK95LoefL6S27ow3oitjS2Fqn3AOxrRv5nTb1jNSGf/gnYB8Szzs2cmApWEnCsmeJtCPRhwkqXZi7MryXihh+akZawLwILLlpNSCuQ6iiwtDRSfHQq2Q/ENUcbcfb6Wkr4Txc38ick9GXgA5dmtoO19LxzE9ZCsF+ebkb+LIE1RAx9ajVQ/Fnqn2VWMxeHa2nmJTeZvQkJ/UnMzY3YvqeW7rcakC/NB/tm+JjVRPH/IdVQwqsqjRwG0S/kOy5NZL9Psn7IoUNuonhr/yBhu3MT8okZqCEsuCQ1IC9H6qPNLk1YXoyon+BaZ1+9fGEu2EfrrUaKt9QQ8bbVQPb+IPo2sMLNygfB6iGuPdtI8Z+Q+odYVKxmLs4HaydhpeQG5bvAfpo30oyLn0JUDgMvOzcgX5zeX1MuNCQfIWoH1560Gtmf+mtyU5buAOsmsNJyg9lbkdBGxbsYtfOGcxPyYy0lX5xN1gzxs/NSA/LlxYhWcvH/I9VM4ElnN3L+OrCvrmlO+n4uomLII1YzR9HXxPDFxlz8PoLVEvh1kZt5F+yvRaU5y88iWCvEGy6NFG/pr+Bqy80VPw0kVgm5KMuNZq9F6qeELc7NWfIr0wAGq4OBN1wakfzrviKvOWRNgCWfeHI6gAiSNRFYJrkZazGijwL3Wp7YYp/dtWIWADAFa4HkQTc2srCfyHRowqxi+/Te55Zcj9GMFOy+hA0ubur0LLB/Ev5geeJVsm2f37P5nmkYMyJIdlhg/g9SY+fn9lHC3Vm9YFulyLbPH3ltw4qFQxjNFGQ3BWZ8abkx3YHol4RFFyz3rkr2mJeOvL9lxU3TMGakYNckDH/s4saLVzD1ScL8E5Z7W1LJxWOeeHPrA3MmYXREkJ3BwIyPXTwRO8D+CNz6jeW+lEqRbPvH0+/8YdXChNEpyA5gAL855uIJlM7/DOwDEst/cHE/K2d59MWv9mxaPJsAwBRsNQYw789y8YTKexPZcwTW/2i57yXl7NE/fLR15fRJABARbCkG8LOtFyx5got3AOwxYspLttySUimy7Uv/eumRxVMAIAXbJwjM2nrWzp744l0J0VPEte+5yK2qkmXbl79+b+OiYQBMbBMGgdlbz9pZ7kHJe29EsHfIaz92dgtLJXv00d1rZgBgsCUYABa/ctEuco9mH78bCPYIyT3ObmupFNn+/rU1NwBIbAEGgLs+umwXuXeLtWM6wN5I2O7sdleW7TNvP3AjQPYZAxhas892kXta9vG1RLAHAo+5uP1Viu3Tu+4AyD5iAGn1QVuSe13F/uB2IDhRxIJLUgfYlorttxYD7JsAJj98xFZxX0oe2XYjEBND8iMXd6ayPbJjOtgfAQyt+cKW3LfFPvXkZDAmIrDCcqcW++htYB+QSKsP2kXuZxX78CqAnIjXlbvFyj45k+w1BnDPZ7bkflex9y8Fgg0R6YBLx9jZ29FrAdz2ni25DSX7jQVAsKGpR6zOkb4IsJdITH8hW3JbSv5x241ANELsV+kef5l6iQlYdcwublEV++zvrgV5dUh43h2kT6OHArjpbbu4ZZXtI/cCwasi5nzv0jWX/RQCPcqESZsuWHL7Ktt75gO8GhCr5Cx1hlSyj0wje4TAok/s4naW/MPTk5GuBoFVZ2wrj1mKpHZSyTnnYtv/mAuiNwOTtlxykVs72wd+AcRVgJj1x8OXfJUlF7XNFXXmw3sTiJ5kYMEnttzmys6/D8RVIADc+uCGTdteeGHbG3u/PHoxe3QpRWoN+fTuP734xw1rls0EQPQkgYfOO8stX+x9t4AcHxjEOIeu+cns3zy186Mztq0stUP2A7gig+jJwNCLdnEHFv+wAYjxAWBKiSQxzhtve+S9b2y7qBW0gkOMlILo0cCsjy25E4u9+3rE1YyTY6aE0VPv3nQg2yrqAamMV7oaFf8SCb0cWPAvZ7kjVfzPJYimrkxGEEDc/Nwh21kTpOyrzblIuoKyP51C9lJgyfcu7tDiy4+AEzQmIwGYcveei3bRBEi2jh848Oauv/71r7vePfDFeY+tknPOss/dAqKHiTvPu7hTZT2I6AEAZALw8+cv2EVNyf5y45JhjHfurx54+u0jF0Y89uW3bwLRw8Ss71zcsfK5mWBPAGAEMPv57201U3x8bQCIcRKjY8otD/zvtlff2LZxIUD01lvO7tzijYheAUACs3dcttSAvOcGIAUxXkYKjJtELxM3Se4gvdZTAANY/JFddDXF70xGQrNkpJSYEtHbgafcNpJKybmUIkmN+fUeAxjAI1/bGl/xF1MQaNeE15ybkkq+YlHPKMtXqVzUzI6eA4IY3nrZReOQLt+GQOu8oNKASpF8lSrqgSLb50/s37X1ySe3vLL748OnLtq2VIrGp+LbwZ4DEnD7PrtoLGU/iUDbBpb5aqRSPPr8F2/++dkx/7TnuGwXTZBkf/vimukYL+et2fLuWY8uRZJsScXeDKIfmcANp+wsSUXezWDrkLHXuWgslSzbPv/JzkdvnjEZ4xyetfbNC3aZCMnev/o6jCYjSBJjTl+44c3DlzymJNsjvwfRpwHcuP28x9T2IRLtS0zba9uSPOa5z55dPhdjkmlsjL759+csNVbsfcsARCLGzZQw+poFK57bd/IH2754YvsCEP2bgLkb9n9z4uBztwNEGxN46P0fPHrk6BtPr5oJAExBkrgiyUjA7L/aakbZpx4FGESDJCNhdJq3fM1D988fAqKfwMAVSbQzAdxw59IlSxfOuBYAyCDRJAN46JxLE5L3zgaDaJ4RJK7IQJ8zCJCB9k64MlMiJpDEopMuV1fszUNI6EFGSkGigjlOTHTCghPW1RSfXgEQA3rCwnPW+Iq/XIBEDOwJy7I0DhW/P4zAIB9Ya+kKkndNRmCwDzxlZ9kqsl8AiAGfgdUnPfbh+0Fi8A/Mfuaz8+e/fOm+BBIDJABWUDgg6DEAAPDNAJ0BKhAB9AE+YSySRyQioaEmU3sQgAwJZW78W5hMy61sQAORf4fvDyp9o/HP8pPn+t79q+/n5R9aicL2G+E/13+A/Kf4mf2T2o/nv/H/np9AX8P/k/93/rH4/fDB+t3wM8wf8q/s//B/vPvS+i3/R/iB8Af+K/2HWbegh+0/pn/u38Hn7Xftn8C/7D//r2APXU4Kr/geBv91/x35h+jP479U/h/7z+4f9356UTj5J+B/2/+I/dH2z/6/hf8sv93++ewR+Ofyf/Hf239xf8F8cf33cubr/wPQF9ofq/+5/wX+W/Yz48vsv+X6X/03qA/rl/ufbD/m+FdQE/of+C/5f9+92z+t/9v+d/0Xqh/Of8z/5/9B/qfkO/l39q/5v+B9s7//+779m///7sX7W//8w6C6LDoRFrbd/7AxT8dae9yHKU8TWraZAk08sXwS542V267/a+EmzxNPix5nyYotTVZDx1GWWOJJ+5Jp4heQ7t/QL7jJe21Ii8NI+70q3+KW/+l//8KH53lQXwEr9XlL/ZsVVoBwg39ocSNCVWU2vUqwK7t7lRW6oA7S5R3Ysrf3ZYvHIS2jKg074fTpGbMkjuz+TLj7j+xnkw1YlukPW7FOB+sctH8Oz4vGj8wc62IYH0IAfj+S2S3QBugR57oHN0aBrqkwYfG4vdm5evLwyikTISLw47JCHpvZyyzuRuc1hdJzlTH+snqqlpAA0HvA9oMdA5aIn0aoqIV2zAQ8PYVOGYyO4nqEywvPRcmZvNbMgVvPmyDznYNr16Y2xhFivgspbmSonQ81W/fw7gjEvZyMWSCLE6jlVRhgnDjK9z0tgadPy8RTyxnVta/k18t3iN18k+F7BiIbhC7C9jMKqSZKTk/c+OpvKmGF85eEONuvW62hd/l6pRK2mgtDFk5QDbSEgc5LKoVltCbK2AwxJtvdLQgAajMqn0n08dCV57C89NB7QHEuaYfT/Ricds9WOMiEuOAFtEJuii2NExU3mqDA43qNGp+uATaDnFwaq0ODRZ0VlNCUzceZScp8Yynq2rM+WZ02GIHuIwkiiHs+5+yBGcPEEZUrIq9sk6n+6EEjQj3qbuSMsyusa7ESpvKkILkKBoLQzv7oYRpnbe/2ZkSaeWL4hFux/sjanF9Jg7bEgCJJr+n8ZZ0NPsgUUeoWNQs1EscbFnPxV6cmE9S/ck077a+03mm3J7BFMctrI90I9SjKjfY04EaKy6+QIs9iye/vNP3L6lUsr2pf7OyQC2QYiRfoq87uywQmp71IwVQeI2Hjz1puqEcMO1hjjnYaw1+Is8PBIjPIpTR2UnzkF/owbYKyCI6M+781exXelw/IH3P2x+km6cElPOY9AmDXo3vCNocLO626CWHyMyJ+PUejcTZmqAj8uQWzPZeAQF7u1ZRT8hOr2BrnmLtgSRLjv/p/xsGtBqJx8NztCeob+xbGBGvirnCMBnvaIikl43jg/4Dx21ROuOjMFk/dzv6+LdaF1mlMewhAKfHzFXsj11bvNJdQ4ZtJXphprRsZxTHZT6I2X7wlqc1W9QDsM8e3N7xjw8b2wBsdyoTe1cH96YDVRIIoxHB4ASC4D6osIU7+Em8UUSxsx6chzVjNSxSSAq+D8v+3EABMrdDZlTZyqOgd586V74J6ku90nQ3y99wgT1bYXAbslA9hsOiqpQ58PZnIsaqYMNd+qmHmZvZDPpP3r1/2xvG1vdF2h4kWgfipf6Dz485NMQfgQ2fXpWvUgSlDnpqJaw4FhaU7u/2iFTVYVahoBbrmwcHLytQJrjEszKQgqB//zrMm3lJkru/kmnhuGKv/+D0Z+6Opf10Jv/C65BALTZJAaf+0z3+mqv44lAKV91PXs/uHPSe6eWL3+TFHsxQRzd/oP/tX8g9nzwm894grHf2pK183kvLYk08sXv30VU8S3cu8+6GwwTF0ABGH5GbHpBfESpszhBJtBD82k+nZqEnJSvgIqO3wnYviJDjW/ZCMvsBm7shAfNIwiWHn2g29e3FOE4iB2u0rbAEHxDue8wryFUahTT8PEfz64n+f/+S/gOv//7jtnab3S3PhIr4WFKeF9AJ8NT8H2bvfgmDyFE7PZNDSlhfDqmjiwISbwBKILWrh1jZ1sYEi5itlzGe+V8T3cwdUPyCDM1seHieBLW4SwW5Gfaa/qMWSnMB2PTRO1axWhXG6EBFhhKtKm8sXUAD++S/gQBOFPIQqBU9xcvPSDGnu6XlSwjSJ5rx+vCQ07/biCxqZtgebz41bPi7uxgP9Ss73FjG+H7Rcwv8Es6FUs3IIr/5RylxSwXrsKleiwP/Qgxwza74BVHfbA37Qc+PdzbZUOreMUKnMDo7EeQwF9eXdaTJGiEYquHudo9t/DfB/OJ4CFjE0SXpwxrgAYeGtUVJflOUKd/kTjX9OGtLfKEamyzafWm6sDyM81GIRiOmm8arcJFFqsbaT9n1yRLW6XUQnr0JrF5vL4o34XQKUEXW/2UNg6zCS6uqyJMouBy3yG8C6V9/2/uv93ACQfvLTQ2EUjCFm2g5ryFrT6DH59YqmM+QpIufrHvDnYWpH/X/fV+E0HOGt/SY8RupQqOXyLYLzjzA82ComJmkJL+FEaZx9k6vAmLuxrlLY5zceHkHX6lmDVWDGDMCAx3PVjwblvqmTObviAWkZdwDvuMVVvapdO4CnI1oFA4MZrvKV3iI9CEO0ImnuJrfMtoMASUSAcUu/dpfIlhpDwErFT/wWec2p2XgQ5tr7YncIA3CkL8tsubl1rGjheDM9A/zY4CCSJddqUQ5Gf7O3UWN27ld4zJICToNJSkNzTXs9u3W0JdV4SIJ9lHuIH6iqtZLNiH+/X23M3WYsuRUToq9IEJ73YMhOYT1RI4E97uPtKD1htLws7ntyYlBFCaqnlHZS3+zTBz8flWJ5ABvvu7dALqe5EHlnFtdXbH7QN1qqYTqxqQTlNb4nXDHd+6KQkpJtNgrLLJUnt1OG683wRbkJiqmtSKeqNxN0p1KzzOzGAToEcPMMFN9S3iyluQujjCS5BIDR0Yikh3k/aRD7QYlufoWVzCDXw5gAft+roZ39cvuZnSe/9vgruTgTTJcV7VWeAnCEMADVHY7vZAlX+Tp9KGhoKlOJ+Ko5yGdkGiZFIP0yN+nFJbLzUg6b33cy/OWdbGzrkiPMuZjVOKTv1xQZ9Yvo/lJ9jodgEkqJ+Ev/Q0L55L/9G7TB1roIQuH7Auk+cJCbAxDtXna7XvCi/2QIf+6PiIZBbF+el2jr9E40DQlu14bwDJ2rQyR/TvPjH0CtPu++ckoIepS5lNR8U2cpyLRmxjoLuj8lQsCdH629l1ijEjxt8P2bCQocHG+2tVPZOgxkSFj92qFYnF61zRwEcEr/PlRbDhOiWKwzlfVDAfFvlyv05vAJMjTttYL7bJwMG93GjKr3Owl2e78/OzaLubKDIOabCuGJT6qzgZ0vR84VByhKNOmofA/LML7WWU0jwwWa5jMcuDNAuT7jgcKuIcKYDVGcxDU0PL9QrUPFpFcSCJWtmr+Y7lu+1OzN5H3NUeDDGymruHV45Fxsbtf/IfyuJneZbx1DRhBJAJxKVsVuQYeHQvlkLjYWNRtBj4MhOK1oXAzE4rR7FJnKWRVpB8zTwRB/Oa32Mz+S1BnBLvA17m+KexcJL5fd7QbNXhAhSsZW0uKLSYW6oRzi3UNzuAh+57HcgyUBNgU7++C0xXo23xFXFnpyyeq7e8xaUdjMZOVkfQ+dBHzzGFZelNwv2NLOVx8daXjOOO9xlfT8qixhYVyFjhVBv98szAHUUUCXyh3E5ovbTrfd6u1eaBOVONV+9C/0dd2Rxcas1IfH77XM9YJLmVuU43KvXX5h3w2FHSE39ZSZNwTqwSfafoSPF8ujs5OC3+nC1iWTZsbYDcVRktIfmQdhjDsyEJpTXx937GFTVmOeagu2KNzaKlnX0uA7eT+v41i2ThZCTvI5zZ06VdLv6ZdzPNXM8pidrUOMTJSpqv2Mjvoc+TayBQ7jBXcwB5mpxFRjz9G9fWMH8Eae+9JPLv4c8JTUS0uRqXGnSkCd1M7w3ds16NzYcn+ShYGtA+IlAReew0wxB8XQCkeY6AQDaIa+LyIx8RlJKHepjZr1f3ZIzd+OXSBNBj4NVwKzGCYBz8LWMt28wP+6vsywzYA7PmvKTnyJqGC9qR3R1KsLy9oH3bwng1ZGR0EcRYGQT5K9LMp6MnXdJJ6uPX+RJOmxqe08FsCW2JIy0s2/nYnxnrLuh7m3rvCO1CPpAjMbBfYs3EhMg8BjRL5dJ7Ch5N+i2wbFObvl1607DYKHkYPhiZjuh5EJ5Vp55AD/GBWC2WbCZcEG7/YtvUUXyCHXiLHwYFeJiT6xJzjq9nubi2ZKUeRTYZHBuFhjgE0VThU9lCeOKdMhOmz9QAy4iErs0uZMQcyXx+5+nv0NcwXPNyWWfKJzIAkJAO3TZe8QckxbkwxhLaGU7FKNlz9T6nhEqIUDETtW/mRORbpoecN3fMH+L8vKL+YMk4uQCIZo2FZ2U5umj+Q8mKFNXjvRJkbgr3wFpqjiEESgltQM5HMAgcsflMXvGt74JnJve+lmlZ012bd1CO7mPjP1yKSpWrYsDRWCs74bq0pBO7F7RtSH2i4+vOfImICD45fXqUoXU/b70dfS1NEqgHM+Dz6edw3IdGNhj7TK5ZTmM0N05hyfMXgJWjjUBHg5UWchykIKaVkyXm3G8+9HDrJtDc73Lng23lNX/E44QxW0my77sHUkYQd6nW7Va2FtqidGtCO3iceBZPT7BRo5CO02b+CyZ3A1gbXXhy6YIpQzPTvJtRrj2Gqi0GlgAZj9q02k9EGkQbqhrVgbmzgZ3hTF3j/4KJNg/EnlxI3ng9yrbNoi2zfjObFgVa0JdldnvHm5GFy2JL7ewraPsY7Rjl3LmwbMo1SDEdfqwTfjdcjKEqgGgAhRJS27YRCs6jDpoCe76qMMPB4N9DjIXFVpimGwun+Zao6IJwrPsvPcR0xZiJke3thjs+BTYF0r/ZfjNdDaTwJW+VYnTbBhvT+ASS6kdpNCCzQAcRZUF2XOufPQ0EVxikBV5eq+8fdTuRXYx+cYJ390I4laoSCa0oGEOnhMVjUK+N/EtEkohAwPeqtRDfcLxKPpbI8YrikRI/BFNh5qmjQBwuMqNUlVsHqK1ETRS5g42HMDYmV7GZQwpX1Fe/FPozwrQ1mvXU7jcWWODteXGLC/fPhn5C5C+/v0aj8eINZlJO0Npx3H7rTuf0rqMffV+Gr+S07w/0p/F7rVZNGXV90e0LtMNuKHvO7Omi0tbeld2YS8TTA9axl878JIvwbSlwYPnhhbJuoMoUbDtyKp5I0bS26rPOXL6IZc3D/HhrziQLy6PI0RszP3jIknTLi9V/peJpak7QCil0/vAR/GxjthA7hlWTDvViAyuIqtGRgoIkDo0BXwd9DdZl7DvvPvTHsfArcPHYn9b4jVTIzgrZJD4dU5SfEsFaHkbMQjeeoMCOOrT1dh68yRqu8d8oLWOc3c5/WgiltQ2kt8lX5XWp13s+hX81XQ2s2RkGARc1K7mmfurP4/QkQLeSNJlQPS1relpQhYaZFymLt3BSSQipC+CUzoV1J5hQS6YAO0VtPCod1Nwa73n2cIsUfUgLKXUVvqrJ2i0fQ6in/6xOh6cPToI2+us3ZRV/ZtCuDX6D+U9BfQ9Hj93SHfiosoN1vSL05vNk9K3Dv+EI2WoGKgFVh7+LSbjnb7Zw8GU67udao8cL+2+g5yqhVAtwpq+J09Vo7tKtlz7nNBbiHHI0+XPwOQ1dkGknYqD6CjTDwgOMNUBZqfg5PpHIrQHJ6oJHgN2lvSCkJVmIv8x7yyVexZz9Uc0KRiqgTWeiuCTQH3/wgSru0iUGxGncFNs7avc+b8z8XLxoL+ibRDCFfUBXc3BND7YEhwwJWzGSgcnM3fUjFjGKxQoC0hKy0kbaqMIhlkcoi+BvgO8s14HFUg8vXXGUL66YlqnYEh8fiDyYMk+piDvvkr3P5FOSBA/DJkfn/c5a4BcdR/9n2J7R7mRtXuBkUWM4q4unxWGsMq0IRCYFY/w7figVty7T1hlY7+Xc5OAXLDZLfsYDn7DuBsr40gf8zmiKJ3YMFFX17OeCnZg8m/FhOoKhvpr0fkUalTSFvzuRK5p7g+GZsOpIOjDItJjoiMDY6MPXFMJRLaObNGscvL9tuq/TT7YwkfOVHKEceLAVFm3NAjoF+DCrFMBKN6ImeGQMn2VOS+jV3ovuHo/Uu914k9irXYek30AG/4xkz+jN+HUwIC1kvPABpfKjRSrOoGo+a1jmhPNN3rPYPshvRElRqaUmrUHRbZP8ZdNzYAEgX5j++hJoUyLIYTiT85ptHAuUQFb1Ixr886uOWlX/v89J/oV95djfFBsCbi/9eVpafMJTfH3LvT8hVtdRYq60Fhw6C7cyYKD4aJ1cY/lO3Jiin+H7nYjkstKIAThAB3JjPKWrKrm5rvGyurU5w83KkWIUqCPWfOFpNNYibTt16dwlK1U9N0mr1UVrZoBXLLZJoMwYMHMr2EX5cUN1zw8h7ohh+f15BcfnsgPXhTIYlDEwvAvjxr4F5J0qve709YBMI46OUVKRslog0nUZWli3kYUBdSZUO+XBCfMSj2jiXZyDdDBDalDquItHyb57U90WIVp5KkZsV2KWLmmjfUC5xIAFuLzPoqNYgDCgq7n7BgaGlj+lZbyx2O6Pd64ZLZmoCPy0kkeBw+6d7hL/G3X2aJoFZIBXJiqn0TBr2/TxOaRmLznv+a+sfxcnTPsoUZsGpaROUyrwMo8K7p5rO4JVvf+PqAhfPJJHmyVgc2AEXVppN8LZOyzYNA0+VtkIyaAU4U1fR+g9nsFDFzI3aSJzDMEKJjGJKot5oVZ60SZeD3jgcZzVQwIoXdu29IpXoZOtNqSxVJHXrvXLmTkhtSCR4nIuEy88qQABP0NiFpQnogj/q3CdbszsidtbjDVAThu26DscTqqXA2wjuBvMor9G9C9e151dAN4Z8lfj0bMoT+7IW+GX3GW35xJHvAdu9GK5NjmOW0g0ZmHrNp3azL7BOUHJHiiRno45OzpHI9MQIRtFyd1ZIJkGxeIPosS9CgzzojjcE267MR/jKC3AtKXsQsvtIwr02S/aq4xc6hMzQ8Lg1qkKty6o9gza7Uc6GLzrkaG+QJ+2sRk3J155WVpjD44cUy0efnEUk2W452ejP7htvE9FC7oEHh0udVm1EkE8IEdV0Hrwu3+hINoDJ9VsBBv/j6bKf0T4UMZrCtiAH/k/3YUF3x4ym9QMfN37JsTtZ45E3C9jmhhtGL4nE6v9krpZ/psrALRfuT+Bhd04jsee1tcSG562K57p08SoLasNf+GS1Z2ggAwGCKsaQXrobK5Ld3scCNCmezjKtVP6UOEnwLNKAvyHLAl/aP/HhMcdr96w83FjDWTkpNBwGoQ78SEWryT8Hzjg5qwxuzwMLj/n0hw0YnpwMyeePJEW7r7j+XYroPJOq8fZbYmGGAO929ONWprT+uqSSuZbpwBM4xkUhg6n0mvrjHaL2Zg4IAYxclYOOd6qJdJ3RMHPq7VXQldGu93I9vSMeQATxrktUY9HtLkoquj7TdUn41ORpn0Pgv+oYsK0nzs+bTdLV9nfMLA8Tkta5FF7VdBOlGmPkiGjCjLIYUNmOByy8xvh4TtDVipIItpyfrjQbEGzpQKY3JSKjuGMasZxYAk2/H/tEx+zHMvEd8RrJ6vmexCQelB6EkH/dR3ZfdDrIa305o4kL7YFmU/VC/Vay4TIO4gujgYMOfcj1F65vIn0I6YsHNGw9VO0kWHI1uyO8AhgJy5XqsxbcqZc0rYEO8q+WR5LAaJ4gIGvT16pWp5XSi/m3cUNyG8qMlYFQW5xoAnWh4daJ23TXHmInxanXtomDIy0RVJGAKrN0TxEO4MVPj6gsGnAM3WbqOuSN1+/iJZU/eQL2pkX3CHVJq92+kqNP+LLacTgmGsQGt7n3eky6rKW79f+MIzfrTNCfbPUJ2YVoGtkDl9zsNuZTqV6Y32fXAEq7R3O2vrYvScIkiT9WEXpf+yEI9wAYOCoDYanAMrx0AF6bw7rYhZwez+KQEo1Qjy1u13J2PkiuMqIS5LmcaDK9pBPd1eOeJ/dxCPVOmJhzRHQCT//WBHGmBmjqwBXOCAF1vtTSWrEco+Gw/WckplTpOtvAuHtYnEBC/qJSwUXT1nwaa8Ts2Cmd84uI8zoZoKYsfg8bsYJVfyBw8YUOoVSPemjO42W15Rtz7UQ3+CSwJtGWiRqVd0QAe33z42+kRRGOO3Pnca68hIZ0EcSt7/5TxcWPWOuypN+5hZFnuWfZb0z4KTSa+BhgOCt4uKdvwBi/t9ZvsKCuIJwOvy1AkjAn0GHb3DFAaz+scduIGOK6W3nzMjSVPSrUta3Rg6HtnbHDOsOD+vlpFM8/jmxWSZYhW3ahEmYQthy67T38hDiQI2OnK52kjVzu7ZGEI6/7EVbOpD4DxZmMGSa/NF1ibKB8BpQdHAEs6hF4U+uHhOUO3HVbtyepfEN8QXccQ4ulFNxJQkO4QFfSwR85N+/rLE6p4BfiXDuHrmMyGyRIwA/3hfxrDTfOninJM3AepxO1gqte9k/FtZofFxSNmgOdJ13x9uBIeHiYStKMocF9RQhj5PAIfRwRC5YAbZpQgv0ZTDXuY/DEUwb2iS5GvKaobBTkP94pjkzx4U3xYLgn/JFk+mQvEtJ4NVdimdClvuoRDHCgbcDfq7+963lUJYAQwdIt1kuWKIIMKOkt6AD3zdmJaHI4M2eKIDpFKYU4X+1QfdOfS02MnB3asCISfDXk8Ok/Xhkv4flV8AFoBWPxASe1LNyL82dX9/xjVdxoZhZ7VcJdmI8du7H0v77HFxaW1ZYmzEGongFUFoqSUZYP5fPqh/hwhmIjQk18ALjvgAnp9QZ7URk+iwS6gGcYxeCsPhjF3HcxwBY4/6ESzWIUsA2fqW5V2Qk7dsPtzVUi6pzNPTcSashuUUV3wQ0h7LcjDXrqH/KXJ43UdpymJh1MkBsOsIpxoXyUO2159hM6NV01rprYghVjFetHQhqkFmz+rK4MyfJRvX+L/p5OqQrkhzXH48dzQtkoVv1oMY4+/2yr0x3TSO8+GaOJGrzijFLROIF4t7MiP6gdKgGHOlncomMtuftNTKleADmxcV+gN4T7MQjgiSucZ2YYwwhF3VTgbYq6lsdr5MtQdyjweJngGXHPZZ2zrT0LhMoMNAav9pMGDHeiLk2bq8k4PzoAyI/wjHzZLLMBCO8QsfjO2WqX92siGavFl8NXppqSDXikVZAisSMgdgNPN5KRdLX85kUcQL4hBn3Q5IVOolqitCWhde03dEbDjYUcszCjJf5cfnfZy8VgwMwSXQlXulQxkR8asjUNlNVfTWlnzEG5bD1/UqT6Z7MvHEW2+YJW8vTBxAUnQznwbuOZyM7epwz+B9neSSe9BqQ3LosYiNi3YEfSTJyUhlXwAon0PUxdjZu4Q7kSJWs3aNdHmybRuWdG7q/52i4sCkVVZssDZzyK2X60npaJV9HEsFKktsgcZE9v32rLw0z+W9Isp8Zab6Z3tB468+C2F/b/lNlziJ2gZRLwvYvHbKmxE1vOhfS22K+Elyd/KKvTVwEWuQJZSgv8fmAO2o8rOAPh8HwVgUIMN3cPqyjzeIYLwRh7P3+jqGHCpX8rs1PGMt4bUUSi76BIHnJc6wZorD2ZlybrpfiN0sBJCVrmidpbbk9M5Wj5HWL2DHbVlx6Stk+mBXvIsYRQLWK1rqG5mKqfukTCdI5qZSVlpXUEbjygO+oKVVRnWELD07hQdXIjPH5TdqddsyZ6H0Dken8eD9/ELCoCCcHrF9kMMmG4cS1Hygm+0ryNtPEkadwWfU6HWdfNeRXbHW69/g/n5OZcor+70O4lmmgYUGIYVqnUEORiv/xr5ptKG5jK91mctDdvCJPVaz3djLgBil1tlmbQNYHTOoCSRWHEDnwTAUvYzhuplTZ2fc3Xs942XIAD4kYy4yJ0slRk1fAdfLP67n9XXumTnfq7YXXJa2V1bhNDAUdhsAiO4Lf73a3qm8JXPdRV90fIMffnhpNKta6h1o9ywtri22a8/2wTsMROmiq+JEyk3kA+lnzDDaaL1GeF863uXSb0/H8SE6ffTy7HcT8wmChMggseH6VtDqCl+fERjZJv6kS4ia0c2hleLssgMet10BT6nGnlC3wUgx/l+Ci1z970zybyrSCgWJeGj1scOi5lwgFSwX8qMqZlqL5poxYXnkWxZf3cQNGTYiOGRvJadvRgvfCQ0QbOPKtskYTyojEELuUkw46x1Q2YPmzq16RaWRC3ohTOPG1Ks5DnX+epzHl7ibEUw7CFzR9mV3PZYULwVsv9A93NmoQUkmlXunsraDnXzdMC4KqUOUxLw62/K/v+UfE1qzzPkf+G+5nqrRIvCP1JCLMWCuIFsnzdKjHqXrW2yaTOgFBhhYeGtCWmrXvtiGLC+bRWIGebTV/2bp5SrFwLtNayc3AO6bY83HmxbnU+aZW+x604xBwJEiyIKe/hJMf5jEpb38ULZjShjO+RcZnOL8gv9/51pwMVVExVSXJcQ/PtI3dKRZ4LMcT/yvqhordbFPfdtW7zj39nDlXgczbP2BglfUg9KP2UmF+4lrUdknRKW5FxVA1ZIVjzSkuJ8ciVuIwb1G1auycvz36p6NwaAkyww81QPofG9vKWDaUby3meJIIIk7plYp49gJONSAg5UDFL4QILiZwJ7JWNzvil4sV7jo0cBxVeL+fRW7FVSrIt0YV0Mm1qSdxEEp+OyciRezzobwZ4NcCI0Be27fKaKlKF4bjmac/taVWhJNIvz5c0MGaQWRX9kQPiEdWIPxCpYoknKW60g4DSvl089Vf9mZCj9yGsC23ccqkaYURG+279cY9qcmEOJYb9eGXIfyz7BKULgQY/4avrRMu7wknBIaS5fV/HJcJX4xgQR3HDjp2rrbQk454f0Da/hfZxtX50C9Y0ECvjQlq5C2/shHzBYOOx2uU4O/lfQ4NfeSh8k3Mh6aEMtkKsUqJw7FhHVK2UjHay3oEO+Op0/tBEMb+rswztCyzEYUMBiMib/86JcfM7v5SRhdniuarqFchmy3hxPSxWVFFzrvMttfD3KiQAvlQ9ZZCTqwAHlAVqre479XHjZFT31XyFDWu/QGlww0E3U5uOR5qlwY7NgGOEF07z59rzeMa1FhrZwvo9XxwgRlPh2+vd70ZsgKbBcKy08HbXLv5jN+isZk/snFpL2NElyboWcfs+Khg703V3HbQ00Y9rzbY1/NUMcchh8+TcIeyO4CHZY4zME+LYZw3FYlA/3V1bbqhF3MP60trGWeRValGwSSj2GvDwuhUXOVdN9p2v93ax2qQWvfzhccb7PBqKjM3WT8zT1rU0Yau+ko4SZ0VhXwCQ5t6r3WkJ3ccusjPqxAkfssxk9y9Ajs7PSlyEGVDOGMQ0paY2f2TKvjAC1FMdO2oExY8QeXuQPLMyKKdopb7/gxgfC7qygXDhIwtC8xbH4W+WnIQYQrh06VuFG78ZmQnHtvE61NTDA+KEWXtwGWUrHUObchkBzpe/05waKYLvZxNHkE/vsj2yIWv8IfZ1qUE5CEhFAXdLk9dd32qvUSBEgD0H+c3b+xkEoNNo+UfcYCYbdLxyGgqZul7paMqu2Mape55iPw9UMOPwB9to+d1pQO7G9AtU9Nh/6bYJtERXsE2AHkQj4rC3krS7c7X4wQdpPU9gV7JH0DdD3hfGhYR9WuQUwvnn2mUf7iaZ5ZGBRzm6pz7jk+L3PQrpDzWxl2Ct/nyEH3KqqX0wK873pgYmwFkO5icwdlGRKMYMJJtYk8h+ZG64CyRhCMUT4HA3zo6FSZSjmxerLoAYd61yXv11Pj23uDAOwON8zHZl1/pNS3O4/sYiPQ9P8KIQpkhE0NnAOkSHI6P0K1EP4zpi6wB8dy/ToXz3MaFt7mSuZ7raTm3vgjv6zoXCsL10JiNoF0NnPwiQnTkeMOnHMlVJZlqrSO/XSfnhDoJ8LOyXbGDxTej9wsfjTW3jY+2fpmv3DLXjoKX2LOJywwmZowHj2Qe6gKMv2E2K3ip/PJxPsoKdV+dn069T0orqvB//f1MUvjpRytVx8yPmd0iBkKdYhxPZEgN6Uob7ys3NGKWRgTG+MW5Ocr9L9KqtJmgLSPEe159OBtXOS7WSZ2aCu6Z57wdOPCeNgtEayinjJXPXBxUxhurmAQlnKR8e0jJGWlK9U89Ja2I0eZ3oO/84uCEzHqsIIrobHT+1BJfbqkAbPvdaz9cPRnAMmHFUcEWK+62G4vUd0X9lD62Z5gMe9UyyXp1KPNGpmm7Jdw+y+2lg3HvVf/XgKk8u8PFeJ69neq8Nv5Y/er46wiEnlo6P4i2p6j9mQfB01zXDTveHAC23yYf2kE6gmm2HTaEZd3Jl1fFkscs/GNAYqTkz2FNuuorRpwzt/yFRT0xOuTQcEs7qFmlpe8rxEPE55clWU+4/8JNsT54YLyuIVLPDX/JP3Esf+SpxqXSYyWqFaU4dy6D/T2/PH53T9i1cz5g4Qy3dK5WXPFiIqcBtM8nZVj/B0V6yl+fuirUWnKzDiuHzRaZj4sS8nlaaMM+FP7j4mnO7Fd+y0TOQ20SCcrjzSOUIXKPosZxVKf3JH9Te34AYQysHShxOcdZMKFrXsXOY23ukbWArbqRN92QHdiMYHZ/N31UZYd0cG2Ez1fPtsedMaZ1PW6OSZ+IhDQHf82Ci/3V+ELf775VQZ7PEKYQxcV0vCLXh6+hxDJvgcbOEGBBkYF5gXSQG0di+INKDTgq4DrKg8bXAmJh5v74mUPy4qLBP4Laf+yqVX0WzqBoqanmTLaoPCiJMXfyspIZzvoi4agnSaaFgMmMFpAanuPN9z1khytnGXDlvXtf2+Io7OB7D0ZLxwEHaZ/I0nprRgAZu6OaM+3dtSaQ3WXD+r7t+Nl8DvmPanKCgqWVhP4slcvAzaqyoe225KJeGt8bQvPWIeH8q4pflZ8Azu157L6ohg+yhPiQICrGAU0qhc2KQoNkO+Xq/EbLURQdo0ac7tLMhzPXSlFIW8nO5s9oA2ezWW+uCwSmruLGQrNmnWS7YpUNHIBvFY7dpIGQ7smDEm48+iaLzeJM7L5EjJyLVJQbiUDhsibzu68aK1SJO7lH0ksBrwKX/+F/j9U3Tg2/tjqJyAb8GzmNXXNqoA3ipGriajqrMHxHAC/vWslCKgs87Cnha5lH4BR7src4LWLn5Keq9VJADtCi/kOJXg5ZrAii1Uy4dhI6eLEuHYtFVaKoodEIrFzdFCA9jPUvfsJpRxciKtvH5f5pQniGVfYBx0EXBf7pjgZeTM3xY2Bli/J97EMcOm0y6OoGurSARhraMhdfdsxKSvofUgirNBJ6brGtFZiaWHDX/xE9/q5/Iii7leubG9kvGeU46y16DJc7DmxYrF9h4NSg3+47Dl76vEOJut4t7Gc0PzDSZ7f8UROYU/bVOWZb4pdFEJiKPmFJqxOcqydN02MdO35TAptIoam2HDNDVE5k/UGBvZtui6Ogb1AJa3K5bKeCmzzg+ytN5wY1qKGKD8smh117Dn4taPg/5w+jufd5ZWv8olKbNpatebHpxAWMO+Arl/gQHZgL1A6Tb5+/MXIzf9GcgPORQMYmI0B7Y0kMay4Hi56FY5NbqrftStLUGxooM+wz+71IOYYUIyqsnEpz+ShKjqn2Nfy5qn4yhm+QuwWwqhxO80ZLL/OvhbBvCEhK4K8geO2mUB6tavdAembIpkQzTMVJXd9nMUqBYpqX/IwGv3A/NvzEVhgDM/X9XN7Q+Jx2X7aieus2Ca3oXMccMdLxz5j+edCdwMQgEXNvYgaw/Vs7h2EvnUFNEMmfIWZg9s7jLbOlz4YjcuJrCUI1jV0G/MFB4DeR/ZPf2OUzKow0NoD/mqgwpmvhSooZ49ZOQjUUFnxC9E+vvAYIiN+VrYXw0xq1jNK3Esl7yNCKezMXeKO80U7cg7xYTsy9ruNtylKN+1K8N3q9XxfoTNoy5M3Sftx8gZkpJRTEJHRnfsNLOrGQo1XqpulZS7cF6ksk/5FpYo23Ds7/CGNaz55/+Zx9nQORO+lvEhdjxTpEW8EcitlbAeWILXIeP0hh9cchDh/ihxpwdtPPsrWdD1tLdcnDN3SdbRZZooqw9yHFcAyYteBuZf4jnze4WvGc0vlYfKKn105SFWN1RoqDwUr7bgAlEwZfGKKebqyG/EosGtJsaJSPbZFLrjMAZBfoEQTVhVfzqwC5mXSIIlIoIA6AwTszNkOW8SJf006vkTtQkKovZ0SYBizWp2R016LgM5UEcik4R60jX9Qj4Ddy608CftDMPWR7XhboBC3zHon94dfY5rVAr6nNBKL4EDrpTr/tIrsqR5CEpTHmhOH1itmCMhusiIFURsI/vc3XTO8l/RvcdPxOgKNn5ktzMDEXtLNFdXXicK4ZAXqOlIpR1bBMTAEOTMC0CSyTmlBOljdjXKsh7RZDqoT2pnMENC+YEtEL38ZPTM2O7IRXx+KN9h+7zmjypMjvbFC0TdbsjHMozBv6258//TvQgkH9871Tcc75DgUIE/PpO/xPrNMhPQpWoCKOKR/Xb+BkYSXFpDS+UnGJPxlZEKPINxtY5npTVa2Glej2L9dST2h53lex1IX9MZ7Tf2syFD+3y4yWthfPaguRUbn3Eg3S8xPTcxQCX+0VNEsbVHXs1YAU5DFy80o166GOg6Ae8fdqDI44DRcqsN6Xb9y4PET3qrNShlNn4rWaAV2rTpuW9R1+zOfRIgJyylB2yywuVV70QcrzfXW1FTEPR++84486TL9d4TzXqbQM7LLImMLmrrB87AEUfnfDZRsZW32yFsC6n2sRF+0j2mTpEYfNNDQIjGvz1yssAUeQyvMclvDD+bWQPWgm1/zboIuXz09a/vVx+fSFAhPsgKKGJ1TayYAuY6xN5KZxc1W+GEf+KhgeXUQH32yUNzH68uGrXNE3l5tfm0WALbAauJ7+2+fEp0cu8rYO5/hp+U7ZFBU9OK8NodwJ52dEVpriO+vxrQqrK2fLV2ZBppgkt4IUw6D33zyZRFeBOEMxEp+7kvJ6Bteg7SN4dGYmaksPVoW4Eu0RN0rgJHo4s2DfFGQukAFy7TXFEQCaGDwySSwvwmv5Zs0SjHd9tLjdYwWiXxhTns+JcNf76MRJO2FcXqOKWjhIhlticzaA80M2zlwQ8gqnLXEN+YCIRR61WeG7KSpKf9Bbuh21mcsNxT2iYVwG9xeQBQmitCXAs9wUwsDRBaJ817lNNqbTnLsqfU2wpF8N2ipYNp5dW+pCPvBJu0PfdALpDv9xc4mdTFXqEHpdvuugqdaf4XKaaFnQ1DuJcoxeCarKlaNTxG/xlbUsDJiZrV1/aPO7eRbfKpIzS4Jet1GzrjYBaMUFdXpfl1yPBZ++5bDoPWKJ/7Ebzl+sNEcHFAMxvEVkzxqSS7Bn4T640eW8ox3DckD9MSXIExUh74l+b4qNYJfeYaqp/LkjGM+2rSZ+n+7ejPw4+TnlX8DG8CxXPXqanXx25FAEPrrRsCnDGJDefLNHMlIEWwKxvv4LJ9gV2iXHbHeKpFl2lqZ+lm8LyF4bgRlEE+d9Kt6bWsTrM4AmZORA2yjpVKP7lYJf0K0eNjadPIM8PYguDVA0uqgpRP05LKCc260Ftowgo9ydjCFpB7fGN6RNHFbp+77yu3+XTuOI4gchkKS+lpDHMQqVX/LmGeo++kJFBBiduVy+22T03kkKzN/2Gu6JHVL9gXz6XyEqh84MJVtoQOEE4Qt/YMEFIkk79kDVSqcSERjd1muZ5YMJEYyePphSOfSJJyChzLn4EXzwmueO9Em9mIekMcfFKCzjebe9XCDmU7IcPYSrnQ1VGne3yN3sqOy5PTMrt4Y8IC/v1FrGVq6xQdj2LZ780UJMttcs2axhr+SoW6m4anVhGxVPQWZwxbbpMyEUr2Pr13gDaGIiaq2KzQ5xk7R58pSt92LUg4Fi4EJFDTAG982hU9fAoB4OVbXYjA4QIz7siVxum99RXJ3G4YkPvY+4SNTPtaXg5JmNviesD/uRkp2poNIOoK7Sl8ZuWyoNBN5VdGyBFp6lqKbR1mORak8rB1NhBd6UH2vr9nxH2ZnzS70qcsEEV/o4MLAL+ycjQ/x2MJXWfPUl7NdBawi+zNvEkAU0xrGiW0x9vQhZxOnraRb6PBjOV2h+seKe3LyU92HOB2ltZCInaXQWyhOCZj824pn098zIW35yZtLvcSJHxjCz3w9NXfnlNHax4gjtxoT0QaOQ7HgO7WfSV/mmjdqJl4LoJLw17tZc3DIxI4od2YVe8fM5OEnC3Q1qyqwx8rjyfdm5oeR2Rq14isqQkn4hinONe+lDh00yRXkyJuCm/JY2s4jObmr1PPC0o6Pcnv+XPkqtcGoHIcn8ayIVn7dtb2Z6jrFcLIGJfZ6Je2BRCZX/HUnPjjBKafMRrZD8lF8cpOtJbUoZJ9fMoyiDROrkKJ0n8wnQF0T1apcRpKwua0ccC1pmCfirssQpgrFLdEAvCNkKbkk3k8ufwvJFlxL7LjeJKp6YJhOLHc7dLkhPYwMhnEk3dT1Vsy1uNyQWdvXFXDsM+xLUH1ijgBbYkrf4fvCLWmw3Sj2AEc65rmLXApgcYeX0RcciVwq0F/ZZHGcEvE2im+0Ytkq0eb+iQ0e4JBgWYxmNa5Tz3FSCRpyRBAuV0ZcDJU6PMY0LeAZyqb7AiyHm8udLvc0cdG70Ma2W0ZnOiWXAK+3HuUxps/o9yGyNYwRMIoYbWBuyuf0oxRE5X8htBADFMfgXfo4790juuXj/MWi5cwoKjnaa6F+277E/rLhCqmrjMK8EJvA8MSiWRUluhqUHPd8d2vjAKJlNW2FmUvU+l9VVRdEVg6jR7Bi76ouwMfYEr8/MVEXIdDJza66i9Ij2RDQulHP3y7Wp4AAAAAAAAA"/>';
function renderGrill(u0, pit, tgt) {
  const conn = on(E('binary_sensor', 'Grill connected')), via = T('Grill link');
  const lid = on(E('binary_sensor', 'Lid')), fan = on(E('binary_sensor', 'Fan')), cook = on(E('binary_sensor', 'Cook active'));
  const lvl = S('Charcoal level'), hrs = S('Charcoal hours left');
  const u = u0.replace('°', ''), deg = '°';
  const heat = pit == null ? 0 : Math.max(0, Math.min(1, ((isF() ? pit : pit * 9 / 5 + 32) - 120) / 480));
  const foods = [];
  for (let i = 1; i <= 6; i++) { const t = S('Food ' + i + ' temperature'); if (t != null) foods.push({ i, t }); }
  // The goose waits beside the grill while there's nothing to watch: the grill is off or not connected, no cook, no food
  // reading, no alarm. He leaves when any of that changes. Not a control, so screen readers skip him.
  const gOn = E('binary_sensor', 'Grill on');
  const goose = E('binary_sensor', 'Cook active') && !cook && !foods.length && (!conn || (gOn && !on(gOn))) && !on(E('binary_sensor', 'Grill alarm'));
  const tw = foods.length ? Math.min(150, 500 / foods.length - 8) : 0, fs = foods.length > 4 ? 16 : foods.length > 3 ? 20 : 23;
  const tags = foods.map(({ i, t }, k) => {
    const x = 258 + k * (tw + 8);
    return `<g class="hot" tabindex="0" role="link" data-go="s-food" aria-label="Food ${i} ${fmt(t)} degrees">
      <rect class="hl" x="${x}" y="248" width="${tw}" height="38" rx="19" fill="var(--surface)" stroke="${FOODC[i - 1]}" stroke-width="3"/>
      <text x="${x + tw / 2}" y="275" text-anchor="middle" font-size="${fs}" font-weight="700" fill="var(--ink)">F${i} ${fmt(t)}${deg}</text></g>`;
  }).join('');
  const fill = lvl == null ? 0 : Math.max(0, Math.min(1, lvl / 100)), fh = 330 * fill;
  const lk = !conn ? ['not connected', 'var(--bad)'] : bothLinks() ? ['via Wi-Fi + Bluetooth', 'var(--ok)'] : via === 'wifi' ? ['via Wi-Fi', 'var(--ok)'] : via === 'bluetooth' ? ['via Bluetooth', 'var(--ok)'] : ['connected', 'var(--ok)'];
  const ly = lvl == null ? 230 : Math.min(372, Math.max(118, 400 - fh / 2 + 10));
  // Your grill photo (text "Grill photo URL", filled in by the Smoker dashboard) with the readings pinned on it.
  // (Masked on the event stream since 1.5.0: an unlocked page has it from /local/status.)
  // Its own copy first (kept on the controller: works without Home Assistant), else Home Assistant's at its address.
  const ha = (LOCAL && LOCAL.photo) || (str(E('text', 'Grill photo URL')).replace(/^\*+$/, ''));
  // Its own copy only while the browser can show it (one it can't decode falls back to HA's, then the drawing).
  const own = OWN.url && !photoBad[OWN.url] ? OWN.url : '';
  const photo = own || (ha && /^https?:\/\//i.test(ha) && photoOk(ha) && !photoBad[ha] ? ha : '');
  if (photo) {
    const pin = (x, y, go, html, cls) => `<a class="pin ${cls || ''}" style="left:${x}%;top:${y}%" data-go="${go}" tabindex="0" role="link">${html}</a>`;
    put('grillpic', `<div class="gphoto"><img src="${esc(photo)}" alt="The grill" onerror="window.__gxPhotoBad(this.getAttribute('src'))">
      ${pin(50, 17, foods.length ? 's-food' : 'hero', `<span class="m">${fmt(pit)}${deg}${esc(u)}</span>${tgt != null ? `<small>→ ${fmt(tgt)}${deg}</small>` : ''}`, 'big')}
      ${lid ? pin(50, 6, 'hero', 'Lid open', 'warn') : ''}
      ${pin(14.5, 35, 'hero', `<span class="m">${tgt != null ? fmt(tgt) + deg : '---'}</span> <span style="color:${lk[1]}">● ${esc(lk[0].replace('via ', ''))}</span>`)}
      <span class="shelf">${foods.map(({ i, t }) => `<a class="pin" data-go="s-food" tabindex="0" role="link" style="border-color:${FOODC[i - 1]}"><span class="m">F${i} ${fmt(t)}${deg}</span></a>`).join('')}</span>
      ${pin(82, 30, 's-fuel', `<span class="m">${lvl == null ? '?' : fmt(lvl) + '%'}</span>${hrs != null ? `<small>${fmt(hrs, 1)} h</small>` : ''}`)}
      ${pin(82, 58, 'hero', `<span class="${fan ? 'spin' : ''}">✱</span> fan ${fan ? 'on' : 'off'}`)}
      ${goose ? `<svg class="goose" viewBox="0 0 542 1000" aria-hidden="true">${GOOSE}</svg>` : ''}</div>`);
    return;
  }
  put('grillpic', `<svg viewBox="0 0 1000 640" role="img" aria-label="Grill: pit ${fmt(pit)} degrees, target ${fmt(tgt)}, charcoal ${lvl == null ? 'unknown' : fmt(lvl) + ' percent'}">
  <defs>
    <pattern id="perf" width="14" height="14" patternUnits="userSpaceOnUse"><circle cx="7" cy="7" r="3.2" fill="rgba(0,0,0,.45)"/></pattern>
    <pattern id="mesh" width="10" height="10" patternUnits="userSpaceOnUse"><circle cx="5" cy="5" r="2.4" fill="rgba(0,0,0,.4)"/></pattern>
    <radialGradient id="heat" cx="50%" cy="100%" r="80%"><stop offset="0" stop-color="var(--pit)" stop-opacity=".95"/><stop offset="1" stop-color="var(--pit)" stop-opacity="0"/></radialGradient>
    <linearGradient id="lidg" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#fff" stop-opacity=".18"/><stop offset=".5" stop-color="#fff" stop-opacity="0"/></linearGradient>
  </defs>
  <ellipse cx="500" cy="612" rx="430" ry="14" fill="var(--line)" opacity=".7"/>
  ${goose ? `<g class="goose" aria-hidden="true" transform="translate(58 338) scale(.27)">${GOOSE}</g>` : ''}
  <path d="M296 288 L268 580 L294 580 L322 288 Z M672 288 L704 580 L730 580 L698 288 Z" fill="var(--steel)"/>
  <rect x="300" y="288" width="396" height="92" rx="3" fill="var(--steel)"/>
  <text x="498" y="348" text-anchor="middle" font-size="44" font-weight="800" fill="none" stroke="var(--steel2)" stroke-width="2.5" letter-spacing="6" class="lbl">GRAVITY</text>
  <rect x="272" y="512" width="452" height="20" rx="3" fill="var(--steel2)"/><rect x="272" y="512" width="452" height="20" fill="url(#mesh)"/>
  <rect x="262" y="578" width="40" height="10" rx="3" fill="var(--steel2)"/><circle cx="282" cy="600" r="12" fill="var(--steel)"/>
  <circle cx="718" cy="586" r="36" fill="var(--steel)"/><circle cx="718" cy="586" r="24" fill="none" stroke="var(--steel2)" stroke-width="4"/><circle cx="718" cy="586" r="7" fill="var(--steel2)"/>
  <g class="hot" tabindex="0" role="link" data-go="hero" aria-label="Controller: pit target ${fmt(tgt)}">
    <rect class="hl" x="40" y="230" width="210" height="58" rx="4" fill="var(--steel)" stroke="transparent"/>
    <rect x="40" y="222" width="210" height="12" fill="var(--steel2)"/><rect x="40" y="222" width="210" height="12" fill="url(#mesh)"/>
    <rect x="62" y="238" width="166" height="42" rx="4" fill="var(--panel)"/>
    <circle cx="96" cy="259" r="11" fill="var(--steel)"/>
    <rect x="118" y="245" width="100" height="28" rx="3" fill="#13241a"/>
    <text x="168" y="266" text-anchor="middle" font-size="20" font-weight="600" fill="#7dfca0">${tgt != null ? fmt(tgt) : '---'}</text>
    <text x="145" y="318" text-anchor="middle" font-size="22" class="lbl" fill="${lk[1]}" font-weight="700">● ${lk[0]}</text>
  </g>
  <g class="hot" tabindex="0" role="link" data-go="${foods.length ? 's-food' : 'hero'}" aria-label="Pit ${fmt(pit)} degrees">
    <rect class="hl" x="245" y="66" width="525" height="190" rx="95" fill="var(--steel)" stroke="transparent"/>
    <rect x="300" y="150" width="415" height="100" fill="url(#heat)" opacity="${(0.15 + 0.75 * heat).toFixed(2)}"/>
    <rect x="270" y="58" width="475" height="150" rx="72" fill="var(--lid)"/>
    <rect x="270" y="58" width="475" height="150" rx="72" fill="url(#lidg)"/>
    <rect x="378" y="186" width="260" height="11" rx="5.5" fill="#cfd6dc"/>
    <text x="507" y="136" text-anchor="middle" font-size="62" font-weight="700" fill="#fff">${fmt(pit)}${deg}</text>
    <text x="507" y="170" text-anchor="middle" font-size="24" fill="rgba(255,255,255,.9)" class="lbl">${tgt != null ? 'target ' + fmt(tgt) + deg + esc(u) : 'pit ' + deg + esc(u)}</text>
    ${lid ? '<rect x="432" y="18" width="150" height="30" rx="15" fill="var(--warn)"/><text x="507" y="39" text-anchor="middle" font-size="16" font-weight="700" fill="#fff" class="lbl">LID OPEN</text>' : ''}
  </g>
  <rect x="245" y="244" width="525" height="44" rx="4" fill="var(--steel2)"/>
  ${tags || '<text x="507" y="274" text-anchor="middle" font-size="20" fill="var(--panel)" class="lbl" opacity=".85">no food probes reading</text>'}
  <g class="hot" tabindex="0" role="link" data-go="s-fuel" aria-label="Charcoal ${lvl == null ? 'level unknown' : fmt(lvl) + ' percent'}">
    <rect class="hl" x="775" y="20" width="132" height="392" rx="6" fill="var(--steel)" stroke="transparent"/>
    <rect x="770" y="14" width="142" height="40" rx="4" fill="var(--steel2)"/>
    <rect x="792" y="70" width="98" height="330" fill="var(--coal)" opacity=".55"/>
    <rect x="792" y="${400 - fh}" width="98" height="${fh}" fill="var(--coal)"/>
    ${cook && fill > 0 ? '<rect class="ember" x="792" y="384" width="98" height="16" fill="var(--pit)" opacity=".9"/>' : ''}
    <rect x="792" y="70" width="98" height="330" fill="url(#perf)"/>
    <rect x="792" y="70" width="98" height="330" fill="none" stroke="var(--steel2)" stroke-width="3"/>
    <text x="841" y="${ly}" text-anchor="middle" font-size="36" font-weight="700" fill="#fff">${lvl == null ? '?' : fmt(lvl) + '%'}</text>
    <text x="841" y="${ly + 24}" text-anchor="middle" font-size="20" fill="rgba(255,255,255,.9)" class="lbl">${lvl == null ? 'set the level' : hrs != null ? fmt(hrs, 1) + ' h left' : 'charcoal'}</text>
  </g>
  <rect x="785" y="414" width="120" height="132" rx="5" fill="var(--steel)"/>
  <text x="845" y="494" text-anchor="middle" font-size="34" font-weight="800" fill="none" stroke="var(--steel2)" stroke-width="2" class="lbl">980</text>
  <g class="hot" tabindex="0" role="link" data-go="hero" aria-label="Fan ${fan ? 'running' : 'off'}">
    <rect class="hl" x="905" y="446" width="50" height="70" rx="5" fill="var(--steel2)" stroke="transparent"/>
    <g class="fan${fan ? ' on' : ''}"><circle cx="930" cy="481" r="17" fill="var(--steel)"/>
      <path d="M930 481 L930 466 A15 15 0 0 1 943 474 Z M930 481 L945 486 A15 15 0 0 1 936 496 Z M930 481 L920 492 A15 15 0 0 1 916 474 Z" fill="${fan ? 'var(--page)' : 'var(--muted)'}"/></g>
    <text x="930" y="544" text-anchor="middle" font-size="20" class="lbl" fill="var(--ink-2)" font-weight="600">fan ${fan ? 'on' : 'off'}</text>
  </g>
</svg>`);
}

// The kitchen timer (the Char-Griller app's timer): set minutes and Start; a notification says when it's done.
function timerCard() {
  const n = E('number', 'Timer'); if (!n) return '';
  const left = S('Timer remaining'), run = left != null && left > 0;
  const hm = s => { const m = Math.ceil(s / 60); return Math.floor(m / 60) + ':' + String(m % 60).padStart(2, '0'); };
  return `<article class="card food timer"><h3><span>${ic('steps')}Timer</span>${run ? '<span class="chip hot">Running</span>' : ''}</h3>
    <div class="ptemp">${run ? hm(left) : '--:--'}<small>${run ? ' h:mm left' : ' h:mm'}</small></div>
    ${run ? `<div class="btns"><button class="btn" data-a="timer" data-v="0">Stop</button></div>`
      : `<div class="row"><span>Minutes</span><span class="entry"><input id="timerin" type="number" inputmode="numeric" enterkeyhint="go" min="1" max="1440" step="1" placeholder="60" aria-label="Timer minutes"><button class="btn pri" data-a="timer">Start timer</button></span></div>`}
    <p class="note">You get a notification when it's done.</p></article>`;
}

// The controller's "No probe" phase means the slot isn't on a food (its card shows only while it reads).
const phaseTxt = p => p === 'No probe' ? 'No food assigned' : p;
function renderFood(u) {
  const cards = [];
  for (let i = 1; i <= 6; i++) {
    const L = 'Food ' + i, t = S(L + ' temperature'); if (t == null) continue;
    const tg = cur(L + ' target'), info = T(L + ' estimate basis'), phase = phaseTxt(T(L + ' phase'));
    const rem = S(L + ' time remaining'), fin = T(L + ' finish time'), pull = S(L + ' pull at');
    const stall = on(E('binary_sensor', L + ' stall')), warn = on(E('binary_sensor', L + ' probe warning'));
    const prot = str(E('select', L + ' protein')), pulled = on(E('switch', L + ' pulled')), rest = S(L + ' rest ready in');
    const w = E('number', L + ' weight'), rate = E('sensor', L + ' rate');
    const fname = str(E('text', L + ' name')), fspot = str(E('text', L + ' spot')), src = str(E('select', L + ' probe'));
    const chip = stall ? '<span class="chip warn">Stall</span>' : phase ? `<span class="chip${/Done/.test(phase) ? ' ok' : ''}">${esc(phase)}</span>` : '';
    cards.push(`<article class="card food" data-slot="${i}"><span class="edge" style="background:${FOODC[i - 1]}"></span>
      <h3><span>${esc(fname || L)}${fspot ? ` <small>· ${esc(fspot)}</small>` : prot && !/^Auto/i.test(prot) ? ` <small>· ${esc(prot)}</small>` : ''}</span>${chip}</h3>
      <div class="ptemp">${fmt(t)}<small>${esc(u)}${tg != null ? ' / ' + fmt(tg) + esc(u) : ''}</small></div>
      ${warn ? '<p class="err">The probe jumped towards pit temperature: is it still in the meat?</p>' : ''}
      <div class="adv"><div class="eta" style="margin-top:6px"><span class="t">${rem != null ? clock(rem) : '--'}</span><span class="muted small">${rem != null ? 'in ' + mins(rem) : esc(phase || 'no estimate yet')}</span>${rem != null && isExp(info) ? EXP('Finish times firm up after a few similar cooks. ' + info) : ''}</div>
      ${fin && fin !== '--' ? row('Finish', esc(fin)) : ''}</div>
      ${E('number', L + ' target') ? `<div class="row"><span>Target</span><span class="step"><button class="btn" data-a="tgt" data-n="${L} target" data-d="-1" aria-label="Lower ${L} target">−</button><span class="r">${tg != null ? fmt(tg) + esc(u) : '--'}</span><button class="btn" data-a="tgt" data-n="${L} target" data-d="1" aria-label="Raise ${L} target">+</button></span></div>` : ''}
      <div class="adv">${(pl => { const d = planDeviation(pl, t, Date.now()); return d == null ? '' : row('Plan', `<span class="chip ${Math.abs(d) <= 10 ? 'ok' : d < 0 ? 'warn' : ''}">${esc(planWords(d))}</span>`); })(parsePlan(T(L + ' plan'), u === '°F'))}
      ${pull != null ? row('Pull at', `${fmt(pull)}${esc(u)} <span class="muted">(coasts to target)</span>${pullExp(info) ? ' ' + EXP('A default until a couple of rests have been measured for this kind of meat: check with your thermometer.') : ''}`) : ''}
      ${pulled ? row('Ready to slice', rest != null ? (rest <= 0 ? 'now' : 'in ' + mins(rest)) : 'measuring…') : ''}
      ${(() => { const bits = [prot && !/^Auto/i.test(prot) ? prot : '', num(w) > 0 ? fmt(num(w), 1) + ' ' + (w.uom || (isF() ? 'lb' : 'kg')) : '', src].filter(Boolean);
        // (The cut, weight and probe are set in one place: Plan > Foods. Edit opens this food there.)
        return `<div class="row adv"><span class="small muted">${esc(bits.join(' · ') || 'Cut, weight and probe not set')}</span><button class="btn" data-a="openfood" data-n="${i}" aria-label="Edit ${esc(fname || L)}">Edit food</button></div>`; })()}
      <details class="more" data-k="more${i}"><summary>Food details</summary>
        ${tog(L + ' wrapped', 'Wrapped')}${tog(L + ' pulled', 'Off the grill, resting')}
        ${rate ? row('Rising', num(rate) != null ? fmt(num(rate), 1) + ' ' + esc(rate.uom || '') : '--') : ''}
        ${info ? `<p class="note">${esc(info)}</p>` : ''}</details></div></article>`);
  }
  $('foodsub').textContent = cards.length ? cards.length + ' on the grill' : '';
  put('food', (cards.join('') || '<div class="empty">No food probe is reading. Plug one in, or pick a thermometer for a food under Plan › Foods.</div>') + timerCard());
}

// Serve by: a time of day, the next time it comes round (today, or tomorrow once it has passed).
const nextAt = hm => { const m = /^(\d{1,2}):(\d{2})/.exec(hm || ''); if (!m) return null; const d = new Date(); d.setHours(+m[1], +m[2], 0, 0); if (d.getTime() < Date.now() - 60000) d.setDate(d.getDate() + 1); return d; };
const dayWord = d => { const a = new Date(); a.setHours(0, 0, 0, 0); const n = Math.round((new Date(d).setHours(0, 0, 0, 0) - a) / 864e5);
  return n === 0 ? 'today' : n === 1 ? 'tomorrow' : n === -1 ? 'yesterday' : new Date(d).toLocaleDateString([], { weekday: 'short', day: 'numeric', month: 'short' }); };

let fuelMode = 'check';
const FUEL_HINT = { check: 'Just looked in the hopper: how full is it?', refill: 'Filled it (or lit it): how full is it now?', end: 'Cook over: how much is left? It learns your grill\'s burn from this.' };
function renderFuel() {
  const lvl = S('Charcoal level'), hrs = S('Charcoal hours left'), empty = T('Charcoal empty at'), basis = T('Charcoal estimate basis');
  const left = E('sensor', 'Charcoal left'), rate = E('sensor', 'Charcoal burn rate');
  put('fuel', `<h3><span>Hopper</span>${sel('select', 'Charcoal type')}</h3>
    ${lvl != null ? `<div class="eta"><span class="t">${fmt(lvl)}%</span><span class="muted small">${num(left) != null ? fmt(num(left), 1) + ' ' + esc(left.uom || '') + ' · ' : ''}${hrs != null ? '~' + fmt(hrs, 1) + ' h left' : ''}</span>${isExp(basis) ? EXP(basis) : ''}</div>
      <div class="gauge"><i class="${lvl < 25 ? 'low' : ''}" style="width:${Math.max(0, Math.min(100, lvl))}%"></i></div>
      ${row('Runs out', esc(empty || '--'))}${rate ? row('Burning', num(rate) != null ? fmt(num(rate), 2) + ' ' + esc(rate.uom || '') : '--') : ''}
      ${basis ? `<p class="note">${esc(basis)}</p>` : ''}` : '<p class="note" style="margin-top:0">No charcoal level yet.</p>'}
    ${LOCAL && LOCAL.plan ? (() => {
      const modes = [['check', 'Level now'], ['refill', 'Topped up to'], ['end', 'Finished with']];
      const fr = fuelMode === 'end' ? [[0, 'Empty'], [12.5, '⅛'], [25, '¼'], [50, '½'], [75, '¾']] : [[25, '¼'], [50, '½'], [75, '¾'], [100, 'Full']];
      const ml = (modes.find(m => m[0] === fuelMode) || modes[0])[1];  // the buttons say which: "Level now: ¼"
      return `<div class="seg fuelmode" style="margin:8px 0;flex-wrap:wrap">${modes.map(([k, l]) => `<button aria-pressed="${fuelMode === k}" data-a="fuelmode" data-m="${k}">${l}</button>`).join('')}</div>
        <p class="note fuelhint" style="margin:0 0 6px">${FUEL_HINT[fuelMode]}</p>
        <div class="btns fracs" role="group" aria-label="${ml}">${fr.map(([v, l]) => `<button class="btn" data-a="fuel" data-p="${v}" aria-label="${ml}: ${l}" title="${ml}: ${l}">${l}</button>`).join('')}</div>`;
    })() : '<p class="note">Log charcoal (lit, checked, topped up) from Home Assistant: this controller\'s firmware is too old to log it here.</p>'}`);
}

// ==== BEGIN cook program editor (shared block) ====
// The same block is in custom_components/smoker/frontend/page.html (Home Assistant panel) and
// firmware/device-ui/ui.js (the controller's own page): keep the two copies identical (tests/render_page.py checks).
// PG.parse/format follow components/cook_assistant/program.cpp; PG.editor draws the step editor into a container.
const PG = (() => {
  const UNITS = Object.assign(Object.create(null), { f: 'F', c: 'C', m: 'm', min: 'm', mins: 'm', minutes: 'm', h: 'h', hr: 'h', hrs: 'h', hour: 'h', hours: 'h' });
  const isD = c => c >= '0' && c <= '9', isA = c => /^[A-Za-z]$/.test(c || ''), isW = c => /^[A-Za-z0-9_]$/.test(c || '');
  const TEMP = { gte: 1, lte: 1, pit: 1 }, PROBE = { gte: 1, lte: 1, done: 1, stall_start: 1, stall_end: 1 }, HELD = { gte: 1, lte: 1, pit: 1, done: 1 };
  const U = m => ({ u: m });  // valid for the controller, but not something the step editor can show
  function tokenize(s) {
    const out = []; let i = 0;
    while (i < s.length) {
      const c = s[i];
      if (/\s/.test(c) || c === ',') { i++; continue; }
      if (c === '"' || c === "'") { const j = s.indexOf(c, i + 1); if (j < 0) throw 'unterminated quote'; out.push({ k: 'S', t: s.slice(i + 1, j) }); i = j + 1; continue; }
      if (c === '>' || c === '<' || c === '=') { let op = c; if (s[i + 1] === '=') { op += '='; i++; } i++; out.push({ k: 'O', t: op === '>' ? '>=' : op === '<' ? '<=' : op }); continue; }
      if (isD(c) || c === '.') {
        let j = i; while (j < s.length && (isD(s[j]) || s[j] === '.' || s[j] === ':')) j++;
        const t = { k: 'N', t: s.slice(i, j), n: 0, u: '' };
        if (t.t.includes(':')) { const m = /^(\d+):(\d+)/.exec(t.t); if (!m || +m[1] > 23 || +m[2] > 59) throw "bad time '" + t.t + "'"; t.n = +m[1] * 60 + +m[2]; t.u = 't'; }
        else { t.n = parseFloat(t.t); if (!Number.isFinite(t.n)) throw "bad number '" + t.t + "'"; }
        let k = j; while (s[k] === ' ') k++;  // a unit after one space ("250 F", "2 h") or a degree sign
        let e = k; if (s[e] === '°') e++;
        let w = e; while (w < s.length && isA(s[w])) w++;
        if (k > j && (UNITS[s.slice(e, w).toLowerCase()] || e > k)) j = e;
        if (s[j] === '°') j++;
        if (isA(s[j])) { let k2 = j; while (isA(s[k2])) k2++; const u = s.slice(j, k2).toLowerCase(); if (!UNITS[u]) throw "unknown unit '" + u + "'"; t.u = UNITS[u]; j = k2; }
        out.push(t); i = j; continue;
      }
      if (isA(c) || c === '_') { let j = i; while (isW(s[j])) j++; out.push({ k: 'W', t: s.slice(i, j).toLowerCase() }); i = j; continue; }
      throw "unexpected '" + c + "'";
    }
    out.push({ k: 'E', t: '' });
    return out;
  }
  const food = t => { const m = t.k === 'W' && /^food([1-6])$/.exec(t.t); return m ? +m[1] : null; };
  const hhmm = n => String(Math.floor(n / 60)).padStart(2, '0') + ':' + String(n % 60).padStart(2, '0');
  const dur = t => t.k === 'N' && !/[FCt]/.test(t.u || '_') ? (t.u === 'h' ? t.n * 60 : t.n) : null;
  // A temperature in the device unit (an explicit F/C suffix is converted).
  function temp(t, f) {
    if (t.k !== 'N' || !(t.u === '' || t.u === 'F' || t.u === 'C')) return null;
    if (!t.u || (t.u === 'F') === f) return t.n;
    return Math.round(f ? t.n * 9 / 5 + 32 : (t.n - 32) * 5 / 9);
  }
  function step(text, f) {
    const t = tokenize(text); let i = 0, pit = null, hold = false, shut = false, note = '', any = false, keep = null, turbo = null;
    while (t[i].k === 'W' && t[i].t !== 'until') {
      const w = t[i].t;
      if (w === 'pit' || w === 'hold' || w === 'set') {
        i++; if (t[i].k === 'W' && t[i].t === 'to') i++;
        const v = temp(t[i], f); if (v == null) throw "expected a temperature after '" + (w === 'hold' ? 'hold' : 'pit') + "'";
        pit = v; hold = hold || w === 'hold'; i++;
      } else if (w === 'notify' || w === 'alert') {
        i++; if (t[i].k !== 'S') throw 'notify needs a quoted message';
        note = t[i].t; i++;
      } else if (w === 'keep') {  // keep foodN T: the controller moves the pit to keep that food at T (and stays, like hold)
        i++; const p = food(t[i]); if (p == null) throw 'keep needs a food probe and a temperature, e.g. keep food1 150';
        i++; if (t[i].k === 'W' && t[i].t === 'at') i++;
        const v = temp(t[i], f); if (v == null) throw "expected a temperature after 'keep'";
        keep = { probe: p, temp: v }; i++;
      } else if (w === 'turbo') {
        i++; if (!(t[i].k === 'W' && (t[i].t === 'on' || t[i].t === 'off'))) throw 'turbo needs on or off';
        turbo = t[i].t === 'on'; i++;
      } else if (w === 'shutdown' || w === 'stop' || w === 'off') { shut = true; i++; } else if (w === 'then') { i++; continue; } else throw "unknown action '" + w + "'";
      any = true;
    }
    if (!any) throw 'step has no action (pit / hold / keep / turbo / notify / shutdown)';
    if (note.includes('"')) throw U('a notification with double quotes');
    if (shut && pit != null) throw U('a pit temperature and shutdown in one step');
    if (keep && (pit != null || shut)) throw U("'keep' with a pit temperature or shutdown in one step");
    // turbo: on during this step or not (parse() checks 'turbo on/off' against the step before: the text says only changes)
    const st = { kind: shut ? 'shutdown' : keep ? 'keep' : hold ? 'hold' : pit != null ? 'pit' : 'notify', temp: keep ? String(keep.temp) : pit == null ? '' : String(pit),
      probe: keep ? keep.probe : 1, turbo: false, notify: note, done: '', until: [] };
    if (turbo != null) st.tset = turbo;
    if (t[i].k === 'E') return st;
    if (!(t[i].k === 'W' && t[i].t === 'until')) throw "expected 'until'";
    if (st.kind === 'hold' || st.kind === 'shutdown' || st.kind === 'keep') throw U("'until' on a " + st.kind + ' step');
    i++;
    for (;;) {
      if (t[i].k !== 'W') throw "expected a condition after 'until'/'or'";
      const w = t[i].t, c = { type: '', probe: 1, value: '', unit: 'm', held: '' };
      if (w === 'after') {
        i++; const d = dur(t[i]); if (d == null) throw "after needs a duration, e.g. 'after 2h'";
        c.type = 'after'; c.unit = d >= 60 && d % 60 === 0 ? 'h' : 'm'; c.value = String(c.unit === 'h' ? d / 60 : d); i++;
      } else if (w === 'at') {
        i++; if (t[i].k !== 'N' || t[i].u !== 't') throw "at needs a time, e.g. 'at 17:30'";
        c.type = 'at'; c.value = hhmm(t[i].n); i++;
      } else if (w === 'stall_start' || w === 'stall_end') {
        i++; const p = food(t[i]);
        if (p == null) { if (t[i].k === 'W' && t[i].t === 'pit') throw U('a pit stall'); throw w + ' needs a probe name'; }
        c.type = w; c.probe = p; i++;
      } else {
        const p = w === 'pit' ? 0 : food(t[i]); if (p == null) throw "unknown probe '" + w + "'";
        i++;
        if (t[i].k === 'W' && t[i].t === 'done') { if (!p) throw U("'pit done'"); c.type = 'done'; c.probe = p; i++; }
        else if (t[i].k === 'W' && t[i].t === 'stall') {
          i++; c.type = 'stall_start';
          if (t[i].k === 'W' && /^(ends|end|over)$/.test(t[i].t)) { c.type = 'stall_end'; i++; } else if (t[i].k === 'W' && /^(starts|start)$/.test(t[i].t)) i++;
          if (!p) throw U('a pit stall'); c.probe = p;
        } else if (t[i].k === 'O' && (t[i].t === '>=' || t[i].t === '<=')) {
          const ge = t[i].t === '>='; i++;
          const v = temp(t[i], f); if (v == null) throw "expected a temperature after '>='";
          i++;
          if (!p) { if (!ge) throw U("'pit <='"); c.type = 'pit'; } else { c.type = ge ? 'gte' : 'lte'; c.probe = p; }
          c.value = String(v);
        } else throw "expected >=, <=, 'done' or 'stall' after '" + w + "'";
      }
      if (t[i].k === 'W' && t[i].t === 'for') {
        i++; const d = dur(t[i]); if (d == null) throw "for needs a duration, e.g. 'for 30m'";
        if (!HELD[c.type]) throw U("'for' on this condition");
        c.held = String(d); i++;
      }
      st.until.push(c);
      if (t[i].k === 'W' && t[i].t === 'or') { i++; continue; }
      break;
    }
    // A notification after the conditions ("until food1 >= 165 notify ..."): sent when they're met (the step ends).
    if (t[i].k === 'W' && (t[i].t === 'notify' || t[i].t === 'alert')) {
      i++; if (t[i].k !== 'S') throw 'notify needs a quoted message';
      st.done = t[i].t; i++;
      if (st.done.includes('"')) throw U('a notification with double quotes');
    }
    if (t[i].k !== 'E') throw "unexpected '" + t[i].t + "' at end of step";
    return st;
  }
  // Text -> {prog} | {error} (the controller would refuse it too) | {unsupported} (fine, but not for the step editor).
  function parse(text, f) {
    const parts = []; let cur = '', q = '';
    for (const ch of String(text || '')) {
      if (q) { cur += ch; if (ch === q) q = ''; continue; }
      if (ch === '"' || ch === "'") { q = ch; cur += ch; continue; }
      if (ch === ';' || ch === '\n' || ch === '\r') { parts.push(cur); cur = ''; continue; }
      cur += ch;
    }
    parts.push(cur);
    const prog = { name: '', steps: [] }; let n = 0;
    for (const part of parts) {
      let s = part.replace(/^[ \t]+/, ''); if (!s) continue;
      if (s.slice(0, 5).toLowerCase() === 'name:') { prog.name = s.slice(5).trim(); continue; }
      const m = /^\d+[:.)]/.exec(s); if (m) s = s.slice(m[0].length);
      n++;
      try { prog.steps.push(step(s, f)); } catch (e) { return e && e.u ? { unsupported: 'step ' + n + ': ' + e.u } : { error: 'step ' + n + ': ' + e }; }
    }
    // Turbo stays as the last 'turbo on/off' left it: each step shows whether it's on (a repeat isn't shown as steps).
    let on = false;
    for (let k = 0; k < prog.steps.length; k++) {
      const s = prog.steps[k];
      if ('tset' in s) {
        if (s.tset === on) return { unsupported: 'step ' + (k + 1) + ": 'turbo " + (on ? 'on' : 'off') + "' when it already is" };
        on = s.tset; delete s.tset;
      }
      s.turbo = on;
    }
    return prog.steps.length ? { prog } : { error: 'program has no steps' };
  }
  const numTxt = v => { const n = parseFloat(v); return Number.isFinite(n) ? String(n) : '?'; };
  const durTxt = m => !Number.isFinite(m) ? '?' : m >= 60 && m % 60 === 0 ? m / 60 + 'h' : m + 'm';
  function cond(c) {
    const P = 'food' + c.probe;
    const s = c.type === 'gte' ? P + ' >= ' + numTxt(c.value) : c.type === 'lte' ? P + ' <= ' + numTxt(c.value) : c.type === 'pit' ? 'pit >= ' + numTxt(c.value)
      : c.type === 'done' ? P + ' done' : c.type === 'after' ? 'after ' + durTxt(parseFloat(c.value) * (c.unit === 'h' ? 60 : 1))
        : c.type === 'at' ? 'at ' + (c.value || '?') : c.type + ' ' + P;
    const h = parseFloat(c.held);
    return s + (HELD[c.type] && h > 0 ? ' for ' + durTxt(h) : '');
  }
  // Steps -> text, in the presets' style ("name: X; pit 250 until food1 >= 165 for 30m; hold 200 notify \"Done\"") and the
  // controller's order (format_program): pit/hold, keep, turbo (only where it changes), notify, shutdown, until, notify.
  function format(p, sep) {
    const out = []; if ((p.name || '').trim()) out.push('name: ' + p.name.trim());
    let on = false;
    p.steps.forEach(s => {
      const a = [], conds = (s.kind === 'pit' || s.kind === 'notify') && s.until.length;
      if (s.kind === 'pit' || s.kind === 'hold') a.push(s.kind + ' ' + numTxt(s.temp));
      if (s.kind === 'keep') a.push('keep food' + (s.probe || 1) + ' ' + numTxt(s.temp));
      if (!!s.turbo !== on) { on = !!s.turbo; a.push(on ? 'turbo on' : 'turbo off'); }
      if ((s.notify || '').trim()) a.push('notify "' + s.notify.trim() + '"');
      if (s.kind === 'shutdown') a.push('shutdown');
      if (conds) s.until.forEach((c, k) => a.push((k ? 'or ' : 'until ') + cond(c)));
      if (conds && (s.done || '').trim()) a.push('notify "' + s.done.trim() + '"');
      out.push(a.join(' '));
    });
    return out.join(sep || '; ');
  }
  const range = f => f ? [200, 700] : [93, 371];  // the stock controller's pit range
  // Problems the editor can see before sending (the controller still checks, and its error is shown after loading).
  function check(p, f) {
    const E = [], [lo, hi] = range(f), u = f ? '°F' : '°C';
    if (/[;"'\n\r]/.test(p.name || '')) E.push("The name can't contain ; or quotes");
    if (!p.steps.length) E.push('Add a step');
    p.steps.forEach((s, i) => {
      const add = m => E.push('Step ' + (i + 1) + ': ' + m), last = i === p.steps.length - 1;
      if (s.kind === 'pit' || s.kind === 'hold') {
        const v = parseFloat(s.temp);
        if (!Number.isFinite(v)) add('set the pit temperature'); else if (v < lo || v > hi) add('the pit range is ' + lo + '–' + hi + u);
      }
      if (s.kind === 'keep') {
        const v = parseFloat(s.temp), [klo, khi] = f ? [104, 203] : [40, 95];
        if (!Number.isFinite(v)) add('set the food temperature to keep'); else if (v < klo || v > khi) add('keep a food between ' + klo + ' and ' + khi + u);
      }
      if (s.turbo && (s.kind === 'hold' || s.kind === 'keep' || last)) add("Turbo can't stay on where the program holds or ends: untick it here");
      if (s.kind === 'hold' && !last) add('"Hold at" must be the last step (the program stays there)');
      if (s.kind === 'keep' && !last) add('"Keep food at" must be the last step (the program stays there)');
      if (s.kind === 'shutdown' && !last) add('"Shut down" ends the program: the steps after it never run');
      const turboChange = !!s.turbo !== !!(i && p.steps[i - 1].turbo);
      if (s.kind === 'notify' && !(s.notify || '').trim() && !turboChange) add('write the notification');
      if ((s.notify || '').includes('"') || (s.done || '').includes('"')) add("the notification can't contain double quotes");
      if (s.kind === 'pit' || s.kind === 'notify') s.until.forEach(c => {
        const v = parseFloat(c.value);
        if (TEMP[c.type] && !Number.isFinite(v)) add('a condition needs a temperature');
        if (c.type === 'after' && !(v > 0)) add('a condition needs a time in the step');
        if (c.type === 'at' && !/^\d{1,2}:\d{2}$/.test(c.value || '')) add('a condition needs a clock time');
        if (HELD[c.type] && c.held !== '' && !(parseFloat(c.held) >= 0)) add('"held for" needs minutes');
      });
    });
    return E;
  }

  // ---- the step editor. env: el() container, isF(), unit(), labels() [6 probe names], text() the controller's
  // program text (null = unknown), max() text limit (0 = none), load(text) -> Promise (false = failed), toast(msg),
  // and optionally idle() (nothing running) and start() -> Promise: then "Load and start" is offered.
  const KINDS = [['pit', 'Set pit to'], ['hold', 'Hold at'], ['keep', 'Keep food at'], ['notify', 'Notify only'], ['shutdown', 'Shut down']];
  const CONDS = [['gte', 'Food probe reaches'], ['lte', 'Food probe drops to'], ['pit', 'Pit reaches'], ['done', 'Probe done'],
    ['after', 'Time in step'], ['at', 'Clock time'], ['stall_start', 'Stall starts'], ['stall_end', 'Stall ends']];
  const h = v => String(v == null ? '' : v).replace(/[&<>"']/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' })[c]);
  const opt = (list, cur) => list.map(([v, l]) => `<option value="${h(v)}"${String(v) === String(cur) ? ' selected' : ''}>${h(l)}</option>`).join('');
  // ---- the simple form (the default): most smoker cooks are "smoke at A until the meat reaches B, maybe wrap, then
  // cook at C until D, then keep it warm or turn off". Reverse sear is the same with a hot second stage; 3-2-1 ribs
  // go by time. Presets in °F (converted for a °C controller); the form writes an ordinary program.
  const COOKS = [
    ['pork', 'Pork shoulder / butt', 'two', { t1: 250, d1: 165, wrap: 'paper', t2: 275, d2: 203, after: 'hold' }, 'Smoke low through the stall (~160-170°F), wrap if you like, finish hotter to ~203°F (probe tender).'],
    ['brisket', 'Brisket', 'two', { t1: 250, d1: 165, wrap: 'paper', t2: 275, d2: 203, after: 'hold' }, 'Smoke to ~165°F for the bark, wrap in butcher paper, finish to ~203°F, rest at least an hour.'],
    ['ribs321', 'Ribs, 3-2-1', '321', { t1: 225, h1: 3, h2: 2, h3: 1, after: 'hold' }, 'Spare ribs: 3 h smoke, 2 h wrapped in foil, 1 h unwrapped to firm up and sauce (2-2-1 for baby backs).'],
    ['ribs', 'Ribs, to temperature', 'one', { t1: 275, d1: 198, after: 'hold' }, 'Done at ~195-203°F, when they bend and crack; no wrap needed at 275°F.'],
    ['chicken', 'Whole chicken', 'one', { t1: 325, d1: 165, after: 'off' }, 'Hot and fast for crisp skin; 165°F in the breast (thighs run hotter).'],
    ['pieces', 'Chicken pieces', 'one', { t1: 350, d1: 175, after: 'off' }, 'Thighs and drums are best at 175-185°F.'],
    ['turkey', 'Turkey', 'one', { t1: 300, d1: 162, after: 'hold' }, '160-165°F in the breast; it coasts a few degrees while it rests.'],
    ['steak', 'Steak, reverse sear', 'sear', { t1: 225, d1: 115, t2: 700, d2: 130, after: 'off' }, 'Smoke to 10-15°F under your doneness, then sear as hot as the grill goes (130°F = medium rare).'],
    ['roast', 'Beef roast / prime rib, reverse sear', 'sear', { t1: 225, d1: 120, t2: 500, d2: 130, after: 'hold' }, 'Smoke low to ~120°F, then a hot finish for the crust; 130°F = medium rare.'],
    ['salmon', 'Salmon', 'one', { t1: 225, d1: 140, after: 'off' }, '140-145°F; a dry brine first keeps it moist.'],
    ['sausage', 'Sausages', 'one', { t1: 250, d1: 160, after: 'off' }, 'Pork 160°F, chicken 165°F.'],
    ['loin', 'Pork loin', 'one', { t1: 250, d1: 145, after: 'off' }, '145°F and rest: it is lean, so take it off on time.'],
  ];
  const WRAPS = [['none', "Don't wrap"], ['paper', 'Wrap in butcher paper'], ['foil', 'Wrap in foil']];
  function editor(env) {
    const S = { prog: { name: '', steps: [] }, mode: 'simple', raw: '', note: '', src: null, touched: false, sent: null, userText: false, simple: null };
    // The simple form's values, in the page's unit (°F presets converted for °C).
    function preset(key) {
      const c = COOKS.find(x => x[0] === key) || COOKS[0], f = env.isF(), v = Object.assign({ wrap: 'none' }, c[3]);
      const T = x => x == null ? '' : String(f ? x : Math.round((x - 32) * 5 / 9));
      return { cut: c[0], probe: (S.simple && S.simple.probe) || 1, t1: T(v.t1), d1: T(v.d1), t2: T(v.t2), d2: T(v.d2), wrap: v.wrap,
        h1: v.h1 != null ? String(v.h1) : '', h2: v.h2 != null ? String(v.h2) : '', h3: v.h3 != null ? String(v.h3) : '', after: v.after };
    }
    function simpleProg() {
      const v = S.simple || (S.simple = preset('pork')), c = COOKS.find(x => x[0] === v.cut) || COOKS[0], kind = c[2];
      const until = (val) => [{ type: 'gte', probe: +v.probe || 1, value: String(val), unit: 'h', held: '' }];
      const after = val => [{ type: 'after', probe: 1, value: String(val), unit: 'h', held: '' }];
      const steps = [], name = c[1].replace(/[;"]/g, '').slice(0, 30);
      if (kind === '321') {
        steps.push({ kind: 'pit', temp: v.t1, notify: '', until: after(v.h1) });
        steps.push({ kind: 'pit', temp: v.t1, notify: 'Wrap the ribs in foil now', until: after(v.h2) });
        steps.push({ kind: 'pit', temp: v.t1, notify: 'Unwrap the ribs (and sauce them)', until: after(v.h3) });
      } else {
        steps.push({ kind: 'pit', temp: v.t1, notify: '', until: until(v.d1) });
        if (kind === 'two' && !(v.wrap === 'none' && String(v.t2) === String(v.t1)))
          steps.push({ kind: 'pit', temp: v.t2, notify: v.wrap === 'paper' ? 'Wrap it in butcher paper now' : v.wrap === 'foil' ? 'Wrap it in foil now' : '', until: until(v.d2) });
        else if (kind === 'two') steps[0].until = until(v.d2);
        if (kind === 'sear') steps.push({ kind: 'pit', temp: v.t2, notify: 'Time to sear: the pit is heading up to ' + v.t2 + env.unit(), until: until(v.d2) });
      }
      const done = name + ' is done' + (v.after === 'hold' ? ': rest it' : '');
      steps.push(v.after === 'hold' ? { kind: 'hold', temp: env.isF() ? '200' : '93', notify: done, until: [] } : { kind: 'shutdown', temp: '', notify: done, until: [] });
      return { name, steps };
    }
    const text = () => S.mode === 'text' ? S.raw : S.mode === 'simple' ? format(simpleProg()) : format(S.prog);
    const same = (srv, t) => srv.trim() === t.trim() || (srv.length >= 250 && srv.endsWith('...') && t.trim().startsWith(srv.slice(0, -3).trim()));
    function adopt(t) {
      // (the simple form stays put: it sets up a new cook; Advanced shows the controller's program)
      const keep = S.mode === 'simple';
      S.note = ''; S.raw = t;
      if (!t.trim()) { S.prog = { name: '', steps: [] }; S.mode = keep ? 'simple' : S.userText ? 'text' : 'steps'; return; }
      if (t.length >= 250 && t.endsWith('...')) { if (!keep) S.mode = 'text'; S.note = 'The controller shows only the start of programs longer than 255 characters.'; return; }
      const r = parse(t, env.isF());
      if (r.prog) { S.prog = r.prog; if (!keep) S.mode = S.userText ? 'text' : 'steps'; return; }
      if (!keep) S.mode = 'text';
      S.note = "The step editor can't show this program (" + (r.unsupported || r.error) + '), so it is shown as text.';
    }
    // Follow the controller's program (a preset picked, a load from elsewhere) unless there are edits not loaded yet.
    function sync() {
      const srv = env.text(); if (srv == null) return;
      if (S.sent != null && same(srv, S.sent)) { S.touched = false; S.sent = null; S.src = srv; return; }
      if (S.touched || srv === S.src) return;
      S.src = srv; adopt(srv);
    }
    function stepHTML(s, i, n, f, u, labels) {
      const id = 'pe-s' + i, N = 'Step ' + (i + 1), [lo, hi] = range(f);
      const conds = s.kind === 'pit' || s.kind === 'notify';
      const tempIn = (key, val, label, extra, pit) => `<span class="pe-unit"><input id="${id}-${key}" type="number" inputmode="${pit ? 'numeric' : 'decimal'}" data-pe="${key}" data-i="${i}" value="${h(val)}" aria-label="${h(label)}"${extra || ''}><span>${h(u)}</span></span>`;
      const cs = conds ? s.until.map((c, k) => {
        const cid = id + '-c' + k, CN = N + ', condition ' + (k + 1), at = ` data-i="${i}" data-k="${k}"`;
        let v = '';
        if (TEMP[c.type]) v = `<span class="pe-unit"><input id="${cid}-v" type="number" inputmode="decimal" data-pe="cval"${at} value="${h(c.value)}" aria-label="${h(CN + ' temperature')}"><span>${h(u)}</span></span>`;
        else if (c.type === 'after') v = `<span class="pe-unit"><input id="${cid}-v" type="number" inputmode="decimal" min="0" data-pe="cval"${at} value="${h(c.value)}" aria-label="${h(CN + ' time in step')}">
          <select id="${cid}-u" data-pe="cunit"${at} aria-label="${h(CN + ' unit')}">${opt([['h', 'hours'], ['m', 'min']], c.unit)}</select></span>`;
        else if (c.type === 'at') v = `<input id="${cid}-v" type="time" data-pe="cval"${at} value="${h(c.value)}" aria-label="${h(CN + ' clock time')}">`;
        return `<div class="pe-cond"><span class="pe-or">${k ? 'or' : 'until'}</span>
          <select id="${cid}-type" data-pe="ctype"${at} aria-label="${h(CN)}">${opt(CONDS, c.type)}</select>
          ${PROBE[c.type] ? `<select id="${cid}-p" data-pe="cprobe"${at} aria-label="${h(CN + ' probe')}">${opt(labels.map((l, j) => [j + 1, l]), c.probe)}</select>` : ''}${v}
          ${HELD[c.type] ? `<label class="pe-held">held for <input id="${cid}-held" type="number" inputmode="numeric" min="0" data-pe="cheld"${at} value="${h(c.held)}" placeholder="0"> min</label>` : ''}
          <button type="button" class="btn pe-x" data-pe-act="del-cond"${at} aria-label="${h('Remove ' + CN.toLowerCase())}">×</button></div>`;
      }).join('') : '';
      const hint = s.kind === 'hold' ? 'Stays at this temperature until you stop the program.' : s.kind === 'shutdown' ? 'Ends the program.'
        : s.kind === 'keep' ? 'The controller moves the pit to keep this food at the temperature, until you stop the program.'
        : !s.until.length ? (i === n - 1 ? 'No condition: the program ends here and the pit stays at this temperature.' : 'No condition: moves straight on to the next step.') : '';
      return `<li class="pe-step" role="group" aria-label="${N}">
        <div class="pe-sh"><span class="pe-n" aria-hidden="true">${i + 1}</span>
          <select id="${id}-kind" data-pe="kind" data-i="${i}" aria-label="${N} action">${opt(KINDS, s.kind)}</select>
          ${s.kind === 'pit' || s.kind === 'hold' ? tempIn('temp', s.temp, N + ' pit temperature', ` min="${lo}" max="${hi}" step="${f ? 5 : 1}"`, 1) : ''}
          ${s.kind === 'keep' ? `<select id="${id}-kp" data-pe="kprobe" data-i="${i}" aria-label="${N} food to keep">${opt(labels.map((l, j) => [j + 1, l]), s.probe || 1)}</select><span class="pe-at">at</span>${tempIn('temp', s.temp, N + ' food temperature', ' min="0" step="1"')}` : ''}
          ${s.kind !== 'shutdown' || s.turbo ? `<label class="pe-turbo" title="The grill's Turbo: the fan runs flat out (a sear, a fast heat-up)"><input id="${id}-turbo" type="checkbox" data-pe="turbo" data-i="${i}"${s.turbo ? ' checked' : ''}>Turbo (full fan)</label>` : ''}
</div>
        ${cs}
        <div class="pe-sf">${conds ? `<button type="button" class="btn pe-add" id="${id}-addc" data-pe-act="add-cond" data-i="${i}">${s.until.length ? '+ or…' : '+ until…'}</button>` : ''}
          <span class="pe-tools"><button type="button" class="btn pe-x" id="${id}-up" data-pe-act="up" data-i="${i}" aria-label="Move ${N.toLowerCase()} up"${i ? '' : ' disabled'}>↑</button><button type="button" class="btn pe-x" id="${id}-dn" data-pe-act="down" data-i="${i}" aria-label="Move ${N.toLowerCase()} down"${i < n - 1 ? '' : ' disabled'}>↓</button><button type="button" class="btn pe-x" data-pe-act="del-step" data-i="${i}" aria-label="Remove ${N.toLowerCase()}">×</button></span></div>
        ${hint ? `<p class="pe-hint">${h(hint)}</p>` : ''}
        <input id="${id}-note" class="pe-note" type="text" data-pe="notify" data-i="${i}" value="${h(s.notify)}" maxlength="120" placeholder="${s.kind === 'notify' ? 'Notification text' : 'Notify when this step starts (optional)'}" aria-label="${N} notification">
        ${conds && s.until.length ? `<input id="${id}-done" class="pe-note" type="text" data-pe="done" data-i="${i}" value="${h(s.done)}" maxlength="120" placeholder="Notify when it ends (optional)" aria-label="${N} notification when it ends">` : ''}</li>`;
    }
    function simpleHTML() {
      const v = S.simple || (S.simple = preset('pork')), f = env.isF(), u = env.unit(), [lo, hi] = range(f), labels = env.labels();
      const c = COOKS.find(x => x[0] === v.cut) || COOKS[0], kind = c[2];
      const T = (k, label, pit) => `<span class="pe-unit"><input id="ps-${k}" type="number" inputmode="${pit ? 'numeric' : 'decimal'}" data-ps="${k}" value="${h(v[k])}" aria-label="${h(label)}"${pit ? ` min="${lo}" max="${hi}" step="${f ? 5 : 1}"` : ''}><span>${h(u)}</span></span>`;
      const H = (k, label) => `<span class="pe-unit"><input id="ps-${k}" type="number" inputmode="decimal" min="0.5" step="0.5" data-ps="${k}" value="${h(v[k])}" aria-label="${h(label)}"><span>h</span></span>`;
      const line = (lab, body) => `<div class="ps-line"><span class="ps-l">${lab}</span><span class="ps-v">${body}</span></div>`;
      let stages = '';
      if (kind === '321') stages = line('Smoke at', T('t1', 'Smoke at', 1) + ' for ' + H('h1', 'Hours unwrapped first')) + line('Then', 'wrapped in foil for ' + H('h2', 'Hours wrapped')) + line('Then', 'unwrapped (sauce it) for ' + H('h3', 'Hours unwrapped at the end'));
      else if (kind === 'one') stages = line('Cook at', T('t1', 'Cook at', 1) + ' until it reaches ' + T('d1', 'Until the meat reaches'));
      else if (kind === 'sear') stages = line('Smoke at', T('t1', 'Smoke at', 1) + ' until it reaches ' + T('d1', 'Smoke until the meat reaches')) + line('Then sear at', T('t2', 'Sear at', 1) + ' until it reaches ' + T('d2', 'Done at'));
      else stages = line('Smoke at', T('t1', 'Smoke at', 1) + ' until it reaches ' + T('d1', 'Smoke until the meat reaches')) +
        line('Then', `<select id="ps-wrap" data-ps="wrap" aria-label="Wrap">${opt(WRAPS, v.wrap)}</select>`) + line('And finish at', T('t2', 'Finish at', 1) + ' until it reaches ' + T('d2', 'Done at'));
      return `<div class="ps">
        ${line('Food', `<select id="ps-cut" data-ps="cut" aria-label="Food">${opt(COOKS.map(x => [x[0], x[1]]), v.cut)}</select>`)}
        ${kind === '321' ? '' : line('Follow food', `<select id="ps-probe" data-ps="probe" aria-label="Follow food: the food the cook follows">${opt(labels.map((l, j) => [j + 1, l]), v.probe)}</select>`)}
        ${stages}
        ${line('When it\'s done', `<select id="ps-after" data-ps="after" aria-label="When it's done">${opt([['hold', 'Keep it warm at ' + (f ? '200' : '93') + u], ['off', 'Turn the grill off']], v.after)}</select>`)}
        <p class="pe-hint">${h(c[4])}${v.wrap !== 'none' && kind === 'two' ? ' You get a notification when it\'s time to wrap.' : ''}</p>
        <div class="btns"><button type="button" class="btn" id="pe-advanced" data-pe-act="advanced">Edit the steps by hand</button></div></div>`;
    }
    function mainHTML() {
      if (S.mode === 'simple') return simpleHTML();
      if (S.mode === 'text') {
        return `${S.note ? `<p class="pe-msg">${h(S.note)}</p>` : ''}
          <textarea id="progtext" data-pe="raw" spellcheck="false" aria-label="Program text" placeholder='name: Pork butt; pit 250 until food1 >= 165 for 30m; pit 275 until food1 >= 203; hold 200 notify "Done"'>${h(S.raw)}</textarea>
          <div class="btns"><button type="button" class="btn" id="pe-tosteps" data-pe-act="to-steps">Edit as steps</button></div>`;
      }
      const f = env.isF(), u = env.unit(), labels = env.labels(), P = S.prog.steps;
      return `<div class="pe-name"><label for="pe-name">Name</label><input id="pe-name" type="text" data-pe="name" value="${h(S.prog.name)}" maxlength="40" placeholder="e.g. Pork butt" autocomplete="off"></div>
        ${P.length ? `<ol class="pe-steps">${P.map((s, i) => stepHTML(s, i, P.length, f, u, labels)).join('')}</ol>` : '<p class="pe-hint">No steps yet.</p>'}
        <div class="btns"><button type="button" class="btn" id="pe-addstep" data-pe-act="add-step">+ Add step</button><button type="button" class="btn" id="pe-totext" data-pe-act="to-text">Edit as text</button><button type="button" class="btn" id="pe-simple" data-pe-act="simple">Simple form</button></div>`;
    }
    function footHTML() {
      const t = text(), max = env.max(), errs = S.mode === 'steps' ? check(S.prog, env.isF()) : S.mode === 'simple' ? check(simpleProg(), env.isF()) : [], long = max && t.length > max;
      const ok = t.trim() && !errs.length && !long, simple = S.mode === 'simple';
      return `${(S.mode === 'steps' && S.prog.steps.length) || simple ? `<details class="more pe-prev" data-k="pe-prev"><summary>Program text · ${t.length}${max ? '/' + max : ''} characters</summary><pre class="pe-pre">${h(t)}</pre></details>` : ''}
        ${long ? `<p class="err">Too long for the controller's program field (${t.length}/${max} characters): load long programs from Home Assistant.</p>` : ''}
        ${errs.length ? `<ul class="err pe-errs" role="alert">${errs.map(e => `<li>${h(e)}</li>`).join('')}</ul>` : ''}
        ${env.start && env.idle && env.idle() && (S.touched || simple) && S.sent == null
          // Nothing running: one step to cook (Load only keeps it for later, e.g. planning ahead).
          ? `<div class="btns pe-load"><button type="button" class="btn${ok ? ' pri' : ''}" id="pe-loadstart" data-pe-act="loadstart"${ok ? '' : ' disabled'}>Load and start</button>
              <button type="button" class="btn" id="pe-load" data-pe-act="load"${ok ? '' : ' disabled'}>Load only</button></div>`
          : `<div class="btns pe-load"><button type="button" class="btn${(S.touched || simple) && ok ? ' pri' : ''}" id="pe-load" data-pe-act="load"${ok ? '' : ' disabled'}>${simple ? 'Load plan' : 'Load program'}</button>
          <span class="pe-state">${S.sent != null ? 'Sent to the controller' : simple ? 'Load it, then Start' : S.touched ? 'Edited: load it, then Start' : 'This is the controller\'s program'}</span></div>`}`;
    }
    function bind(el) {
      el._pe = 1;
      el.addEventListener('click', e => { const b = e.target.closest('[data-pe-act]'); if (b && el.contains(b) && !b.disabled) act(b.dataset.peAct, +b.dataset.i, +b.dataset.k); });
      el.addEventListener('input', e => { const t = e.target; if (t.dataset && t.dataset.pe && t.tagName !== 'SELECT') { set(t); soft(); }
        if (t.dataset && t.dataset.ps && t.tagName !== 'SELECT') { S.simple[t.dataset.ps] = t.value; S.touched = true; S.sent = null; soft(); } });
      el.addEventListener('change', e => {  // the simple form: a new cut fills in its numbers
        const t = e.target; if (!t.dataset || !t.dataset.ps) return;
        S.touched = true; S.sent = null;
        if (t.dataset.ps === 'cut') S.simple = preset(t.value); else S.simple[t.dataset.ps] = t.value;
        if (t.tagName === 'SELECT') draw(true, t.id); else soft();
      });
      el.addEventListener('focusout', () => setTimeout(() => draw(false), 0));  // what was held back while a field had focus
      el.addEventListener('change', e => {
        const t = e.target; if (!t.dataset || !t.dataset.pe) return;
        set(t);
        if (t.tagName === 'SELECT') return draw(true, t.id);
        if (t.dataset.pe === 'temp') {  // keep the pit inside the controller's range
          const s = S.prog.steps[+t.dataset.i], v = parseFloat(t.value), [lo, hi] = range(env.isF());
          if (s && s.kind !== 'keep' && Number.isFinite(v) && (v < lo || v > hi)) { s.temp = t.value = String(Math.min(hi, Math.max(lo, v))); env.toast('The pit range is ' + lo + '–' + hi + env.unit()); }
        }
        soft();
      });
    }
    function set(t) {
      const k = t.dataset.pe, s = S.prog.steps[+t.dataset.i], c = s && s.until[+t.dataset.k], v = t.value;
      S.touched = true; S.sent = null;
      if (k === 'raw') S.raw = v; else if (k === 'name') S.prog.name = v;
      else if (s && k === 'kind') {  // a food temperature for keep, a pit temperature for the others
        if (v === 'keep' && s.kind !== 'keep') { s.temp = env.isF() ? '150' : '66'; s.probe = s.probe || 1; }
        else if (s.kind === 'keep' && (v === 'pit' || v === 'hold')) s.temp = env.isF() ? '225' : '107';
        s.kind = v;
      } else if (s && k === 'temp') s.temp = v; else if (s && k === 'notify') s.notify = v; else if (s && k === 'done') s.done = v;
      else if (s && k === 'turbo') s.turbo = !!t.checked; else if (s && k === 'kprobe') s.probe = +v;
      else if (c && k === 'ctype') { const cat = x => TEMP[x] ? 'temp' : x; if (cat(c.type) !== cat(v)) c.value = ''; if (v === 'after' && c.type !== 'after') c.unit = 'h'; c.type = v; }
      else if (c && k === 'cprobe') c.probe = +v; else if (c && k === 'cval') c.value = v; else if (c && k === 'cunit') c.unit = v; else if (c && k === 'cheld') c.held = v;
    }
    function act(a, i, k) {
      const P = S.prog.steps;
      if (a === 'load') return load();
      if (a === 'loadstart') return load(true);
      if (a === 'advanced') { if (S.touched) S.prog = simpleProg(); S.mode = 'steps'; S.note = ''; return draw(true, 'pe-addstep'); }
      if (a === 'simple') { S.mode = 'simple'; return draw(true, 'ps-cut'); }
      if (a === 'to-text') { S.raw = format(S.prog); S.mode = 'text'; S.userText = true; S.note = ''; return draw(true, 'progtext'); }
      if (a === 'to-steps') {
        const r = S.raw.trim() ? parse(S.raw, env.isF()) : { prog: { name: '', steps: [] } };
        if (!r.prog) { S.note = "The step editor can't show this (" + (r.unsupported || r.error) + '): keep editing it as text.'; return draw(true, 'pe-tosteps'); }
        S.prog = r.prog; S.mode = 'steps'; S.userText = false; S.note = ''; return draw(true, 'pe-totext');
      }
      S.touched = true; S.sent = null;
      if (a === 'add-step') {
        const lastPit = [...P].reverse().find(s => s.kind === 'pit' && s.temp !== '');
        const at = P.length && /hold|keep|shutdown/.test(P[P.length - 1].kind) ? P.length - 1 : P.length;
        P.splice(at, 0, { kind: 'pit', temp: lastPit ? lastPit.temp : env.isF() ? '225' : '107', notify: '', until: [{ type: 'gte', probe: 1, value: '', unit: 'h', held: '' }] });
        return draw(true, 'pe-s' + at + '-temp');
      }
      if (a === 'del-step') { P.splice(i, 1); return draw(true, 'pe-addstep'); }
      if (a === 'up' && i > 0) { [P[i - 1], P[i]] = [P[i], P[i - 1]]; return draw(true, 'pe-s' + (i - 1) + (i - 1 ? '-up' : '-dn')); }
      if (a === 'down' && i < P.length - 1) { [P[i + 1], P[i]] = [P[i], P[i + 1]]; return draw(true, 'pe-s' + (i + 1) + (i + 1 < P.length - 1 ? '-dn' : '-up')); }
      if (a === 'add-cond' && P[i]) { const prev = P[i].until[P[i].until.length - 1]; P[i].until.push({ type: 'gte', probe: prev ? prev.probe : 1, value: '', unit: 'h', held: '' }); return draw(true, 'pe-s' + i + '-c' + (P[i].until.length - 1) + '-type'); }
      if (a === 'del-cond' && P[i]) { P[i].until.splice(k, 1); return draw(true, 'pe-s' + i + '-addc'); }
      draw(true);
    }
    function load(andStart) {
      const t = text().trim(), max = env.max();
      if (!t) return env.toast('Add a step first');
      if (S.mode === 'steps' && check(S.prog, env.isF()).length) return env.toast('Fix the program first');
      if (max && t.length > max) return env.toast('Too long for the controller: load it from Home Assistant');
      S.sent = t; S.touched = true;
      return Promise.resolve(env.load(t)).then(ok => {
        if (ok === false) { S.sent = null; return draw(true); }
        if (andStart && env.start) return Promise.resolve(env.start()).then(() => { env.toast('Program loaded and started'); draw(true); });
        env.toast('Program sent: press Start when you\'re ready'); draw(true);
      });
    }
    const keepOpen = (el, fn) => { const o = [...el.querySelectorAll('details[data-k]')].filter(d => d.open).map(d => d.dataset.k); fn(); o.forEach(k => { const d = el.querySelector(`details[data-k="${k}"]`); if (d) d.open = true; }); };
    function soft() { const el = env.el(), ft = el && el.querySelector('.pe-foot'); if (ft) keepOpen(ft, () => { ft.innerHTML = footHTML(); }); }
    // Redraw when something changed, never under someone typing; `force` (after a button or menu) keeps focus on `focusId`.
    function draw(force, focusId) {
      const el = env.el(); if (!el) return;
      if (!el._pe) bind(el);
      const html = `<div class="pe-main">${mainHTML()}</div><div class="pe-foot">${footHTML()}</div>`;
      const a = document.activeElement;
      if (!force && (el._h === html || (a && el.contains(a) && /INPUT|TEXTAREA|SELECT/.test(a.tagName)))) return;
      keepOpen(el, () => { el._h = html; el.innerHTML = html; });
      const f = focusId && document.getElementById(focusId);
      if (f && !f.disabled) f.focus({ preventScroll: true });
    }
    // Show a program as steps: the AI's plan (`edited`: not the controller's yet, Load sends it) or, with no text, the
    // controller's own (leaving the simple form).
    function open(t, edited) {
      if (t == null) { const srv = env.text(); t = srv == null ? (S.src || '') : srv; }
      S.mode = 'steps'; S.userText = false; adopt(t);
      S.touched = !!edited; S.sent = null; if (!edited) S.src = t;
      draw(true);
    }
    return { render() { sync(); draw(false); }, text, state: S, load, open };
  }
  return { parse, format, check, editor, range };
})();
// ==== END cook program editor (shared block) ====

// Plan → "Program": two ways to the same stages. "Plan with AI" (the controller's AI writes a program: renderAI)
// and "Build it yourself" (presets and the step editor: shared block above, its own redraws, so edits survive live
// updates). The AI's program opens in the step editor. Programs load through the "Program" text (255 characters at most).
const progEd = PG.editor({
  el: () => $('progedit'), isF, unit: TU, toast,
  labels: () => [1, 2, 3, 4, 5, 6].map(i => { const pr = str(E('select', 'Food ' + i + ' protein')); return 'Food ' + i + (pr && !/^Auto/i.test(pr) ? ' · ' + pr : ''); }),
  text: () => { const e = E('text', 'Program'); return e ? str(e) : null; },
  max: () => { const e = E('text', 'Program'); return (e && parseInt(e.max_length, 10)) || 255; },
  load: t => post('text', 'Program', 'set', { value: t }),
  idle: () => !/Running|Paused/.test(T('Program state') || ''),
  // (Start once the controller holds the new program: its Program text shows it a moment after the load.)
  start: () => new Promise(r => setTimeout(r, 1200)).then(() => post('button', 'Start program', 'press')),
});
let cookTab = null, fromAI = false, aiAskedPlan = null, formOpen = false;  // the tab picked here (remembered in this browser); the stages came from the AI
try { cookTab = localStorage.getItem('smoker-cook-tab'); } catch (e) { /* private window: not remembered */ }
const aiReady = () => !!(AI && LOCAL && AI.provider && AI.key);
function showTab(t, open) {
  cookTab = t; try { localStorage.setItem('smoker-cook-tab', t); } catch (e) { /* not remembered */ }
  if (!open) fromAI = false;
  renderProg();
}
// While a program runs the cook builder folds behind "Change the program"; on a phone the step editor starts folded
// under "Adjust the steps" (a preset and Start are the quick way), and opens for the AI's plan or unsent edits.
const PHONE = () => !!(window.matchMedia && matchMedia('(max-width:560px)').matches);
function planFold(busy) {
  if (!busy) formOpen = false;
  const form = $('cookform'); if (form) form.hidden = busy && !formOpen;
  const chg = $('progchg');
  if (chg) { chg.hidden = !busy; chg.textContent = formOpen ? 'Hide the program' : 'Change the program'; chg.setAttribute('aria-expanded', String(!!formOpen)); }
  const adj = $('progadj');
  if (adj && !adj.dataset.set) { adj.dataset.set = '1'; adj.open = !PHONE(); }
  if (adj && (fromAI || progEd.state.touched)) adj.open = true;
}
function renderProg() {
  const st = T('Program state') || 'Idle', status = T('Program status'), err = T('Program error'), txt = E('text', 'Program');
  const run = st === 'Running', paused = st === 'Paused', known = !!E('text_sensor', 'Program state');
  const b = (name, label, ok, pri, confirm) => E('button', name) ? `<button class="btn${armed[name] ? ' arm' : pri ? ' pri' : ''}" data-a="press" data-n="${esc(name)}"${confirm ? ' data-confirm="1"' : ''}${known && !ok ? ' disabled' : ''}>${armed[name] ? 'Tap again to ' + label.toLowerCase() : label}</button>` : '';
  // (No "Program" text: firmware too old to take a program from this page. Build it yourself is hidden, not a dead end.)
  // (A phone starts on Build it yourself: pick a preset, then Start.)
  const tab = !txt ? 'ai' : cookTab === 'ai' || cookTab === 'build' ? cookTab : aiReady() && !str(txt) && !run && !paused && !PHONE() ? 'ai' : 'build';
  planFold(run || paused);
  // (Without it, only the reason and its one way out show: no tabs, no AI prompt.)
  { const bt = $('ctab-build'); if (bt) bt.hidden = !txt; const tl = bt && bt.closest('.ctabs'); if (tl) tl.hidden = !txt; }
  [['ai', 'aiplan'], ['build', 'cookbuild']].forEach(([k, id]) => {
    const t = $('ctab-' + k); if (t) { t.setAttribute('aria-selected', String(tab === k)); t.tabIndex = tab === k ? 0 : -1; }
    const pane = $(id); if (pane) pane.hidden = tab !== k || !txt;
  });
  put('proghead', `<span><span class="ck-n" aria-hidden="true">2</span>Program</span><span class="chip ${run ? 'hot' : paused ? 'warn' : ''}">${esc(st)}</span>`);
  put('progfrom', fromAI ? '<p class="note ck-from">The AI\'s plan, as stages: change them if you like, then Load and Start. <button class="btn" data-a="cooktab" data-t="ai">See the plan</button></p>' : '');
  put('progpreset', E('select', 'Program preset') ? `<div class="row ck-preset"><span>Start from a preset</span>${sel('select', 'Program preset')}</div>` : '');
  put('progstat', `${status ? `<p style="margin:0">${esc(status)}</p>` : ''}${err ? `<p class="err" role="alert">The controller says: ${esc(err)}</p>` : ''}
    ${txt ? '' : '<p class="note">This controller\'s firmware is too old to take a cook program from this page: update it (<a href="#" data-a="opencard" data-c="dev">Setup › Maintenance</a>), or load programs from Home Assistant.</p>'}`);
  if (txt) progEd.render(); else if ($('progedit').innerHTML) { $('progedit').innerHTML = ''; $('progedit')._h = ''; }
  // Only what can be done now: Start when idle; Pause or Resume, Skip step and Stop while a program runs.
  const idleNow = !run && !paused;
  put('progbtns', `<div class="btns">${!known || idleNow ? b('Start program', 'Start program', idleNow, !progEd.state.touched) : ''}${!known || run ? b('Pause program', 'Pause', run) : ''}${!known || paused ? b('Resume program', 'Resume', paused, true) : ''}${!known || !idleNow ? b('Skip program step', 'Skip step', run || paused, false, true) + b('Stop program', 'Stop', run || paused, false, true) : ''}</div>`);
  const P = LOCAL && LOCAL.plan, sum = [run || paused ? 'program ' + st.toLowerCase() : str(txt) ? 'program loaded' : '',
    P && P.serve_by && P.serve_by * 1000 > Date.now() ? 'serve by ' + atClock(P.serve_by) : ''].filter(Boolean).join(' · ');
  const cs = $('cooksub'); if (cs && cs.textContent !== sum) cs.textContent = sum;
  SECT.want('cook', false, sum || 'plan the next cook');
}
// Plan › Foods: the foods on the grill (the shared food list block below), with the photo buttons when the AI is set
// up (Setup > AI).
const FENV = {
  slots() {
    const out = [];
    for (let i = 1; i <= 6; i++) {
      const L = 'Food ' + i, protE = E('select', L + ' protein'); if (!protE) continue;
      const nameE = E('text', L + ' name'), spotE = E('text', L + ' spot'), srcE = E('select', L + ' probe'), w = E('number', L + ' weight');
      out.push({ n: i, label: L, color: FOODC[i - 1], has: { name: !!nameE, spot: !!spotE, tgt: !!E('number', L + ' target') }, name: str(nameE), spot: str(spotE),
        prof: str(protE), profs: protE.option || [], weight: num(w), wUnit: (w && w.uom) || (isF() ? 'lb' : 'kg'),
        src: str(srcE), srcs: (srcE && srcE.option) || [], t: S(L + ' temperature'), tgt: num(E('number', L + ' target')) });
    }
    return out;
  },
  async set(n, f, v) {
    const L = 'Food ' + n;
    if (f === 'name' || f === 'spot') return post('text', L + ' ' + f, 'set', { value: v });
    if (f === 'prof') return post('select', L + ' protein', 'set', { option: v });
    if (f === 'src') return post('select', L + ' probe', 'set', { option: v });
    if (f === 'weight') return setNum(L + ' weight', v);
    if (f === 'tgt') return setNum(L + ' target', v);
  },
  get tu() { return TU(); },
  toast: t => toast(t),
  draw: () => renderFoods(),
};
function renderFoods() {
  const A = AI, ready = !!(A && LOCAL && A.provider && A.key), busy = (A && A.busy) || {};
  // One button: a phone offers the camera or the photo library itself (a desktop opens the file picker).
  const more = ready ? `<button class="btn" data-a="aipick" data-k="file"${busy.label ? ' disabled' : ''}>${busy.label ? 'Reading the label…' : 'Read a label (photo)'}</button>` : '';
  if (foodHold($('ckfoods'), renderFoods)) return;
  put('ckfoods', foodsHTML(FENV, more));
}

// Grill Wi-Fi setup over Bluetooth (the controller sends what the Char-Griller app would). The password is typed
// here, on the controller's own page: it goes to the controller only (never to Home Assistant) and isn't kept.
function wifiSetup() {
  if (!E('button', 'Grill Wi-Fi: set up')) return '';
  const nets = T('Grill Wi-Fi networks'), ss = E('text', 'Grill Wi-Fi: network name');
  const list = nets && !/^(Scanning|No networks)/.test(nets) ? nets.split(', ').filter(n => n && n !== '…') : [];
  return `<details class="more" data-k="wifi"><summary>Set up the grill's Wi-Fi</summary>
    <p class="note" style="margin-top:4px">Over Bluetooth, like the Char-Griller app (close the app first). 2.4 GHz networks only.</p>
    <div class="btns"><button class="btn" data-a="press" data-n="Grill Wi-Fi: join saved network">Join saved network</button>
      <button class="btn" data-a="press" data-n="Grill Wi-Fi: scan">Scan</button></div>
    ${nets ? `<div class="row"><span>Networks</span><span class="r" style="white-space:normal">${list.length ? list.map(n => `<button class="btn" data-a="wifipick" data-v="${esc(n)}">${esc(n)}</button>`).join(' ') : esc(nets)}</span></div>` : ''}
    <div class="row"><span>Network</span><span class="entry"><input id="wifissid" type="text" autocomplete="off" maxlength="32" value="${esc(str(ss))}" placeholder="name" aria-label="Wi-Fi network name"></span></div>
    <div class="row"><span>Password</span><span class="entry"><input id="wifipass" type="password" autocomplete="new-password" maxlength="63" aria-label="Wi-Fi password">
      <button class="btn pri" data-a="wifijoin">Set up</button></span></div>
    <p class="note">The password goes to the controller and on to the grill; it isn't stored.</p></details>`;
}

// ---------------------------------------------------------------- without Home Assistant: PIN, notifications, place
let geoHits = [];
function renderLocal() {
  renderPlan(); renderShare(); renderAI(); renderStart();
  const L = LOCAL;
  if (!L) { ['lock', 'notif', 'place'].forEach(k => put(k, '')); return; }
  const pw = (id, ph, ac) => `<input id="${id}" type="password" autocomplete="${ac || 'current-password'}" placeholder="${esc(ph)}" aria-label="${esc(ph)}" style="width:150px">`;
  const forgot = '<p class="note">Forgotten it? Hold the controller\'s BOOT button for 10 seconds, or press "Clear the device page PIN" in Home Assistant (or set a new one there: Smoker: Set the device page PIN).</p>';
  // The first PIN can be set whenever none is set (from 1.4.2; older firmware: only within 15 minutes of power-on,
  // first_pin === 0 once that has passed).
  const closed = L.first_pin === 0;
  if (!L.pin) put('lock', `<h3><span>Optional: lock changes on this page with a PIN</span><span class="chip">not set</span></h3>
    <p class="note" style="margin-top:0">Without a PIN everything on this page works for anyone on your Wi-Fi. A PIN stops them changing
      anything (readings stay open). 6+ characters; not 123456 or 111111.</p>
    ${closed ? `<p class="note" role="status"><b>To set it:</b> power the controller off and on (or hold its BOOT button for 10 seconds),
      then set the PIN here within 15 minutes. (A restart from this page doesn't count: anyone on your Wi-Fi could do that.)
      Or set it from Home Assistant (Smoker: Set the device page PIN).</p>`
    : `<div class="row"><span>New PIN</span><span class="entry">${pw('pin1', 'PIN', 'new-password')}</span></div>
    <div class="row"><span>Again</span><span class="entry">${pw('pin2', 'Same PIN', 'new-password')}<button class="btn pri" data-a="pinset">Set PIN</button></span></div>`}`);
  else if (!L.authed) put('lock', `<h3><span>This page's PIN</span><span class="chip bad">locked</span></h3>
    <p class="note" style="margin-top:0">Readings are open; enter the PIN to change anything from this browser.</p>
    <div class="row"><span>PIN</span><span class="entry">${pw('pinin', 'PIN')}<button class="btn pri" data-a="login">Unlock</button></span></div>
    ${L.locked ? `<p class="note">Too many wrong PINs: try again in ${fmt(L.locked)} s.</p>` : ''}${forgot}`);
  else put('lock', `<h3><span>This page's PIN</span><span class="chip ok">unlocked</span></h3>
    <p class="note" style="margin-top:0">This browser can make changes for a week from its last change.</p>
    <div class="btns"><button class="btn" data-a="logout">Lock now</button></div>
    <details class="more" data-k="chpin"><summary>Change the PIN</summary>
      <div class="row"><span>Current</span><span class="entry">${pw('pin0', 'Current PIN')}</span></div>
      <div class="row"><span>New</span><span class="entry">${pw('pin1', 'New PIN', 'new-password')}</span></div>
      <div class="row"><span>Again</span><span class="entry">${pw('pin2', 'New PIN again', 'new-password')}<button class="btn" data-a="pinset">Change</button></span></div></details>${forgot}`);

  const sec = (k, label, ph) => `<div class="row"><span>${label}</span><span class="entry"><input id="sec-${k}" type="password" autocomplete="off" placeholder="${esc(ph)}" aria-label="${esc(label)}" style="width:160px"><button class="btn" data-a="secret" data-k="${k}">Save</button></span></div>`;
  const svc = (name, on, last) => `<span class="chip ${on ? 'ok' : ''}">${name}${on ? ' ✓' : ''}</span>${last ? ` <span class="muted small">${esc(last)}</span>` : ''}`;
  const routes = [['auto', 'Automatic'], ['ha', 'Only via Home Assistant'], ['direct', 'Only straight to my phone'], ['both', 'Both (you may get two)']];
  put('notif', `<h3><span>Notifications</span>${L.ha ? '<span class="chip ok">Home Assistant connected</span>' : '<span class="chip">no Home Assistant</span>'}</h3>
    <div class="row"><span>Send them</span><select data-c="route" aria-label="Where notifications go">${routes.map(([v, t]) => `<option value="${v}"${L.route === v ? ' selected' : ''}>${esc(t)}</option>`).join('')}</select></div>
    <p class="note">${L.route === 'auto' ? 'Automatic: via Home Assistant while it\'s connected, straight to your phone when it isn\'t. ' : ''}Critical alarms (fire out, way too hot) always go straight to your phone too, when a service below is set up.</p>
    <div class="chips" style="margin:6px 0">${svc('ntfy', L.set.ntfy, L.last.ntfy)} ${svc('Pushover', L.set.pushover, L.last.pushover)} ${svc('Telegram', L.set.telegram, L.last.telegram)}</div>
    ${L.authed ? `<details class="more" data-k="ntfy"><summary>ntfy (free app; pick a long random topic)</summary>
        <div class="row"><span>Server</span><span class="entry"><input id="ntfysrv" type="url" value="${esc(L.ntfy_server || 'https://ntfy.sh')}" style="width:160px" aria-label="ntfy server"><button class="btn" data-a="ntfyserver">Save</button></span></div>
        ${sec('ntfy_topic', 'Topic', L.set.ntfy ? 'set · type to replace' : 'e.g. smoker-k3v9x2q7')}
        ${L.set.ntfy ? '<div class="btns"><button class="btn" data-a="secret" data-k="ntfy_topic" data-clear="1">Remove ntfy</button></div>' : ''}</details>
      <details class="more" data-k="po"><summary>Pushover</summary>
        ${sec('pushover_user', 'User key', L.set.pushover ? 'set · type to replace' : 'from pushover.net')}${sec('pushover_token', 'App token', L.set.pushover ? 'set · type to replace' : 'create an app on pushover.net')}
        ${L.set.pushover ? '<div class="btns"><button class="btn" data-a="secret" data-k="pushover_user" data-clear="1">Remove Pushover</button></div>' : ''}</details>
      <details class="more" data-k="tg"><summary>Telegram</summary>
        ${sec('telegram_token', 'Bot token', L.set.telegram ? 'set · type to replace' : 'from @BotFather')}${sec('telegram_chat', 'Chat ID', L.set.telegram ? 'set · type to replace' : 'your chat with the bot')}
        ${L.set.telegram ? '<div class="btns"><button class="btn" data-a="secret" data-k="telegram_token" data-clear="1">Remove Telegram</button></div>' : ''}</details>
      <p class="note">Keys are stored on the controller and can be replaced or removed, never read back.</p>
      <div class="btns"><button class="btn" data-a="testnotify"${L.set.ntfy || L.set.pushover || L.set.telegram ? '' : ' disabled'}>Send a test</button></div>`
    : '<p class="note">Unlock this page to set up ntfy, Pushover or Telegram. <button class="btn" data-a="unlock">Unlock</button></p>'}`);

  put('place', `<h3><span>Weather and time</span>${L.location ? '<span class="chip ok">weather here</span>' : ''}</h3>
    <div class="row"><span>Weather from</span><span class="r">${L.location ? '<a href="https://open-meteo.com/" target="_blank" rel="noopener">Open-Meteo.com</a> (CC BY 4.0), for your area' + (L.weather_age_min >= 0 ? ' · ' + mins(L.weather_age_min) + ' ago' : '') : L.ha ? 'Home Assistant' : 'nowhere yet'}</span></div>
    ${L.authed ? `${L.location ? `<div class="row"><span>Area</span><span class="r">${fmt(L.lat, 2)}, ${fmt(L.lon, 2)} <button class="btn" data-a="clearplace">Remove</button></span></div>` : ''}
      <div class="row"><span>${L.location ? 'Move to' : 'Your area'}</span><span class="entry"><input id="geoq" type="search" placeholder="Town or postcode" autocomplete="off" style="width:100%;min-width:0;flex:1" aria-label="Town or postcode"><button class="btn" data-a="geo">Find</button></span></div>
      ${geoHits.map(h => `<div class="row"><span class="small">${esc(h.n)}</span><button class="btn" data-a="place" data-lat="${esc(h.lat)}" data-lon="${esc(h.lon)}" data-n="${esc(h.n)}">Use</button></div>`).join('')}
      <p class="note">Stored on the controller, rounded to about 1 km, and only sent to Open-Meteo for the forecast. Searching asks Open-Meteo from this phone.</p>
      <div class="row"><span>Time zone<br><span class="muted small">${L.tz ? 'set' : L.ha ? 'from Home Assistant' : L.tz_peer ? 'from the paired unit' : 'not set: clock times are UTC'}</span></span><button class="btn" data-a="tz">Use this browser's time zone (${esc((Intl.DateTimeFormat().resolvedOptions().timeZone || '').replace(/_/g, ' '))})</button></div>`
    : '<p class="note">Unlock this page to set your area (for the weather) and time zone. <button class="btn" data-a="unlock">Unlock</button></p>'}`);
}

// ---------------------------------------------------------------- chart, plan, journal, Open Pitmaster (stage 2)
let chartHours = 6, HIST = null, JOURNAL = { entries: [], share: {} }, COMMUNITY = null;
const TASTE = [['juicy', 'tender', 'dry', 'tough'], ['undercooked', 'just right', 'overcooked'], ['great bark', 'soft bark'],
  ['good smoke', 'too smoky', 'too little smoke'], ['fat rendered', 'fat not rendered']];
const TASTE_GROUPS = ['Texture', 'Doneness', 'Bark', 'Smoke', 'Fat'];
const COLORS = ['var(--pit)', 'var(--muted)', 'var(--food1, #2563eb)', 'var(--food2, #16a34a)', '#a855f7', '#d97706', '#0891b2', '#db2777'];
async function loadHistory() { try { HIST = await local('history?hours=' + chartHours); } catch (e) { /* older firmware */ } drawChart(); }
async function loadJournal() { try { JOURNAL = await local('journal'); } catch (e) { /* older firmware */ } renderJournal(); renderShare(); }
async function loadCommunity() { try { COMMUNITY = await local('community'); } catch (e) { /* offline */ } renderPlan(); }
// Journal notes save themselves: a moment after typing stops, and when the box is left (no Save button). The page
// isn't redrawn for it, so the caret stays put.
const jnWait = {};
async function jnoteSave(f) {
  const id = f.dataset.jn; clearTimeout(jnWait[id]); delete jnWait[id];
  const v = f.value.slice(0, 99), e = (JOURNAL.entries || []).find(x => x.id === id), st = $('jns-' + id);
  if (e && (e.notes || '') === v) { if (f.value.slice(0, 99) === v) delete f.dataset.dirty; return; }
  try {
    await local('journal/' + id, { notes: v }); if (e) e.notes = v;
    if (f.value.slice(0, 99) === v) delete f.dataset.dirty;
    if (st) st.textContent = 'Saved.';
  } catch (err) { if (st) st.textContent = 'Not saved yet.'; if (/PIN/.test(err.message)) needPin(); else toast(err.message); }
}
async function jpost(path, body) { try { JOURNAL = await local('journal/' + path, body); renderJournal(); renderShare(); return true; } catch (e) { if (/PIN/.test(e.message)) needPin(); else toast(e.message); return false; } }
async function sharePost(path, body) { try { JOURNAL = await local(path, body || {}); renderJournal(); renderShare(); return true; } catch (e) { if (/PIN/.test(e.message)) needPin(); else toast(e.message); return false; } }
const tF = c => c == null ? null : (isF() ? c * 9 / 5 + 32 : c);
const atClock = t => new Date(t * 1000).toLocaleTimeString([], { hour: 'numeric', minute: '2-digit' });
const dayLabel = t => { const d = new Date(t * 1000), now = new Date(); const days = Math.round((new Date(now.toDateString()) - new Date(d.toDateString())) / 864e5);
  return days === 0 ? 'Today' : days === 1 ? 'Yesterday' : d.toLocaleDateString([], { weekday: 'short', month: 'short', day: 'numeric' }); };

// ==== BEGIN food list (shared block) ====
// Plan › Foods, as foods rather than food slots. Identical in the integration's page.html and the controller's ui.js
// (tests/render_page.py checks). Each of the controller's six food slots reads one probe; a food is the slots that
// share a food name ("Food N name"), so one food can have several probes (a turkey's breast and thigh), each with
// where it is ("Food N spot") and its own target. A slot is in use once it has a name, a cut or a weight; the others
// stay out of sight. The page passes `env`: slots() -> [{n, label, color, has: {name, spot, tgt}, name, spot, prof, profs,
// weight, wUnit, src, srcs, t, tgt}], set(n, field, value) -> Promise (field: name|spot|prof|weight|src|tgt), tu (the
// temperature unit), toast(text), draw() (draw the list again).
const FOODS = { open: 0, fresh: new Set(), pick: false };  // pick: the one 'Add food' shows its two ways (photo or by hand)
const foodUsed = s => !!(s.name || (s.prof && !/^(Auto|unknown|unavailable)$/i.test(s.prof)) || (s.weight || 0) > 0 || FOODS.fresh.has(s.n));
function foodGroups(slots) {
  const out = [], by = {};
  slots.filter(foodUsed).forEach(s => {
    const k = s.name ? 'n:' + s.name.trim().toLowerCase() : 's:' + s.n;
    if (!by[k]) out.push(by[k] = { key: k, name: s.name || '', first: s, slots: [] });
    by[k].slots.push(s);
  });
  out.forEach(g => {
    const f = g.first, cut = f.prof && !/^(Auto|unknown|unavailable)$/i.test(f.prof) ? f.prof : '';
    g.cut = cut; g.title = g.name || cut || 'New food';
  });
  return out;
}
const foodFree = slots => slots.find(s => !foodUsed(s));
function foodProbeLine(s, tu) {
  const t = s.t != null && isFinite(s.t) ? Math.round(s.t) + tu : 'no reading';
  return [s.label + (s.src && s.src !== s.label ? ' (' + s.src + ')' : ''), s.spot, t + (s.tgt != null && isFinite(s.tgt) ? ' → ' + Math.round(s.tgt) + tu : '')].filter(Boolean).join(' · ');
}
// The list, the open food's editor, and the buttons (the page adds its photo buttons through `more`).
function foodsHTML(env, more) {
  const slots = env.slots(), groups = foodGroups(slots), tu = env.tu, e = v => esc(v == null ? '' : String(v));
  if (FOODS.open && !groups.some(g => g.slots.some(s => s.n === FOODS.open))) FOODS.open = 0;
  const opt = (list, cur) => (list || []).map(o => `<option${o === cur ? ' selected' : ''}>${e(o)}</option>`).join('') +
    (cur && !(list || []).includes(cur) ? `<option selected>${e(cur)}</option>` : '');
  const row = g => {
    const f = g.first, open = g.slots.some(s => s.n === FOODS.open);
    const sub = [g.name && g.cut ? g.cut : '', (f.weight || 0) > 0 ? +(+f.weight).toFixed(1) + ' ' + f.wUnit : ''].filter(Boolean).join(' · ');
    const head = `<div class="fd-h"><i class="sw" style="background:${f.color}" aria-hidden="true"></i>
      <span class="slot-n"><b>${e(g.title)}</b>${sub ? `<span class="small muted">${e(sub)}</span>` : ''}
        ${g.slots.map(s => `<span class="small muted">${e(foodProbeLine(s, tu))}</span>`).join('')}</span>
      ${open ? '' : `<button class="btn" data-fa="edit" data-n="${f.n}" aria-label="Edit ${e(g.title)}">Edit</button>`}</div>`;
    if (!open) return `<div class="fd">${head}</div>`;
    const probes = g.slots.map(s => `<div class="fd-p">
        ${(s.srcs || []).length ? `<label><span class="small muted">Probe</span><select data-ff="src" data-n="${s.n}" aria-label="Probe">${opt(s.srcs, s.src)}</select></label>` : `<span class="slot-n"><span class="small muted">Probe</span>${e(s.src || s.label)}</span>`}
        ${s.has.spot ? `<label><span class="small muted">Where</span><input id="fds-${s.n}" type="text" maxlength="24" data-ff="spot" data-n="${s.n}" value="${e(s.spot)}" placeholder="breast, thigh…" autocomplete="off"></label>` : ''}
        ${s.has.tgt ? `<label><span class="small muted">Done at</span><span class="pe-unit"><input id="fdt-${s.n}" type="number" inputmode="decimal" step="1" data-ff="tgt" data-n="${s.n}" value="${s.tgt != null && isFinite(s.tgt) ? Math.round(s.tgt) : ''}" aria-label="Target"><span>${e(tu)}</span></span></label>` : ''}
        ${g.slots.length > 1 ? `<button class="btn" data-fa="dropprobe" data-n="${s.n}" aria-label="Remove this probe">Remove</button>` : ''}</div>`).join('');
    return `<div class="fd open">${head}<div class="fd-ed">
      ${f.has.name ? `<label class="fd-w"><span class="small muted">Food</span><input id="fdn-${f.n}" type="text" maxlength="32" data-ff="name" data-n="${f.n}" value="${e(g.name)}" placeholder="Turkey, brisket…" autocomplete="off"></label>` : ''}
      <label><span class="small muted">Cut</span><select data-ff="prof" data-n="${f.n}" aria-label="Cut">${opt(f.profs, f.prof)}</select></label>
      <label><span class="small muted">Weight</span><span class="pe-unit"><input id="fdw-${f.n}" type="number" inputmode="decimal" step="0.1" min="0" data-ff="weight" data-n="${f.n}" value="${(f.weight || 0) > 0 ? f.weight : ''}" aria-label="Weight"><span>${e(f.wUnit)}</span></span></label>
      <div class="fd-ps"><span class="small muted">${g.slots.length > 1 ? 'Its probes' : 'Its probe'}</span>${probes}</div>
      <div class="btns">${f.has.name ? `<button class="btn" data-fa="addprobe" data-n="${f.n}">Add another probe in it</button>` : ''}
        <button class="btn" data-fa="remove" data-n="${f.n}">Remove this food</button><button class="btn pri" data-fa="done">Done</button></div></div></div>`;
  };
  // A probe that's reading but isn't on a food yet.
  const loose = slots.filter(s => !foodUsed(s) && s.t != null && isFinite(s.t));
  return `<div class="fds">${groups.length ? groups.map(row).join('') : `<p class="note" style="margin:0">Nothing added yet. Add each food
      you're cooking: its cut and weight give it a finish time. One food can have several probes (a turkey's breast and thigh).</p>`}
    ${loose.map(s => `<div class="fd fd-l"><span class="small muted">${e(s.label)}${s.src && s.src !== s.label ? ' (' + e(s.src) + ')' : ''} reads ${Math.round(s.t)}${e(tu)}, not on a food yet</span>
      <span class="btns" style="margin:0">${s.has.name ? groups.slice(0, 3).map(g => `<button class="btn" data-fa="join" data-n="${s.n}" data-to="${g.first.n}">Add to ${e(g.title)}</button>`).join('') : ''}
      <button class="btn" data-fa="take" data-n="${s.n}">New food</button></span></div>`).join('')}
    ${more ? `<div class="btns"><button class="btn" data-fa="pick" aria-expanded="${FOODS.pick}">Add food</button></div>
      ${FOODS.pick ? `<div class="btns fd-pick" role="group" aria-label="How to add it">${more}<button class="btn" data-fa="add">Type it in</button></div>` : ''}`
      : `<div class="btns"><button class="btn" data-fa="add">Add food</button></div>`}</div>`;
}
// What goes on the slots a food uses (cleared: name, spot, cut, weight; the probe and target stay as they are).
async function foodClear(env, s) {
  if (s.has.name) await env.set(s.n, 'name', '');
  if (s.has.spot && s.spot) await env.set(s.n, 'spot', '');
  await env.set(s.n, 'prof', 'Auto');
  if ((s.weight || 0) > 0) await env.set(s.n, 'weight', 0);
}
async function foodAct(env, el) {
  const a = el.dataset.fa, n = +el.dataset.n || 0, slots = env.slots(), g = foodGroups(slots).find(x => x.slots.some(s => s.n === n));
  if (a === 'pick') { FOODS.pick = !FOODS.pick; return env.draw(); }
  FOODS.pick = false;
  if (a === 'edit') { FOODS.open = n; return env.draw(); }
  if (a === 'done') { FOODS.fresh.clear(); FOODS.open = 0; return env.draw(); }
  if (a === 'add' || a === 'take') {
    const s = a === 'take' ? slots.find(x => x.n === n) : foodFree(slots);
    if (!s) return env.toast('All six food slots are in use: remove a food first');
    FOODS.fresh.add(s.n); FOODS.open = s.n; return env.draw();
  }
  if (a === 'join') {
    // A probe that's reading joins a food that's already there (the food's name, cut and weight on its slot).
    const s = slots.find(x => x.n === n), to = foodGroups(slots).find(x => x.slots.some(y => y.n === +el.dataset.to));
    if (!s || !to) return;
    const name = to.name || to.title;
    if (!to.name) for (const x of to.slots) await env.set(x.n, 'name', name);
    await env.set(s.n, 'name', name);
    if (to.cut) await env.set(s.n, 'prof', to.first.prof);
    if ((to.first.weight || 0) > 0) await env.set(s.n, 'weight', to.first.weight);
    FOODS.fresh.add(s.n); FOODS.open = to.first.n; env.toast('Say where this probe is in the ' + name.toLowerCase()); return env.draw();
  }
  if (!g) return;
  if (a === 'addprobe') {
    const s = foodFree(slots); if (!s) return env.toast('All six food slots are in use');
    const name = g.name || g.title, f = g.first;
    if (!g.name) for (const x of g.slots) await env.set(x.n, 'name', name);  // several probes: the food needs a name
    await env.set(s.n, 'name', name);
    if (g.cut) await env.set(s.n, 'prof', f.prof);
    if ((f.weight || 0) > 0) await env.set(s.n, 'weight', f.weight);
    FOODS.fresh.add(s.n); env.toast('Pick the probe and say where it is'); return env.draw();
  }
  if (a === 'dropprobe') { const s = g.slots.find(x => x.n === n); FOODS.fresh.delete(n); if (s) await foodClear(env, s); return env.draw(); }
  if (a === 'remove') {
    for (const s of g.slots) { FOODS.fresh.delete(s.n); await foodClear(env, s); }
    FOODS.open = 0; env.toast(g.title + ' removed'); return env.draw();
  }
}
async function foodChange(env, el) {
  const f = el.dataset.ff, n = +el.dataset.n || 0, slots = env.slots(), g = foodGroups(slots).find(x => x.slots.some(s => s.n === n));
  if (!g) return;
  delete el.dataset.dirty;
  let v = el.value;
  if (f === 'weight' || f === 'tgt') { v = parseFloat(v); if (!isFinite(v)) v = 0; if (f === 'tgt' && !v) return; }
  else if (f === 'name' || f === 'spot') v = v.trim();
  // The food's own fields go on every slot it uses; a probe's (which probe, where, its target) on that slot only.
  const on = f === 'name' || f === 'prof' || f === 'weight' ? g.slots : g.slots.filter(s => s.n === n);
  for (const s of on) await env.set(s.n, f, v);
  if (f === 'name' && !v && g.slots.length > 1) env.toast('Without a name, each probe is a food of its own');
}
// Leaving a field (its change) redraws the list; a redraw between pressing a button and letting go would lose the
// press. So redraws wait a moment after a press (the page's draw asks foodHold first).
function foodHold(root, draw) {
  if (!root || !root._down || Date.now() - root._down > 700) return false;
  clearTimeout(root._ht); root._ht = setTimeout(draw, 750);
  return true;
}
function foodWire(root, env) {
  if (!root || root._fw) return;
  root._fw = true;
  root.addEventListener('pointerdown', () => { root._down = Date.now(); }, true);
  root.addEventListener('click', e => { root._down = 0; const b = e.target.closest('[data-fa]'); if (b && root.contains(b)) { e.preventDefault(); foodAct(env, b).catch(err => env.toast(err.message || String(err))); } });
  root.addEventListener('change', e => { const t = e.target; if (t && t.dataset && t.dataset.ff) foodChange(env, t).catch(err => env.toast(err.message || String(err))); });
}
// ==== END food list (shared block) ====
// ==== BEGIN chart readout (shared block) ====
// Tap or drag on the live temperature chart to read a moment (a phone has no hover): a line at that time and a label
// with the time and each line's value. Identical in page.html and ui.js (tests/render_page.py checks). Vertical
// swipes still scroll the page (touch-action: pan-y). o: { W, H, L, R (the drawing's size and side margins), t0, t1 (its
// time range, in the points' unit), near (how far from a point still counts), series: [{ name, color, pts: [[t, v]] }],
// when(t) -> text, unit }.
function chartReadout(box, o) {
  const svg = box && box.querySelector('svg'); if (!svg) return;
  svg.style.touchAction = 'pan-y';
  if (getComputedStyle(box).position === 'static') box.style.position = 'relative';
  const tip = document.createElement('div'); tip.className = 'cr-tip'; tip.hidden = true; box.appendChild(tip);
  const line = document.createElementNS('http://www.w3.org/2000/svg', 'line');
  line.setAttribute('y1', '0'); line.setAttribute('y2', String(o.H)); line.setAttribute('stroke', 'currentColor');
  line.setAttribute('stroke-dasharray', '2 3'); line.style.display = 'none'; svg.appendChild(line);
  let timer = null;
  const show = ev => {
    const r = svg.getBoundingClientRect(), vx = (ev.clientX - r.left) * o.W / r.width;
    if (vx < o.L || vx > o.W - o.R) return;
    const t = o.t0 + (vx - o.L) / (o.W - o.L - o.R) * (o.t1 - o.t0);
    const vals = o.series.map(s => {
      let best = null;
      for (const q of s.pts) if (best == null || Math.abs(q[0] - t) < Math.abs(best[0] - t)) best = q;
      return best && Math.abs(best[0] - t) <= o.near ? `<span><i style="background:${s.color}"></i>${esc(s.name)} ${Math.round(best[1])}${esc(o.unit)}</span>` : '';
    }).filter(Boolean);
    line.setAttribute('x1', String(vx)); line.setAttribute('x2', String(vx)); line.style.display = '';
    tip.innerHTML = `<b>${esc(o.when(t))}</b>${vals.join('') || '<span class="muted">no reading</span>'}`; tip.hidden = false;
    const bw = box.clientWidth, tw = tip.offsetWidth, px = ev.clientX - box.getBoundingClientRect().left;
    tip.style.left = Math.max(0, Math.min(bw - tw, px + 12 + tw > bw ? px - tw - 12 : px + 12)) + 'px';
    clearTimeout(timer);
  };
  const hide = () => { tip.hidden = true; line.style.display = 'none'; };
  svg.addEventListener('pointerdown', ev => { try { svg.setPointerCapture(ev.pointerId); } catch (e) { /* not supported */ } show(ev); });
  svg.addEventListener('pointermove', ev => { if (ev.pointerType === 'mouse' || ev.buttons) show(ev); });
  svg.addEventListener('pointerup', ev => { if (ev.pointerType !== 'mouse') timer = setTimeout(hide, 3000); });
  svg.addEventListener('pointerleave', ev => { if (ev.pointerType === 'mouse') hide(); });
}
// ==== END chart readout (shared block) ====
// ==== BEGIN cook plan (shared block) ====
// The controller's plan for a cook ("Food N plan": the predicted food temperature, taken at the cook's first sound
// prediction): "1;<start epoch>;<step min>;<F|C>;t0,t1,...". Drawn dotted beside the actual temperature, and
// compared with it ("40 min behind plan"). Identical in the integration's page.html and the controller's ui.js.
function parsePlan(text, wantF) {
  const p = String(text || '').split(';');
  if (p.length < 5 || p[0] !== '1') return null;
  const start = parseInt(p[1], 10) * 1000, step = parseInt(p[2], 10) * 60e3, isF = p[3] === 'F';
  const conv = v => isF === wantF ? v : (wantF ? v * 9 / 5 + 32 : (v - 32) * 5 / 9);
  const pts = p[4].split(',').map((v, i) => [start + i * step, conv(parseFloat(v))]).filter(q => isFinite(q[1]));
  return pts.length >= 2 && isFinite(start) && step > 0 ? { pts, start, end: pts[pts.length - 1][0] } : null;
}
// How far ahead (+) or behind (-) plan, in minutes: when did the plan expect today's temperature, against now.
function planDeviation(plan, temp, now) {
  if (!plan || temp == null || !isFinite(temp)) return null;
  const pts = plan.pts;
  if (temp <= pts[0][1]) return null;  // not yet past the plan's starting point
  for (let i = 1; i < pts.length; i++) if (pts[i][1] >= temp) {
    const [t0, v0] = pts[i - 1], [t1, v1] = pts[i];
    const t = v1 === v0 ? t1 : t0 + (t1 - t0) * (temp - v0) / (v1 - v0);
    return Math.round((t - now) / 60000);
  }
  return Math.round((pts[pts.length - 1][0] - now) / 60000);  // already past the plan's end temperature
}
function planWords(dev) {
  if (dev == null) return '';
  const m = Math.abs(dev), t = m < 60 ? m + ' min' : Math.floor(m / 60) + ' h ' + String(m % 60).padStart(2, '0') + ' min';
  return m <= 10 ? 'on plan' : dev > 0 ? t + ' ahead of plan' : t + ' behind plan';
}
// ==== END cook plan (shared block) ====
// ==== BEGIN serve together (shared block) ====
// Several foods, one serve time: when each goes on the grill so that everything is ready together, and when to light
// the grill. Identical in the integration's page.html and the controller's ui.js (tests/render_page.py checks). Each
// food has its whole-cook estimate (minutes, the controller's "Food N estimated total cook time"; the pages pass none
// for a food that isn't set up, with no weight); every food rests for the plan's rest time; foods without an estimate
// are left out. `warm`: minutes to light the grill and come up to temperature before the first food goes on (the Home
// Assistant package allows 45; the controller's own reminder says to light it when the first food goes on: 0).
function serveTogether(serve, rest, warm, foods) {
  if (!serve || !isFinite(serve)) return null;
  const r = Math.max(0, +rest || 0), w = Math.max(0, +warm || 0);
  const list = (foods || []).filter(f => f && f.total != null && isFinite(f.total) && f.total > 0)
    .map(f => ({ slot: f.slot, name: f.name, total: f.total, on: serve - (f.total + r) * 60e3, off: serve - r * 60e3 }))
    .sort((a, b) => a.on - b.on || a.slot - b.slot);
  return { serve, rest: r, foods: list, light: list.length ? list[0].on - w * 60e3 : null };
}
const stClock = t => new Date(t).toLocaleTimeString('en-US', { hour: 'numeric', minute: '2-digit' });
const stDur = m => { m = Math.round(m); return m < 60 ? m + ' min' : Math.floor(m / 60) + ' h' + (m % 60 ? ' ' + String(m % 60).padStart(2, '0') + ' min' : ''); };
// The plan in time order: light the grill, each food on, serve.
function serveSteps(p) {
  if (!p || !p.foods.length) return [];
  const merged = p.light === p.foods[0].on, out = [];
  if (!merged) out.push({ t: p.light, what: 'Light the grill', kind: 'light' });
  p.foods.forEach((f, i) => out.push({ t: f.on, what: (i === 0 && merged ? 'Light the grill, ' + f.name.toLowerCase() : f.name) + ' on', kind: 'on', food: f }));
  out.push({ t: p.serve, what: 'Serve', kind: 'serve' });
  return out;
}
// One line: "1:30 PM pork shoulder on · 4:45 PM chicken thighs on · 7:30 PM serve".
const serveLine = p => serveSteps(p).map(s => stClock(s.t) + ' ' + s.what.charAt(0).toLowerCase() + s.what.slice(1)).join(' · ');
// The timeline (past steps greyed, the next one marked).
function serveHTML(p, now) {
  const steps = serveSteps(p); if (!steps.length) return '';
  const next = steps.findIndex(s => s.t > now);
  return `<ol class="stt" aria-label="When each food goes on">${steps.map((s, i) => `<li class="${s.kind}${next < 0 || i < next ? ' past' : i === next ? ' next' : ''}">
    <span class="stt-t">${esc(stClock(s.t))}</span><span class="stt-w">${esc(s.what)}</span>${s.food ? `<span class="stt-n">${esc(stDur(s.food.total))} on the grill${p.rest ? ', ' + esc(stDur(p.rest)) + ' rest' : ''}</span>` : ''}</li>`).join('')}</ol>`;
}
// ==== END serve together (shared block) ====
// ==== BEGIN cook replay (shared block) ====
// A finished cook, replayed: its curves with a scrubber (drag it, or Play) showing the temperatures at that moment,
// its events (lid, wrap, stall, program steps, charcoal) and, to compare, a second cook overlaid (hours since each
// started). Also the cook as a picture to share (a PNG drawn here: no libraries, nothing sent anywhere). Identical in
// the integration's page.html and the controller's ui.js (tests/render_page.py checks). Each page turns its own
// journal entry into a cook:
//   { id, title, ended (ms), start (ms), unit, pit, total_h, stall_h, rating, tags, photo (image URL or null),
//     series: [{ k: 'pit' | 'target' | 'food', name, pts: [[hours since the start, temperature], ...] }],
//     events: [{ h, k: 'lid' | 'wrap' | 'unwrap' | 'stall_start' | 'stall_end' | 'step' | 'fuel' | 'pulled', slot, v, d }] }
const RP = (() => {
  const X = s => String(s == null ? '' : s).replace(/[&<>"']/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' })[c]);
  const EV = { lid: 'Lid opened', wrap: 'Wrapped', unwrap: 'Unwrapped', stall_start: 'Stall began', stall_end: 'Stall ended',
    step: 'Program step', fuel: 'Charcoal topped up', pulled: 'Off the grill' };
  const MK = { lid: 'L', wrap: 'W', unwrap: 'U', stall_start: 'S', stall_end: 'S', step: 'P', fuel: 'C', pulled: 'O' };
  const COL = { pit: 'var(--pit)', target: 'var(--muted)', food: 'var(--food1)' };
  const hm = h => { const m = Math.max(0, Math.round(h * 60)); return m < 60 ? m + ' min' : Math.floor(m / 60) + ' h ' + String(m % 60).padStart(2, '0') + ' min'; };
  const clk = t => new Date(t).toLocaleTimeString('en-US', { hour: 'numeric', minute: '2-digit' });
  const day = t => new Date(t).toLocaleDateString('en-US', { weekday: 'long', month: 'long', day: 'numeric', year: 'numeric' });
  const deg = (v, u) => v == null || !isFinite(v) ? '--' : Math.round(v) + (u || '');
  function evText(e) {
    let t = EV[e.k] || String(e.k);
    if (e.k === 'lid' && e.d) t = 'Lid open ' + (e.d < 90 ? Math.round(e.d) + ' s' : Math.round(e.d / 60) + ' min');
    if (e.k === 'step' && e.v) t += ' ' + e.v;
    if (e.k === 'fuel' && e.v != null) t += ' to ' + Math.round(e.v) + '%';
    return t + (e.slot && /wrap|stall|pulled/.test(e.k) ? ' (Food ' + e.slot + ')' : '');
  }
  // The temperature at hour h: between two readings up to 30 min apart; nothing outside the recording or across a gap.
  function at(pts, h) {
    if (!pts || !pts.length || h < pts[0][0] - 1e-6 || h > pts[pts.length - 1][0] + 1e-6) return null;
    let lo = 0, hi = pts.length - 1;
    while (hi - lo > 1) { const m = (lo + hi) >> 1; if (pts[m][0] <= h) lo = m; else hi = m; }
    const [x0, y0] = pts[lo], [x1, y1] = pts[hi];
    if (x1 <= x0 || h <= x0) return y0;
    if (x1 - x0 > 0.5) return h - x0 < 0.1 ? y0 : x1 - h < 0.1 ? y1 : null;
    return y0 + (y1 - y0) * (h - x0) / (x1 - x0);
  }
  const span = c => Math.max(0.25, c ? Math.max(c.total_h || 0, ...c.series.map(s => s.pts.length ? s.pts[s.pts.length - 1][0] : 0)) : 0);
  const CSS = `.rp{position:fixed;inset:0;z-index:3000;background:var(--ground);color:var(--ink);overflow:auto;padding:16px}
.rp[hidden]{display:none}
.rp-in{max-width:900px;margin:0 auto;display:flex;flex-direction:column;gap:12px}
.rp-top{display:flex;flex-wrap:wrap;justify-content:space-between;gap:8px 12px;align-items:flex-start}
.rp-top h2{margin:2px 0;font:700 24px/1.2 "Bricolage Grotesque","Instrument Sans",system-ui,sans-serif;border:0;padding:0}
.rp-eye{margin:0;font-size:12px;letter-spacing:.14em;text-transform:uppercase;color:var(--muted);font-weight:600}
.rp-sub{margin:0;color:var(--ink-2);font-size:13.5px}
.rp-tools{display:flex;gap:8px;flex-wrap:wrap}
.rp-card{background:var(--surface);border:1px solid var(--line);border-radius:12px;padding:12px 14px;min-width:0;display:flex;flex-direction:column;gap:10px}
.rp-card h3{margin:0;font:700 16px "Bricolage Grotesque","Instrument Sans",system-ui,sans-serif}
.rp-read{display:flex;flex-wrap:wrap;gap:6px 8px;align-items:center;min-height:28px}
.rp-time{font:600 14px "JetBrains Mono",ui-monospace,monospace;margin-right:4px}
.rp-v{display:inline-flex;align-items:center;gap:6px;font:600 13px "Instrument Sans",system-ui,sans-serif;padding:3px 10px;border-radius:999px;background:var(--sunk);color:var(--ink);white-space:nowrap}
.rp-v i{width:12px;border-top:3px solid;display:inline-block}
.rp-v.cmp i{border-top-style:dashed}
.rp-last{font-size:12.5px;color:var(--ink-2)}
.rp-chart{height:280px;position:relative;touch-action:pan-y;cursor:ew-resize;user-select:none;-webkit-user-select:none}
.rp-chart svg{width:100%;height:100%;display:block}
.rp-chart text{font:11px "JetBrains Mono",ui-monospace,monospace;fill:var(--muted)}
.rp-chart .rp-mk text{font:700 10px "Instrument Sans",system-ui,sans-serif;fill:#fff}
.rp-ctl{display:flex;align-items:center;gap:10px}
.rp-ctl input[type=range]{flex:1 1 auto;min-width:0;width:auto;accent-color:var(--page);min-height:32px;padding:0;border:0;background:none}
.rp-ctl .btn{min-width:84px}
.rp-legend{display:flex;flex-wrap:wrap;gap:6px 14px;font-size:12.5px;color:var(--ink-2)}
.rp-legend i{display:inline-block;width:16px;border-top:3px solid;margin-right:5px;vertical-align:middle}
.rp-legend .cmp i{border-top-style:dashed}
.rp-cmp{display:flex;flex-wrap:wrap;align-items:center;gap:8px;font-size:13.5px}
.rp-cmp select{min-width:0;max-width:100%;flex:1 1 220px}
.rp-evs{list-style:none;margin:0;padding:0}
.rp-evs button{all:unset;box-sizing:border-box;cursor:pointer;display:flex;gap:10px;width:100%;padding:7px 2px;border-top:1px solid var(--line);font-size:13.5px;color:var(--ink)}
.rp-evs li:first-child button{border-top:0}
.rp-evs button:focus-visible{outline:2px solid var(--page);outline-offset:-2px}
.rp-evs .t{font:500 12.5px "JetBrains Mono",ui-monospace,monospace;color:var(--muted);min-width:96px}
.rp-evs li.past button{color:var(--ink-2)}
.rp-evs li.now button{color:var(--page);font-weight:600}
.rp-none{color:var(--muted);font-size:13px;margin:0}
html.rp-open body{overflow:hidden}
@media (max-width:560px){.rp{padding:12px}.rp-chart{height:230px}.rp-top h2{font-size:20px}.rp-evs .t{min-width:80px}}`;
  let el = null, cook = null, cmp = null, pos = 0, playing = 0, opts = {}, back = null, rid = 0;
  function mount() {
    if (el) return el;
    if (!document.getElementById('rp-css')) { const s = document.createElement('style'); s.id = 'rp-css'; s.textContent = CSS; document.head.appendChild(s); }
    el = document.createElement('div'); el.id = 'rp'; el.className = 'rp'; el.hidden = true;
    el.setAttribute('role', 'dialog'); el.setAttribute('aria-modal', 'true'); el.setAttribute('aria-labelledby', 'rp-t');
    document.body.appendChild(el);
    el.addEventListener('click', e => {
      const b = e.target.closest('[data-rp]'); if (!b || !el.contains(b)) return;
      const a = b.dataset.rp;
      if (a === 'close') close();
      else if (a === 'play') play(!playing);
      else if (a === 'ev') { play(false); setPos(parseFloat(b.dataset.h) / span(spanOf())); }
      else if (a === 'png') shareImage(cook).then(r => opts.toast && opts.toast(r === 'shared' ? 'Shared' : r === 'downloaded' ? 'Picture saved' : 'Not shared'), err => opts.toast && opts.toast('Couldn\'t make the picture: ' + err.message));
    });
    el.addEventListener('input', e => { if (e.target.id === 'rp-pos') { play(false); setPos(e.target.value / 1000); } });
    el.addEventListener('change', e => { if (e.target.id === 'rp-cmp') compare(e.target.value); });
    el.addEventListener('keydown', e => { if (e.key === 'Escape') { e.preventDefault(); close(); } });
    window.addEventListener('resize', () => { if (el && !el.hidden) draw(); });
    return el;
  }
  // The longer of the two cooks sets the time axis (both start at 0).
  const spanOf = () => ({ total_h: Math.max(span(cook), cmp ? span(cmp) : 0), series: [] });
  // opts: { others: [{ id, label }] to compare with, load(id) -> Promise<cook>, toast(text) }
  function show(c, o) {
    mount(); cook = c; cmp = null; pos = 0; opts = o || {}; play(false);
    back = document.activeElement;
    const others = (opts.others || []).filter(x => x.id !== c.id);
    el.innerHTML = `<div class="rp-in">
      <div class="rp-top"><div><p class="rp-eye">Cook replay</p><h2 id="rp-t">${X(c.title)}</h2>
        <p class="rp-sub">${X(day(c.ended))} · ${X(hm(c.total_h || span(c)))} in all${c.stall_h ? ' · stall ' + X(hm(c.stall_h)) : ''}</p></div>
        <div class="rp-tools"><button type="button" class="btn" data-rp="png">Share image</button><button type="button" class="btn" data-rp="close">Close</button></div></div>
      <div class="rp-card">
        <div class="rp-read" id="rp-read"></div>
        <div class="rp-chart" id="rp-chart"></div>
        <div class="rp-ctl"><button type="button" class="btn pri" data-rp="play" id="rp-play">Play</button>
          <input type="range" id="rp-pos" min="0" max="1000" step="1" value="0" aria-label="Time in the cook"></div>
        <div class="rp-legend" id="rp-legend"></div>
        ${others.length ? `<label class="rp-cmp"><span>Compare with</span><select id="rp-cmp"><option value="">No other cook</option>${others.map(x => `<option value="${X(x.id)}">${X(x.label)}</option>`).join('')}</select></label>` : ''}
      </div>
      <div class="rp-card"><h3>What happened</h3><ol class="rp-evs" id="rp-evs"></ol></div></div>`;
    el.hidden = false; document.documentElement.classList.add('rp-open');
    draw(); setPos(0);
    const f = el.querySelector('[data-rp=close]'); if (f) f.focus();
  }
  function close() {
    play(false); if (!el) return; el.hidden = true; el.innerHTML = ''; cook = cmp = null; rid++;
    document.documentElement.classList.remove('rp-open');
    if (back && back.focus && document.contains(back)) back.focus();
  }
  function compare(id) {
    const n = ++rid;
    if (!id) { cmp = null; draw(); setPos(pos); return; }
    if (!opts.load) return;
    opts.load(id).then(c => { if (n !== rid || !cook) return; cmp = c; draw(); setPos(pos); },
      err => opts.toast && opts.toast('Couldn\'t load that cook: ' + err.message));
  }
  function play(on) {
    if (playing) { cancelAnimationFrame(playing); playing = 0; }
    const b = el && el.querySelector('#rp-play');
    if (on && cook) {
      if (pos >= 0.999) setPos(0);
      let last = 0;
      const step = t => { if (last) setPos(Math.min(1, pos + (t - last) / 15000)); last = t; playing = pos < 1 ? requestAnimationFrame(step) : 0; if (!playing && b) b.textContent = 'Play'; };
      playing = requestAnimationFrame(step);
    }
    if (b) { b.textContent = playing ? 'Pause' : 'Play'; b.setAttribute('aria-pressed', String(!!playing)); }
  }
  let G = null;  // the drawn chart's scales
  function draw() {
    const box = el && el.querySelector('#rp-chart'); if (!box || !cook) return;
    const W = Math.max(280, box.clientWidth || 600), Hh = box.clientHeight || 280, L = 40, R = 12, B = 24;
    const S = span(spanOf()), all = [cook, cmp].filter(Boolean);
    // Event markers sit in rows above the curves: one that would overlap another goes a row lower (three at most).
    const xh = h => L + (W - L - R) * h / S, rows = [[], [], []];
    const marks = (cook.events || []).filter(e => e.h >= 0 && e.h <= S).map(e => {
      let r = 0; while (r < 2 && rows[r].some(q => Math.abs(q - xh(e.h)) < 18)) r++;
      rows[r].push(xh(e.h)); return { e, r };
    });
    const T = 14 + 18 * Math.max(1, rows.filter(r => r.length).length);
    let lo = Infinity, hi = -Infinity;
    all.forEach(c => c.series.forEach(s => s.pts.forEach(p => { lo = Math.min(lo, p[1]); hi = Math.max(hi, p[1]); })));
    if (!isFinite(lo)) {
      box.innerHTML = '<p class="rp-none">No temperatures were recorded for this cook.</p>';
      G = null; legend(); events(); return;
    }
    const sy = (hi - lo) > 200 ? 50 : (hi - lo) > 80 ? 25 : 10;
    lo = Math.floor((lo - 5) / sy) * sy; hi = Math.ceil((hi + 5) / sy) * sy;
    const x = h => L + (W - L - R) * h / S, y = v => T + (Hh - T - B) * (1 - (v - lo) / (hi - lo));
    G = { x, y, L, R, T, B, W, Hh, S };
    let g = '';
    for (let v = lo; v <= hi; v += sy) g += `<line x1="${L}" x2="${W - R}" y1="${y(v)}" y2="${y(v)}" stroke="var(--line)" stroke-width="1" opacity=".7"/><text x="${L - 6}" y="${y(v) + 4}" text-anchor="end">${v}</text>`;
    const hs = [1, 2, 3, 4, 6, 8, 12].find(k => (W - L - R) * k / S >= 48) || 24;
    for (let h = 0; h <= S + 1e-9; h += hs) g += `<text x="${x(h)}" y="${Hh - 6}" text-anchor="middle">${h}h</text>`;
    const path = (s, dash) => { if (!s.pts.length) return ''; let d = '', prev = null;
      s.pts.forEach(p => { d += (prev != null && p[0] - prev <= 0.5 ? 'L' : 'M') + x(p[0]).toFixed(1) + ',' + y(p[1]).toFixed(1); prev = p[0]; });
      return `<path d="${d}" fill="none" stroke="${COL[s.k] || 'var(--ink-2)'}" stroke-width="${s.k === 'target' ? 1.5 : 2.2}" stroke-linejoin="round"${s.k === 'target' || dash ? ` stroke-dasharray="${dash ? '6 5' : '4 4'}"` : ''}${dash ? ' opacity=".6"' : ''}/>`; };
    const lines = (cmp ? cmp.series.map(s => path(s, true)).join('') : '') + cook.series.map(s => path(s, false)).join('');
    const mk = marks.map(({ e, r }) => `<g class="rp-mk" data-rp="ev" data-h="${e.h}" role="button" tabindex="-1" aria-label="${X(evText(e))} at ${X(hm(e.h))}">
      <line x1="${x(e.h)}" x2="${x(e.h)}" y1="${14 + 18 * r + 8}" y2="${Hh - B}" stroke="var(--muted)" stroke-dasharray="1 3"/>
      <circle cx="${x(e.h)}" cy="${14 + 18 * r}" r="8" fill="${e.k === 'lid' ? 'var(--warn)' : /stall/.test(e.k) ? 'var(--ink-2)' : 'var(--page)'}"/>
      <text x="${x(e.h)}" y="${14 + 18 * r + 3.5}" text-anchor="middle">${MK[e.k] || '•'}</text></g>`).join('');
    // The stall, shaded (from "Stall began" to "Stall ended", or to the end).
    let stall = '';
    (cook.events || []).forEach((e, i, ev) => {
      if (e.k !== 'stall_start') return;
      const end = ev.slice(i + 1).find(o => o.k === 'stall_end' && o.slot === e.slot), h1 = end ? end.h : S;
      stall += `<rect x="${x(e.h)}" y="${T}" width="${Math.max(0, x(Math.min(h1, S)) - x(e.h))}" height="${Hh - B - T}" fill="var(--warn)" opacity=".09"/>`;
    });
    box.innerHTML = `<svg viewBox="0 0 ${W} ${Hh}" role="img" aria-label="Temperatures through the cook">${stall}${g}${lines}${mk}<g id="rp-cur"></g></svg>`;
    const svg = box.querySelector('svg');
    const toPos = e => { const r = svg.getBoundingClientRect(); return Math.max(0, Math.min(1, ((e.clientX - r.left) * W / r.width - L) / (W - L - R))); };
    svg.addEventListener('pointerdown', e => {
      if (e.target.closest('.rp-mk')) return;
      play(false); setPos(toPos(e));
      const mv = ev => setPos(toPos(ev)), up = () => { svg.removeEventListener('pointermove', mv); svg.removeEventListener('pointerup', up); svg.removeEventListener('pointercancel', up); };
      svg.addEventListener('pointermove', mv); svg.addEventListener('pointerup', up); svg.addEventListener('pointercancel', up);
      try { svg.setPointerCapture(e.pointerId); } catch (err) { /* (synthetic events) */ }
    });
    legend(); events();
  }
  function legend() {
    const L = el.querySelector('#rp-legend'); if (!L) return;
    L.innerHTML = cook.series.map(s => `<span><i style="border-color:${COL[s.k]}"></i>${X(s.name)}</span>`).join('') +
      (cmp ? cmp.series.filter(s => s.k !== 'target').map(s => `<span class="cmp"><i style="border-color:${COL[s.k]}"></i>${X(s.name)}, ${X(cmp.title)}</span>`).join('') : '');
  }
  function events() {
    const E = el.querySelector('#rp-evs'); if (!E) return;
    const ev = cook.events || [];
    E.innerHTML = ev.length ? ev.map(e => `<li data-h="${e.h}"><button type="button" data-rp="ev" data-h="${e.h}"><span class="t">${X(hm(e.h))}</span><span>${X(evText(e))}</span></button></li>`).join('')
      : '<li class="rp-none">No events were recorded for this cook (lid, wrap, stall, program steps and charcoal top-ups are kept for cooks from now on).</li>';
  }
  function setPos(p) {
    if (!cook || !el) return;
    pos = Math.max(0, Math.min(1, p || 0));
    const S = span(spanOf()), h = pos * S, u = cook.unit || '';
    const r = el.querySelector('#rp-pos'); if (r && document.activeElement !== r) r.value = Math.round(pos * 1000);
    if (r) r.setAttribute('aria-valuetext', hm(h) + ' in');
    const vals = cook.series.map(s => ({ s, v: at(s.pts, h), c: false })).concat(cmp ? cmp.series.filter(s => s.k !== 'target').map(s => ({ s, v: at(s.pts, h), c: true })) : []);
    const last = (cook.events || []).filter(e => e.h <= h + 1e-6).pop();
    const R = el.querySelector('#rp-read');
    if (R) R.innerHTML = `<span class="rp-time">${X(hm(h))} in · ${X(clk(cook.start + h * 3600e3))}</span>` +
      vals.map(o => `<span class="rp-v${o.c ? ' cmp' : ''}"><i style="border-color:${COL[o.s.k]}"></i>${X(o.c ? 'Other ' + o.s.name.toLowerCase() : o.s.name)} ${X(deg(o.v, u))}</span>`).join('') +
      (last ? `<span class="rp-last">Latest: ${X(evText(last))}, ${X(hm(h - last.h))} before</span>` : '');
    const C = el.querySelector('#rp-cur');
    if (C && G) C.innerHTML = `<line x1="${G.x(h)}" x2="${G.x(h)}" y1="${G.T}" y2="${G.Hh - G.B}" stroke="var(--ink)" stroke-width="1.5"/>` +
      vals.filter(o => o.v != null).map(o => `<circle cx="${G.x(h)}" cy="${G.y(o.v)}" r="4.5" fill="var(--surface)" stroke="${COL[o.s.k]}" stroke-width="2.5"${o.c ? ' opacity=".7"' : ''}/>`).join('');
    const lis = [...el.querySelectorAll('#rp-evs li[data-h]')], done = lis.filter(li => parseFloat(li.dataset.h) <= h + 1e-6).length;
    lis.forEach((li, i) => { li.className = i < done - 1 ? 'past' : i === done - 1 ? 'now' : ''; });
  }
  // ---- the picture (PNG, 1080 x 1350, in the page's light or dark colours)
  const loadImg = src => new Promise((res, rej) => { const i = new Image(); i.onload = () => res(i); i.onerror = () => rej(new Error('photo')); i.src = src; });
  function rrect(x, a, b, w, h, r) { x.beginPath(); x.moveTo(a + r, b); x.arcTo(a + w, b, a + w, b + h, r); x.arcTo(a + w, b + h, a, b + h, r); x.arcTo(a, b + h, a, b, r); x.arcTo(a, b, a + w, b, r); x.closePath(); }
  async function png(c) {
    const W = 1080, H = 1350, P = 72, cs = getComputedStyle(document.documentElement);
    const col = (n, d) => { const v = (cs.getPropertyValue(n) || '').trim(); return /^(#|rgb|hsl)/.test(v) ? v : d; };
    const C = { bg: col('--surface', '#ffffff'), sunk: col('--sunk', '#e9edf1'), ink: col('--ink', '#0f1b27'), ink2: col('--ink-2', '#44556a'),
      muted: col('--muted', '#6d7d8f'), line: col('--line', '#dbe2e9'), page: col('--page', '#c2410c'), pit: col('--pit', '#c2410c'),
      food: col('--food1', '#2b7fb8'), star: col('--warn', '#a86400') };
    const SANS = '"Instrument Sans", system-ui, -apple-system, "Segoe UI", Roboto, sans-serif', MONO = '"JetBrains Mono", ui-monospace, Menlo, Consolas, monospace';
    const photo = c.photo ? await loadImg(c.photo).catch(() => null) : null;
    const cv = document.createElement('canvas'); cv.width = W; cv.height = H;
    const x = cv.getContext('2d');
    x.fillStyle = C.bg; x.fillRect(0, 0, W, H);
    x.fillStyle = C.page; x.fillRect(0, 0, W, 14);
    x.textBaseline = 'alphabetic';
    let yy = 104;
    x.fillStyle = C.muted; x.font = `600 24px ${SANS}`; x.fillText('COOK SUMMARY', P, yy);
    // title: up to two lines
    x.fillStyle = C.ink; x.font = `700 60px ${SANS}`;
    const words = String(c.title || 'Cook').split(/\s+/), lines = [];
    let ln = '';
    words.forEach(w => { const t = ln ? ln + ' ' + w : w; if (x.measureText(t).width > W - 2 * P && ln) { lines.push(ln); ln = w; } else ln = t; });
    if (ln) lines.push(ln);
    lines.slice(0, 2).forEach((l, i) => { let t = l; if (i === 1 && lines.length > 2) t += '…'; while (x.measureText(t).width > W - 2 * P && t.length > 4) t = t.slice(0, -2) + '…'; yy += 72; x.fillText(t, P, yy); });
    yy += 52; x.fillStyle = C.ink2; x.font = `500 30px ${SANS}`; x.fillText(day(c.ended), P, yy);
    if (c.rating) { yy += 58; x.font = `400 44px ${SANS}`; for (let i = 0; i < 5; i++) { x.fillStyle = i < c.rating ? C.star : C.line; x.fillText('★', P + i * 50, yy); } }
    yy += 34;
    if (photo) {
      const ph = 330, k = Math.max((W - 2 * P) / photo.width, ph / photo.height), sw = (W - 2 * P) / k, sh = ph / k;
      x.save(); rrect(x, P, yy, W - 2 * P, ph, 24); x.clip();
      x.drawImage(photo, (photo.width - sw) / 2, (photo.height - sh) / 2, sw, sh, P, yy, W - 2 * P, ph); x.restore();
      yy += ph + 30;
    }
    // the facts
    const facts = [['Pit', deg(c.pit, c.unit)], ['Total time', c.total_h ? hm(c.total_h) : '--'], ['Stall', c.stall_h ? hm(c.stall_h) : 'none']];
    const gap = 20, tw = (W - 2 * P - gap * (facts.length - 1)) / facts.length;
    facts.forEach(([k, v], i) => {
      const fx = P + i * (tw + gap);
      x.fillStyle = C.sunk; rrect(x, fx, yy, tw, 128, 18); x.fill();
      x.fillStyle = C.muted; x.font = `600 22px ${SANS}`; x.fillText(k.toUpperCase(), fx + 22, yy + 44);
      x.fillStyle = C.ink; x.font = `600 38px ${MONO}`;
      let t = v; while (x.measureText(t).width > tw - 40 && t.length > 3) t = t.slice(0, -1);
      x.fillText(t, fx + 22, yy + 100);
    });
    yy += 128 + 40;
    // the curve (pit and food; none recorded: said so)
    const foot = H - 72, tags = (c.tags || []).length ? 'How it was: ' + c.tags.join(', ') : '';
    const cb = foot - (tags ? 92 : 30), ct = yy + 40, ser = c.series.filter(s => s.k !== 'target' && s.pts.length);
    x.font = `600 22px ${SANS}`;
    let lx = P;
    ser.forEach(s => { const cc = s.k === 'pit' ? C.pit : C.food; x.fillStyle = cc; x.fillRect(lx, yy + 6, 28, 6); x.fillStyle = C.ink2; x.fillText(s.name, lx + 38, yy + 16); lx += 38 + x.measureText(s.name).width + 30; });
    if (ser.length && cb - ct > 120) {
      let lo = Infinity, hi = -Infinity, S = Math.max(0.25, c.total_h || 0);
      ser.forEach(s => s.pts.forEach(p => { lo = Math.min(lo, p[1]); hi = Math.max(hi, p[1]); S = Math.max(S, p[0]); }));
      const sy = (hi - lo) > 200 ? 50 : (hi - lo) > 80 ? 25 : 10; lo = Math.floor((lo - 5) / sy) * sy; hi = Math.ceil((hi + 5) / sy) * sy;
      const L = P + 64, R = W - P, B = cb - 36;
      const px = h => L + (R - L) * h / S, py = v => ct + (B - ct) * (1 - (v - lo) / (hi - lo));
      x.font = `500 20px ${MONO}`; x.textAlign = 'right';
      for (let v = lo; v <= hi; v += sy) { x.strokeStyle = C.line; x.lineWidth = 1; x.beginPath(); x.moveTo(L, py(v)); x.lineTo(R, py(v)); x.stroke(); x.fillStyle = C.muted; x.fillText(v + (c.unit || ''), L - 12, py(v) + 7); }
      x.textAlign = 'center';
      const hs = [1, 2, 3, 4, 6, 8, 12].find(k => (R - L) * k / S >= 90) || 24;
      for (let h = 0; h <= S + 1e-9; h += hs) x.fillText(h + 'h', px(h), cb - 4);
      x.textAlign = 'left'; x.lineJoin = 'round'; x.lineCap = 'round';
      ser.forEach(s => { x.strokeStyle = s.k === 'pit' ? C.pit : C.food; x.lineWidth = 5; x.beginPath(); let prev = null;
        s.pts.forEach(p => { if (prev != null && p[0] - prev <= 0.5) x.lineTo(px(p[0]), py(p[1])); else x.moveTo(px(p[0]), py(p[1])); prev = p[0]; }); x.stroke(); });
    } else {
      x.fillStyle = C.muted; x.font = `500 26px ${SANS}`; x.fillText('No temperature curve was recorded for this cook.', P, ct + 40);
    }
    if (tags) { x.fillStyle = C.ink2; x.font = `500 28px ${SANS}`; let t = tags; while (x.measureText(t).width > W - 2 * P && t.length > 4) t = t.slice(0, -2) + '…'; x.fillText(t, P, foot - 34); }
    x.strokeStyle = C.line; x.lineWidth = 2; x.beginPath(); x.moveTo(P, foot - 6); x.lineTo(W - P, foot - 6); x.stroke();
    x.fillStyle = C.page; x.beginPath(); x.arc(P + 10, foot + 30, 10, 0, 2 * Math.PI); x.fill();
    x.fillStyle = C.muted; x.font = `600 22px ${SANS}`; x.fillText('Smoker · cook journal', P + 32, foot + 38);
    return new Promise((res, rej) => cv.toBlob(b => b ? res(b) : rej(new Error('the browser couldn\'t make a PNG')), 'image/png'));
  }
  const fileName = c => 'cook-' + new Date(c.ended).toISOString().slice(0, 10) + '-' + String(c.title || 'cook').toLowerCase().replace(/[^a-z0-9]+/g, '-').replace(/^-|-$/g, '').slice(0, 40) + '.png';
  // Share the picture (the phone's share sheet, where the browser can share files), else download it.
  async function shareImage(c) {
    const blob = await png(c), name = fileName(c);
    let file = null; try { file = new File([blob], name, { type: 'image/png' }); } catch (e) { file = null; }
    if (file && navigator.canShare && navigator.share && navigator.canShare({ files: [file] })) {
      try { await navigator.share({ files: [file], title: c.title }); return 'shared'; } catch (e) { if (e && e.name === 'AbortError') return 'cancelled'; }
    }
    const a = document.createElement('a'); a.href = URL.createObjectURL(blob); a.download = name; a.rel = 'noopener';
    document.body.appendChild(a); a.click(); setTimeout(() => { URL.revokeObjectURL(a.href); a.remove(); }, 2000);
    return 'downloaded';
  }
  return { show, close, png, shareImage, at, evText, open: () => !!(el && !el.hidden), state: () => ({ pos, cmp: cmp && cmp.id, cook: cook && cook.id }) };
})();
// ==== END cook replay (shared block) ====
function drawChart() {
  put('range', [3, 6, 12, 24].map(h => `<button aria-pressed="${h === chartHours}" data-a="range" data-h="${h}">${h}h</button>`).join(''));
  const box = $('chart'); if (!box) return;
  if (!HIST || !HIST.series || !HIST.series[0] || !HIST.series[0].length) { box.innerHTML = '<div class="empty" style="padding:4px 0">The chart fills in as the controller records (one point a minute; up to 24 hours, cleared by a restart).</div>'; put('legend', ''); return; }
  const W = box.clientWidth || 600, Hh = 260, L = 40, R = 10, T = 10, B = 24, step = HIST.step_min * 60, now = Date.now() / 1000 - (HIST.age_s || 0);
  const series = HIST.series.map((pts, i) => ({ name: HIST.names[i], color: COLORS[i], dash: i === 1, pts: pts.map((v, k) => [now - (pts.length - 1 - k) * step, v]).filter(p => p[1] != null) })).filter(s => s.pts.length);
  const t0 = now - (HIST.series[0].length - 1) * step;
  // The cook's plan for each food slot (dotted), and the chart running on to where it ends (at most as far ahead as
  // it looks back).
  const plans = HIST.names.map((n, i) => ({ n, i, plan: /^Food \d/.test(n) ? parsePlan(str(E('text_sensor', n + ' plan')), TU() === '°F') : null })).filter(q => q.plan);
  const t1 = Math.min(now + chartHours * 3600, Math.max(now, ...plans.map(q => q.plan.end / 1000)));
  const all = series.flatMap(s => s.pts.map(p => p[1])).concat(plans.flatMap(q => q.plan.pts.filter(p => p[0] / 1000 >= t0 && p[0] / 1000 <= t1).map(p => p[1])));
  let lo = Math.min(...all), hi = Math.max(...all); const pad = Math.max(10, (hi - lo) * 0.08); lo = Math.floor((lo - pad) / 25) * 25; hi = Math.ceil((hi + pad) / 25) * 25;
  const x = t => L + (W - L - R) * (t - t0) / Math.max(1, t1 - t0), y = v => T + (Hh - T - B) * (1 - (v - lo) / Math.max(1, hi - lo));
  let g = '';
  for (let v = lo; v <= hi; v += Math.max(25, Math.round((hi - lo) / 5 / 25) * 25)) g += `<line x1="${L}" x2="${W - R}" y1="${y(v)}" y2="${y(v)}" stroke="var(--line)"/><text x="${L - 6}" y="${y(v) + 4}" text-anchor="end">${v}</text>`;
  // Hour labels at least ~52 px apart (a phone-width chart would otherwise run them together).
  const hstep = [1, 2, 3, 4, 6, 8, 12].find(h => (W - L - R) * h * 3600 / (t1 - t0) >= 52) || 24;
  // (The last label near the right edge is anchored at its end, so it isn't cut off.)
  for (let t = Math.ceil(t0 / 3600 / hstep) * hstep * 3600; t <= t1; t += hstep * 3600) g += `<text x="${x(t)}" y="${Hh - 6}" text-anchor="${x(t) > W - R - 22 ? 'end' : x(t) < L + 22 ? 'start' : 'middle'}">${new Date(t * 1000).toLocaleTimeString([], { hour: 'numeric' })}</text>`;
  const lines = series.map(s => `<path d="${s.pts.map((p, k) => (k ? 'L' : 'M') + x(p[0]).toFixed(1) + ',' + y(p[1]).toFixed(1)).join('')}" fill="none" stroke="${s.color}" stroke-width="${s.dash ? 1.5 : 2.2}"${s.dash ? ' stroke-dasharray="5 4"' : ''} stroke-linejoin="round"/>`).join('');
  const planLines = plans.map(q => `<path d="${q.plan.pts.filter(p => p[0] / 1000 >= t0 - 3600 && p[0] / 1000 <= t1 + 3600).map((p, k) => (k ? 'L' : 'M') + Math.max(L, Math.min(W - R, x(p[0] / 1000))).toFixed(1) + ',' + y(p[1]).toFixed(1)).join('')}" fill="none" stroke="${COLORS[q.i]}" stroke-width="2" stroke-dasharray="2 4" stroke-linecap="round" opacity=".85"/>`).join('');
  const nowLine = t1 > now ? `<line x1="${x(now)}" x2="${x(now)}" y1="${T}" y2="${Hh - B}" stroke="var(--muted)" stroke-dasharray="1 3"/><text x="${x(now) + 4}" y="${T + 10}">now</text>` : '';
  box.innerHTML = `<svg viewBox="0 0 ${W} ${Hh}" width="100%" height="${Hh}" role="img" aria-label="Temperature history${plans.length ? ' with the cook plan' : ''}" style="font:11px var(--mono, monospace);fill:var(--muted)">${g}${nowLine}${lines}${planLines}</svg>`;
  chartReadout(box, { W, H: Hh, L, R, t0, t1, near: step * 1.5, series, unit: TU(),
    when: t => new Date(t * 1000).toLocaleTimeString([], { hour: 'numeric', minute: '2-digit' }) });
  put('legend', series.map(s => `<span><i style="background:${s.color}"></i>${esc(s.name)}</span>`).join('') +
    plans.map(q => { const w = planWords(planDeviation(q.plan, S(q.n + ' temperature'), Date.now()));
      return `<span><i style="background:transparent;border-top:2px dotted ${COLORS[q.i]};height:0"></i>${esc(q.n)} plan${w ? ' · ' + esc(w) : ''}</span>`; }).join(''));
}

// The food slots for "Ready together": only those set up for the cook (a weight set, as the controller's own planner
// and reminders: every slot with a target has an estimate), with their whole-cook estimate.
// One entry per food (several probes in one food: its longest estimate), as the controller's reminders.
function serveFoods() {
  return foodGroups(FENV.slots()).filter(g => (g.first.weight || 0) > 0).map(g => {
    const ts = g.slots.map(x => S(x.label + ' estimated total cook time') ?? S(x.label + ' estimated total')).filter(v => v != null);
    return { slot: g.first.n, total: ts.length ? Math.max(...ts) : null, name: g.title };
  });
}
function renderPlan() {
  const L = LOCAL, P = L && L.plan;
  const head = '<h3><span><span class="ck-n" aria-hidden="true">3</span>When</span>' + (P && P.serve_by ? '<span class="chip ok">planned</span>' : '') + '</h3>';
  if (!P) { put('plan', head + '<p class="note">Planning needs firmware 0.2.29 or later.</p>'); return; }
  const sv = P.serve_by ? new Date(P.serve_by * 1000 - new Date(P.serve_by * 1000).getTimezoneOffset() * 60000).toISOString().slice(11, 16) : '';
  const profiles = [1, 2, 3, 4, 5, 6].map(i => T('Food ' + i + ' protein') || str(E('select', 'Food ' + i + ' protein'))).filter(Boolean);
  const like = COMMUNITY && COMMUNITY.groups ? COMMUNITY.groups.filter(g => profiles.includes(g.cut)).slice(0, 3) : [];
  // Serve together: when each food goes on (the controller sends a notification at each).
  const sp = P.serve_by && P.serve_by * 1000 > Date.now() - 3600e3 ? serveTogether(P.serve_by * 1000, P.rest_min, 0, serveFoods()) : null;
  put('plan', `${head}
    <div class="row"><span>Serve by</span><span class="entry"><input id="servein" type="time" value="${esc(sv)}" aria-label="Serve by"><span class="muted small">${P.serve_by ? esc(dayWord(P.serve_by * 1000)) : ''}</span></span></div>
    <div class="row"><span>Rest</span><span class="entry"><input id="restin" type="number" inputmode="numeric" min="0" max="360" step="5" value="${P.rest_min}" style="width:70px" aria-label="Rest minutes"><span class="muted">min</span></span></div>
    ${P.serve_by ? '<div class="btns"><button class="btn" data-a="planclear">Clear the serve time</button></div>' : ''}
    ${P.serve_by ? row('Light the grill by', P.light_by ? `${atClock(P.light_by)} <span class="muted small">(${P.light_by <= P.now ? 'now' : 'in ' + mins((P.light_by - P.now) / 60)})</span>` : '<span class="muted small">set the cut and weight (What\'s cooking) for an estimate</span>') : ''}
    ${P.est_min ? row('Cooking time', '~' + mins(P.est_min) + (P.rest_min ? ' + ' + P.rest_min + ' min rest' : '')) : ''}
    ${sp && sp.foods.length ? `<h3 style="margin-top:12px"><span>Ready together</span><span class="muted small">${sp.foods.length} food${sp.foods.length > 1 ? 's' : ''}</span></h3><div id="servetl">${serveHTML(sp, Date.now())}</div>` : ''}
    ${P.serve_by ? `<p class="note">You'll get a notification when it's time to light the grill${sp && sp.foods.length > 1 ? ' and when each food should go on' : ''}.</p>` : '<p class="note">Pick when you want to eat: the controller works out when to light the grill from its estimate and reminds you.</p>'}
    ${like.length ? `<h3 style="margin-top:12px"><span>Shared cooks like this</span><span class="muted small">Open Pitmaster · ${fmt(COMMUNITY.cooks)} cooks</span></h3>${like.map(g => `<p class="note" style="margin:4px 0">${esc(g.line)}</p>`).join('')}` : ''}`);
}

const recWords = r => [r.cut, r.weight_lb != null ? r.weight_lb + ' lb' : '', r.pit_f != null ? 'pit ' + r.pit_f + '°F' : '', r.stall_h != null ? 'stall ' + r.stall_h + ' h' : '',
  r.total_h + ' h total', r.wrapped === true ? 'wrapped' : '', r.outside_f != null ? r.outside_f + '–' + (r.outside_f + 5) + '°F outside' : '', r.season, r.rating ? r.rating + '★' : '', (r.tags || []).join(', ')].filter(Boolean).join(' · ');
let journalAll = false;
// "How was it?" is open for one cook at a time: the newest cook not yet rated to start with (null once you close it;
// opening another closes the rest).
let tasteOpen;
function tasteToggle(d) {
  const id = d.dataset.id;
  if (d.open) {
    tasteOpen = id;
    document.querySelectorAll('#journal details.jtaste[open]').forEach(x => { if (x !== d) x.open = false; });
  } else if (tasteOpen === id) tasteOpen = null;
}
function renderJournal() {
  // The newest three (older ones behind "Show older").
  const J = JOURNAL, list = J.entries || [], shown = journalAll ? list : list.slice(0, 3), u = TU();
  if (tasteOpen === undefined && list.length) { const n = list.find(e => !e.rating && !(e.tags || []).length); tasteOpen = n ? String(n.id) : null; }
  const sh = J.share || {}, pend = sh.enabled && !sh.auto ? list.find(e => e.share === 'pending' && e.record) : null;
  // One choice per cook (Contribute / Don't), shown as a pair: the pressed one is what was chosen. Sharing itself (on or
  // off, automatic) is set in one place: Setup > Cook data.
  const contrib = (id, st) => `<div class="choose" role="group" aria-label="Open Pitmaster: this cook"><button type="button" aria-pressed="${st === 'shared'}" data-a="jshare" data-id="${esc(id)}"${st === 'shared' ? ' disabled' : ''}>Contribute this cook</button><button type="button" aria-pressed="${st === 'declined'}" data-a="jdecline" data-id="${esc(id)}"${st === 'shared' || st === 'declined' ? ' disabled' : ''}>Don't contribute</button></div>`;
  const state = J.share ? `<p class="note jstate" style="margin:0 0 10px">Sharing with Open Pitmaster is ${sh.enabled ? 'on' + (sh.auto ? ' (automatic)' : '') : 'off'}: change it in Setup.
      <button type="button" class="btn" data-a="opencard" data-c="share">Open Setup</button></p>` : '';
  const ask = pend ? `<div class="sharebox"><b>Share this cook with Open Pitmaster?</b><p class="small muted" style="margin:4px 0">${esc(recWords(pend.record))}</p>
      ${contrib(pend.id, 'pending')}
      <details class="more" data-k="exact"><summary>Exactly what's sent</summary><pre class="small" style="white-space:pre-wrap;overflow-wrap:anywhere">${esc(JSON.stringify(pend.record))}</pre>
      <p class="note">No date or time, place, notes or names; a new random id.</p></details></div>` : '';
  const ent = (e, i) => {
    const w = e.weight_kg ? (isF() ? fmt(e.weight_kg * 2.2046, 1) + ' lb' : fmt(e.weight_kg, 1) + ' kg') : '';
    const chip = (c, t) => `<span class="chip ${c}">${t}</span>`;
    return `<details class="je" data-k="je-${esc(e.id)}"${i === 0 && !e.rating ? ' open' : ''}><summary class="jsum"><div class="row"><span><b>${esc(e.profile || 'Cook')}</b>${w ? ' · ' + w : ''}</span><span class="muted small">${e.ended ? dayLabel(e.ended) : ''}</span></div>
      <div class="chips">${chip('', fmt(e.total_h, 1) + ' h total')}${e.stall_h ? chip('warn', 'stall ' + fmt(e.stall_h, 1) + ' h') : ''}${e.pit_c != null ? chip('hot', 'pit ' + fmt(tF(e.pit_c)) + u) : ''}${e.ambient_c != null ? chip('', 'outside ' + fmt(tF(e.ambient_c)) + u) : ''}${e.wrapped ? chip('', 'wrapped') : ''}${e.share === 'shared' ? chip('ok', 'shared') : e.share === 'sending' ? chip('', 'sharing…') : ''}</div></summary>
      <div class="row jrow"><span class="stars">${[1, 2, 3, 4, 5].map(n => `<button class="${(e.rating || 0) >= n ? 'on' : ''}" data-a="jrate" data-id="${e.id}" data-n="${n}" aria-label="${n} star${n > 1 ? 's' : ''}">★</button>`).join('')}</span></div>
      ${sh.enabled && e.share === 'declined' && e.record ? contrib(e.id, 'declined') : ''}
      <div class="btns"><button class="btn" data-a="jreplay" data-id="${esc(e.id)}">Replay</button><button class="btn" data-a="jimg" data-id="${esc(e.id)}" aria-label="Share image: a picture of this cook" title="A picture of this cook (its chart, times and stars) to send or save">Share image</button></div>
      <details class="more jtaste" data-k="t${e.id}" data-id="${esc(e.id)}"${String(e.id) === tasteOpen ? ' open' : ''}><summary>How was it?${(e.tags || []).length ? ' · ' + esc(e.tags.join(', ')) : ''}${e.notes ? ' · ' + esc(e.notes.slice(0, 40)) + (e.notes.length > 40 ? '…' : '') : ''}</summary>
        <div class="taste">${TASTE.map((g, k) => `<span class="grp">${TASTE_GROUPS[k]}</span>` + g.map(t => `<button aria-pressed="${(e.tags || []).includes(t)}" data-a="jtag" data-id="${e.id}" data-t="${t}">${t}</button>`).join('')).join('')}</div>
        <label class="jnote"><span class="small muted">Notes: bark, tenderness, what you'd change</span><textarea id="jn-${e.id}" data-jn="${e.id}" rows="2" maxlength="99" aria-label="Notes">${esc(e.notes || '')}</textarea></label>
        <p class="note jns" id="jns-${e.id}" aria-live="polite">Saved as you type.</p></details>
      <div class="btns jdel"><button class="btn lnk${armed['del' + e.id] ? ' arm' : ''}" data-a="jdel" data-id="${e.id}">${armed['del' + e.id] ? 'Tap again to remove' : 'Remove this cook'}</button></div></details>`;
  };
  put('journal', state + ask + (list.length ? shown.map(ent).join('') + (list.length > shown.length ? `<div class="btns"><button class="btn" onclick="journalAll=true;renderJournal()">Show older (${list.length - shown.length})</button></div>` : '')
    : '<div class="empty">No cooks yet. Each finished cook is added here: rate it and tick how it was, and the controller learns from it.</div>'));
}

// ---------------------------------------------------------------- cook replay and the picture to share
// A journal entry as the shared "cook replay" block wants it. The controller keeps each cook's curves (pit and its
// food, up to 120 points) and events with the journal (GET /local/journal/<id>/curve); for a cook from before that,
// the last 24 hours it records for the chart, if the cook is still in them.
const replayCache = {};
const entryTitle = e => { const w = e.weight_kg ? (isF() ? fmt(e.weight_kg * 2.2046, 1) + ' lb' : fmt(e.weight_kg, 1) + ' kg') : '';
  return (e.profile && e.profile !== 'Auto' ? e.profile : 'Cook') + (w ? ' · ' + w : ''); };
async function replayCook(id) {
  const hit = replayCache[id]; if (hit && Date.now() - hit.t < 300e3) return hit.c;
  const e = (JOURNAL.entries || []).find(x => x.id === id); if (!e) throw new Error('that cook isn\'t in the journal any more');
  const end = e.ended || Date.now() / 1000, start = end - (e.total_h || 0) * 3600;
  const c = { id, title: entryTitle(e), ended: end * 1000, start: start * 1000, unit: TU(), pit: tF(e.pit_c), total_h: e.total_h,
    stall_h: e.stall_h, rating: e.rating, tags: e.tags || [], photo: null, series: [], events: [] };
  let r = null;
  try { r = await local('journal/' + encodeURIComponent(id) + '/curve'); } catch (err) { r = null; }  // (older firmware: none)
  if (r && ((r.pit || []).length || (r.food || []).length)) {
    const t0 = r.start || start, st = r.step_s || 60, pts = a => (a || []).map((v, i) => [(t0 - start + i * st) / 3600, v]).filter(p => p[1] != null && p[0] >= 0);
    if (r.unit) c.unit = r.unit;
    [['pit', 'Pit'], ['food', r.slot ? 'Food ' + r.slot : 'Food']].forEach(([k, n]) => { const q = pts(r[k]); if (q.length) c.series.push({ k, name: n, pts: q }); });
    c.events = (r.events || []).map(v => Object.assign({}, v, { h: (v.t - start) / 3600 })).filter(v => v.h >= 0).sort((a, b) => a.h - b.h);
  } else if (e.ended) {
    const h = await local('history?hours=24').catch(() => null);
    if (h && h.series && h.series.length) {
      const step = (h.step_min || 1) * 60, now = Date.now() / 1000 - (h.age_s || 0);
      const S = h.series.map(a => a.map((v, k) => [now - (a.length - 1 - k) * step, v]).filter(p => p[1] != null && p[0] >= start && p[0] <= end + 300).map(p => [(p[0] - start) / 3600, p[1]]));
      if (S[0] && S[0].length) c.series.push({ k: 'pit', name: 'Pit', pts: S[0] });
      if (S[1] && S[1].length) c.series.push({ k: 'target', name: 'Pit target', pts: S[1] });
      let best = -1; for (let i = 2; i < S.length; i++) if (S[i].length && (best < 0 || S[i].length > S[best].length)) best = i;
      if (best >= 0) c.series.push({ k: 'food', name: h.names[best] || 'Food', pts: S[best] });
    }
  }
  replayCache[id] = { t: Date.now(), c };
  return c;
}
// Cooks to compare with: the same cut first, newest first.
function replayOthers(id) {
  const all = JOURNAL.entries || [], me = all.find(x => x.id === id) || {};
  return all.filter(x => x.id !== id).sort((a, b) => ((b.profile === me.profile) - (a.profile === me.profile)) || ((b.ended || 0) - (a.ended || 0)))
    .map(x => ({ id: x.id, label: entryTitle(x) + (x.ended ? ' · ' + dayLabel(x.ended) : '') + (x.rating ? ' · ' + '★'.repeat(x.rating) : '') }));
}

function renderShare() {
  const sh = JOURNAL.share || {}, L = LOCAL, shared = (JOURNAL.entries || []).filter(e => e.share === 'shared').length;
  if (!L) { put('share', ''); return; }
  const tg = (k, on, label, note) => `<div class="row"><span>${label}${note ? `<br><span class="muted small">${note}</span>` : ''}</span><button class="tg${on ? ' on' : ''}" data-a="sharecfg" data-k="${k}" data-v="${on ? 0 : 1}" role="switch" aria-checked="${on}" aria-label="${esc(label)}"></button></div>`;
  put('share', `<h3><span>Open Pitmaster</span><span class="muted small">anonymous · off unless you turn it on</span></h3>
    <p class="note" style="margin-top:0">Add finished cooks to an open, anonymous dataset that improves everyone's predictions. Only rounded numbers
      and how it turned out: never dates, place, notes or names. If you share from Home Assistant's Smoker page, leave this off (or you'd share each cook twice).</p>
    ${L.authed ? tg('enabled', sh.enabled, 'Share my cooks') + (sh.enabled ? tg('auto', sh.auto, 'Share automatically', 'Once rated (or 12 h after the cook); only cooks from now on') : '')
      : '<p class="note">Unlock this page to turn sharing on or off. <button class="btn" data-a="unlock">Unlock</button></p>'}
    ${row('Shared from here', fmt(shared))}${COMMUNITY ? row('Open Pitmaster', fmt(COMMUNITY.cooks) + ' shared cooks') : ''}
    <div class="btns"><button class="btn" data-a="sharedl">Download my cooks (anonymised)</button>${shared && L.authed ? `<button class="btn${armed.wd ? ' arm' : ''}" data-a="sharewithdraw">${armed.wd ? 'Tap again to remove them' : 'Remove my shared cooks'}</button>` : ''}</div>`);
}

function renderSetup(u) {
  // Setup's line about Home Assistant links to its Smoker dashboard, at the address the dashboard itself left here
  // (the grill photo's, on the home network: never an outside site).
  { const ph = (LOCAL && LOCAL.photo) || (str(E('text', 'Grill photo URL')).replace(/^\*+$/, ''));
    let ha = '';
    if (ph && photoOk(ph)) { try { const x = new URL(ph, location.href); if (x.origin !== location.origin) ha = x.origin + '/smoker-dashboard'; } catch (e) { /* no link */ } }
    put('hapage', ha ? ` <a href="${esc(ha)}" target="_blank" rel="noopener">Open the Smoker dashboard</a>` : ''); }
  const wifi = T('Grill Wi-Fi'), ip = E('text', 'Grill IP address');
  if (COMP()) {
    // The Smoker Companion: no grill link of its own (no Bluetooth, no grill IP address); the controller's page has those.
    const via = PEER.paired_name || 'the garage controller', conn = on(E('binary_sensor', 'Grill connected'));
    put('conn', `<h3><span>Grill link</span><span class="chip ${conn ? 'ok' : 'bad'}">${conn ? 'through ' + esc(via) : 'no readings'}</span></h3>
    ${T('Grill link status') ? `<p class="linkstatus">${esc(T('Grill link status'))}</p>` : ''}
    <p class="note">This Smoker Companion works through ${esc(via)}: it reads and controls the grill only through it, never by itself (the grill takes one Bluetooth connection at a time). The grill's Bluetooth, Wi-Fi and IP address are set on ${esc(via)}'s page. For one that connects to the grill itself, install the Smoker Box firmware.</p>
    ${tog('Alerts enabled', 'Alerts')}`);
  } else {
  put('conn', `<h3><span>Grill link</span><span class="chip ${on(E('binary_sensor', 'Grill connected')) ? 'ok' : 'bad'}">${on(E('binary_sensor', 'Grill connected')) ? (bothLinks() ? 'Wi-Fi + Bluetooth' : esc({ wifi: 'Wi-Fi', bluetooth: 'Bluetooth' }[T('Grill link')] || 'connected')) : 'not connected'}</span></h3>
    ${T('Grill link status') ? `<p class="linkstatus">${esc(T('Grill link status'))}</p>` : ''}
    ${(() => { const w = d => d >= -60 ? 'strong' : d >= -72 ? 'good' : d >= -82 ? 'weak' : 'very weak';
      const b = S('Grill Bluetooth signal'), g = S('Grill Wi-Fi signal');
      return (E('sensor', 'Grill Bluetooth signal') ? row('Bluetooth signal', b != null ? fmt(b) + ' dBm · ' + w(b) : 'no signal') : '') +
        (E('sensor', 'Grill Wi-Fi signal') ? row('Grill\'s Wi-Fi signal', (g != null ? fmt(g) + ' dBm · ' + w(g) : 'not reported') +
          (E('button', 'Grill Wi-Fi: join saved network') ? ' <button class="btn" data-a="press" data-n="Grill Wi-Fi: join saved network">Check</button>' : '')) : ''); })()}
    ${tog(BLE(), 'Control over Bluetooth', 'Sends pit and food targets over Bluetooth when the grill isn\'t on Wi-Fi.')}
    ${tog('Bridge enabled', 'Bridge enabled', 'Turn off while you use the Char-Griller app: the grill takes one connection.')}
    ${tog('Alerts enabled', 'Alerts')}
    ${ip ? `<div class="row"><span>Grill IP address</span><span class="entry"><input id="ipin" type="text" inputmode="decimal" autocomplete="off" value="${esc(str(ip))}" placeholder="automatic" style="width:140px" aria-label="Grill IP address"><button class="btn" data-a="ip">Save</button></span></div>` : ''}
    ${E('text_sensor', 'Grill Wi-Fi') ? row('Grill\'s Wi-Fi', esc(wifi && wifi !== 'unknown' ? wifi : 'not reported yet')) : ''}
    ${wifiSetup()}`);
  }
  const h5 = E('binary_sensor', 'H5198 connected'), rssi = S('H5198 signal');
  // (Which probe each food reads is set in Plan › Foods, "Edit" on its Food card: one place for it, not here as well.)
  const perFood = [1, 2, 3, 4, 5, 6].some(i => E('select', 'Food ' + i + ' probe'));
  put('sources', `<h3>Thermometers</h3>
    <p class="note" style="margin-top:0">${perFood ? 'Which probe each food reads: "Edit food" on its Food card, or in Plan › Foods<span class="sbasic">, under Advanced</span>.' : 'This controller has fixed probes.'}</p>
    ${perFood ? '<div class="btns adv"><button type="button" class="btn" data-a="tofood">Go to Foods</button></div>' : ''}
    ${COMP() ? '<p class="note">An H5198 thermometer is read by the garage controller; the Smoker Companion shows its probes from there.</p>' : ''}
    ${h5 ? row('H5198 thermometer', on(h5) ? 'receiving' + (rssi != null ? ' · ' + fmt(rssi) + ' dBm' : '') : 'not heard') + `<p class="note">${EXP('Direct H5198 readings follow Home Assistant\'s Govee decoder but haven\'t been checked against its display on a real cook yet.')} "Home Assistant" sources need Home Assistant running; the rest work without it.</p>` : ''}`);
  const ver = T('Firmware version'), rel = T('Release'), sig = S('Wi-Fi signal'), up = S('Uptime');
  const dur = s => { const m = Math.floor(s / 60), h = Math.floor(m / 60), d = Math.floor(h / 24);
    return d ? `${d} d ${h % 24} h` : h ? `${h} h ${String(m % 60).padStart(2, '0')} min` : `${m} min`; };
  put('dev', `<h3>${COMP() ? 'This Smoker Companion' : 'This controller'}</h3>${rel ? row('Release', esc(rel)) : ''}${ver ? row('Built with', 'ESPHome ' + esc(String(ver).split(' ')[0])) : ''}${sig != null ? row('Its Wi-Fi <span class="muted small">(to your router, not the grill)</span>', fmt(sig) + ' dBm') : ''}${up != null ? row('Running for', dur(up)) : ''}${T('Last restart reason') ? row('Last restart', esc(T('Last restart reason'))) : ''}${T('Wi-Fi drops') ? row('Wi-Fi drops', esc(T('Wi-Fi drops'))) : ''}
    ${row('Cooks learned', fmt(S('Cooks learned')))}
    ${fwRow()}
    ${tog('Automatic updates', 'Automatic updates', 'Installs a new release only while the grill is off and no cook or program is running (idle for an hour).')}
    ${statusLightRows()}
    ${tog('Resume after a power cut', 'Resume after a power cut', 'After a cut during a cook (up to an hour): turns the grill back on if it was on, sends the targets again and resumes the program, then tells you.')}
    ${tog('Local only (no internet)', 'Local only (no internet)', 'No internet connections at all: no weather, AI, sharing, phone notifications (ntfy, Pushover, Telegram) or update checks. Alerts then reach you only through Home Assistant.')}
    ${T('Connectivity') ? row('Connectivity', esc(T('Connectivity'))) : ''}
    ${tog('Log raw grill data', 'Log raw grill data', 'For support: every byte from the grill goes to the controller\'s log (USB, or the ESPHome dashboard).')}
    ${E('button', 'Restart') ? `<div class="row"><span>Restart the controller<br><span class="muted small">Settings and learned cooks are kept; back in about 20 s.</span></span>
      <button class="btn${armed['Restart'] ? ' arm' : ''}" data-a="press" data-n="Restart" data-confirm="1">${armed['Restart'] ? 'Tap again to restart' : 'Restart'}</button></div>` : ''}`);
  const rs = resetRow(); put('reset', rs ? '<h3>Erase this controller</h3>' + rs : '');
  renderPhotoSetup();
  loadPeer();
  // Basic's Setup: Connection and this (the rest is under Advanced). A locked page can still be unlocked here.
  const rp = tog('Resume after a power cut', 'Resume after a power cut', 'After a cut during a cook (up to an hour): turns the grill back on if it was on, sends the targets again and resumes the program, then tells you.');
  const lk = LOCAL && LOCAL.pin && !LOCAL.authed;
  const more = `<h3>More settings</h3><div class="row"><span>Notifications, weather, the AI, the grill photo, the second unit and maintenance are under Advanced.</span><button class="btn" data-a="advmode">Switch to Advanced</button></div>`;
  put('setbasic', `${rp ? '<h3>Power cut</h3>' + rp : ''}${lk ? `<h3><span>This page's PIN</span><span class="chip bad">locked</span></h3>
    <div class="row"><span>Enter the PIN to change anything from this browser.</span><button class="btn pri" data-a="unlock">Unlock</button></div>` : ''}${more}`);
  put('foot', `<span>${esc(cfg.title || 'Smoker')}${T('Release') ? ' ' + esc(T('Release')) : ''} · served by the controller, works without Home Assistant</span><span>${Object.keys(ents).length} entities</span>`);
}

function renderPhotoSetup() {
  const L = LOCAL, locked = L && L.pin && !L.authed;
  const from = L && L.own_photo ? (L.own_photo_ha ? 'Copied from the Smoker dashboard in Home Assistant.' : 'Uploaded on this page.') : '';
  put('gphotoset', `${OWN.url ? `<img src="${esc(OWN.url)}" alt="Your grill" class="gphoto-prev">` : `<p class="note" style="margin-top:0">${locked ? 'Unlock this page to see the photo here.' : 'No photo yet: the page shows a drawing of the grill.'}</p>`}
    <p class="note">${from ? from + ' ' : ''}Kept on this controller, so it shows here with or without Home Assistant${PEER && PEER.paired ? ', and on the paired unit' : ''}. A straight front-on photo works best: the readings are pinned where the parts are on a Gravity 980. An upload on the Smoker dashboard in Home Assistant replaces it.</p>
    ${L && L.own_photo_unsaved ? '<p class="note bad">Not enough room left in the controller\'s memory to keep it after a restart.</p>' : ''}
    ${locked ? '<p class="note">Unlock this page to change the photo. <button class="btn" data-a="unlock">Unlock</button></p>'
      : `<div class="btns"><button type="button" class="btn pri" data-a="gphoto">${OWN.url ? 'Replace photo' : 'Upload a photo'}</button>${OWN.url ? `<button type="button" class="btn${armed.gphoto ? ' arm' : ''}" data-a="gphotodel">${armed.gphoto ? 'Tap again to remove' : 'Remove'}</button>` : ''}</div>`}`);
}

// A second unit (docs/two-units.md): a one-box (the controller with a screen) or a second controller on the same
// network. They find each other; Pair on one shows a six-digit code on both, and Allow on the other (same code)
// pairs them. Firmware with
// /local/peer only: the card stays hidden on older firmware and on Home Assistant's copy of the page.
let PEER = null, peerAt = 0, forgetArm = 0;
// The Smoker Companion: it reads and controls the grill only through the paired controller.
const COMP = () => !!(PEER && PEER.companion);
async function loadPeer(force) {
  if (!force && Date.now() - peerAt < 3000) return;
  peerAt = Date.now();
  const was = COMP();
  try { PEER = await local('peer'); } catch (e) { PEER = null; }
  renderPeer();
  if (COMP() !== was) renderSetup();
}
async function peerPost(body) {
  try { PEER = await local('peer', body); renderPeer(); setTimeout(() => loadPeer(true), 1500); setTimeout(() => loadPeer(true), 5000); return true; }
  catch (e) { if (/PIN/.test(e.message) && !/other/.test(e.message)) needPin(); else toast(e.message); return false; }
}
// The other unit's address, for networks where the units can't find each other by themselves (mDNS blocked).
function peerAddrRow(P) {
  const other = P.companion ? 'the garage controller' : 'the other unit';
  const last = P.paired && P.last_address ? ' Last seen at ' + esc(P.last_address) + '; it looks there too.' : '';
  return `<div class="row"><span>Other unit's address<br><span class="muted small">If ${other} doesn't show up by itself, type its IP address (on its screen, its page or your router's device list).${last}</span></span>
      <span class="entry"><input id="peeraddr" type="text" inputmode="decimal" enterkeyhint="go" autocomplete="off" maxlength="15" placeholder="192.168.1.20" value="${esc(P.address || '')}" aria-label="Other unit's address" style="width:9.5em"><button class="btn" data-a="peerlook">Look</button></span></div>`;
}
function renderPeer() {
  const box = $('pair'); if (!box) return;
  box.hidden = !PEER;
  if (!PEER) return;
  const P = PEER, locked = LOCAL && LOCAL.pin && !LOCAL.authed;
  const chip = P.paired ? (P.online ? '<span class="chip ok">connected</span>' : '<span class="chip bad">not reachable</span>') : '<span class="chip">not paired</span>';
  let body = `<p class="note" style="margin-top:0">${esc(P.status || '')}</p>`;
  for (const r of P.requests || []) body += `<div class="row"><span><b>${esc(r.name)}</b> asks to pair · code <b style="font-family:ui-monospace,monospace;letter-spacing:.08em">${esc(r.code)}</b>
      <br><span class="muted small">Allow only if ${esc(r.name)} shows the same code.${r.replaces ? ' Allowing it replaces this unit\'s pairing with ' + esc(P.paired_name) + '.' : ''}</span></span>
      <span class="entry"><button class="btn pri" data-a="pairallow" data-id="${esc(r.id)}" data-req="${esc(String(r.req))}" data-n="${esc(r.name)}">Allow</button><button class="btn" data-a="pairrefuse" data-id="${esc(r.id)}" data-req="${esc(String(r.req))}">Refuse</button></span></div>`;
  if (P.asking) body += `<div class="row"><span>Code <b style="font-family:ui-monospace,monospace;letter-spacing:.08em">${esc(P.asking.code)}</b><br><span class="muted small">Check ${esc(P.asking.name)} shows the same code, then tap Allow on its page.</span></span></div>`;
  if (!P.paired) {
    const found = P.found || [];
    const asked = new Set((P.requests || []).map(r => r.id));
    body += found.length ? found.filter(f => !asked.has(f.id)).map(f => `<div class="row"><span>${esc(f.name)}${f.paired_elsewhere ? '<br><span class="muted small">Paired with another unit: allowing this replaces that pairing there.</span>' : ''}</span>
        <button class="btn pri" data-a="pairto" data-id="${esc(f.id)}" data-n="${esc(f.name)}"${P.asking ? ' disabled' : ''}>Pair</button></div>`).join('')
      : (P.companion ? '<p class="note">No garage controller found on this network yet. Turn it on; it shows here within a minute.</p>'
        : '<p class="note">No other unit found on this network yet. Turn the other one on (the garage controller, or a one-box); it shows here within a minute.</p>');
    if (P.result) body += `<p class="note">${esc(P.result)}</p>`;
    body += P.companion ? '<p class="note">The Smoker Companion works through the garage controller: pair it, and it takes the controller\'s cook, settings and time zone and reads and controls the grill through it. Without a pairing it has no grill readings.</p>'
      : '<p class="note">This unit takes the other one\'s cook and settings when it pairs. After that they stay the same: either one carries on by itself when the other is away.</p>';
  } else {
    const on = forgetArm && Date.now() - forgetArm < 10000;
    body += `<div class="row"><span>Forget ${esc(P.paired_name)}<br><span class="muted small">${P.companion ? 'Both forget it; the Smoker Companion then has no grill readings until it pairs again.' : 'Both units forget it; each then runs on its own.'}</span></span>
      <button class="btn${on ? ' arm' : ''}" data-a="forgetpair">${on ? 'Tap again to forget' : 'Forget'}</button></div>`;
  }
  if (!P.paired || !P.online) body += peerAddrRow(P);
  if (locked) body += '<p class="note">Needs the PIN.</p>';
  put('pair', `<h3><span>Second unit${P.name ? ' <span class="muted small">(this one: ' + esc(P.name) + ')</span>' : ''}</span>${chip}</h3>${body}`);
}

// Factory reset (before selling or giving the controller away): erases everything it stores. Never one tap: the first
// arms it (the controller waits 10 s for a second), like the grill's power button. Firmware with /local only.
let resetArm = 0;
function resetRow() {
  const L = LOCAL; if (!L) return '';
  const on = resetArm && Date.now() - resetArm < 10000, locked = L.pin && !L.authed;
  return `<div class="row" id="freset"><span>Factory reset<br><span class="muted small">Before you sell or give it away.</span></span>
      <button class="btn${on ? ' arm' : ''}" data-a="freset">${on ? 'Tap again to erase everything' : 'Factory reset'}</button></div>
    <p class="note warn-text">Erases everything stored on the controller: its Wi-Fi, the Home Assistant key, this page's PIN, notification and
      AI keys, settings, the journal and learned cooks. It restarts with its setup hotspot; remove it from Home Assistant too.${locked ? ' Needs the PIN.' : ''}</p>`;
}

// The Firmware update entity (ESPHome's update, from this project's releases): what's available, and Install.
const GOOSE_HEAD = `<svg class="goosehead" viewBox="96 0 446 420" aria-hidden="true">${GOOSE}</svg>`;  // peeks over the update row's line
function fwRow() {
  const e = E('update', 'Firmware'); if (!e) return '';
  const st = String(e.state || ''), latest = str(e) || e.latest_version || '', curv = e.current_version || '';
  const gr = r => `<div class="row fwrow">${GOOSE_HEAD}<span>Firmware</span><span class="r">${r}</span></div>`;
  if (st === 'INSTALLING') return gr('installing… <span class="muted small">(the controller restarts by itself)</span>');
  if (st !== 'UPDATE AVAILABLE') return gr(st === 'NO UPDATE' ? 'up to date' + (curv ? ' (' + esc(curv) + ')' : '') : 'not checked yet');
  const L = LOCAL, locked = L && L.pin && !L.authed;
  return `<div class="row fwrow">${GOOSE_HEAD}<span>Update available: ${esc(latest)}${curv ? ` <span class="muted small">(now ${esc(curv)})</span>` : ''}<br><span class="muted small">From this project's GitHub release; the controller restarts to finish.${locked ? ' Needs the PIN.' : ''}</span></span>
      <button class="btn${armed.fw ? ' arm' : ' pri'}" data-a="fwinstall">${armed.fw ? 'Tap again to install' : 'Install'}</button></div>`;
}

// The bridge's onboard RGB LED as a status light (firmware/status-light.yaml, docs/status-light.md): only the bridge
// firmware has these entities, so the rows show only there.
function statusLightRows() {
  const sw = E('switch', 'Status light'); if (!sw) return '';
  const lit = on(sw), night = on(E('switch', 'Status light off at night')), shows = T('Status light shows');
  const box = (id, n, lo, hi, st, w) => { const e = E('number', n); return e ? `<input id="${id}" type="number" inputmode="numeric" data-c="number" data-n="${esc(n)}" min="${lo}" max="${hi}" step="${st}" value="${num(e) != null ? fmt(num(e)) : ''}" style="width:${w}px" aria-label="${esc(n)}">` : ''; };
  const b = box('slbright', 'Status light brightness', 5, 100, 5, 72), from = box('slfrom', 'Status light night from', 0, 23, 1, 60), until = box('sluntil', 'Status light night until', 0, 23, 1, 60);
  return `${tog('Status light', 'Status light', 'The board\'s RGB light: red flashing = an alarm, purple = a pairing to allow or an update installing, amber = no Wi-Fi, blue = the grill not connected, green = all fine.')}
    ${lit && shows ? row('Showing now', esc(shows)) : ''}
    ${lit && b ? `<div class="row"><span>Brightness</span><span class="entry">${b}<span>%</span></span></div>` : ''}
    ${lit ? tog('Status light off at night', 'Off at night', 'Alarms still show.') : ''}
    ${lit && night && from && until ? `<div class="row"><span>Night<br><span class="muted small">Hours in the controller\'s time zone</span></span><span class="entry">from ${from} until ${until}</span></div>` : ''}
    ${lit && E('select', 'Status light pin') ? `<div class="row"><span>Light on<br><span class="muted small">GPIO48 on most boards, GPIO38 on v1.1 boards: pick the other if the light stays dark.</span></span>${sel('select', 'Status light pin')}</div>` : ''}`;
}

// ---------------------------------------------------------------- first run (no Home Assistant)
// A "Get started" checklist for a controller used on its own: the PIN, the grill, notifications to the phone, the time
// zone and weather, and (optionally) the AI. Hidden with Home Assistant connected, once everything is done, or when
// dismissed in this browser. Each item opens the Setup card that does it; ntfy can be set up here in one tap.
let newTopic = '';
const WIZ_KEY = 'smoker-start-hidden';
function wizHidden() { try { return localStorage.getItem(WIZ_KEY) === '1'; } catch (e) { return false; } }
function openCard(id) {
  SECT.openSetup();
  const c = $(id), g = c && c.closest('details'); if (g) g.open = true;
  if (c && c.closest('.adv') && SECT.basic()) SECT.mode(false);  // (Basic's Setup shows only Connection and power cuts)
  if (c) setTimeout(() => c.scrollIntoView({ behavior: 'smooth', block: 'center' }), 50);
}
function renderStart() {
  const L = LOCAL, box = $('s-start'); if (!box) return;
  const grill = on(E('binary_sensor', 'Grill connected'));
  const items = L ? [
    ['pin', 'Protect this page with a PIN (optional)', !!L.pin, 'Anyone on your Wi-Fi can open this page; a PIN stops them changing anything.', 'lock'],
    ['grill', 'Find the grill', grill, grill ? '' : 'Turn the grill on: the controller finds it over Bluetooth by itself. On Wi-Fi? Enter its IP address under Grill link.', 'conn'],
    ['notify', 'Alerts on your phone', !!(L.set && (L.set.ntfy || L.set.pushover || L.set.telegram)), 'Fire out, too hot, food done: straight to your phone with ntfy (free), Pushover or Telegram.', 'notif'],
    ['time', 'Your time zone and weather', !!((L.tz || L.tz_peer) && L.location), 'Clock times in your zone, and the weather for finish-time estimates.', 'place'],
    ['ai', 'AI pitmaster (optional)', !!(L.set && L.set.ai), 'Advice during a cook, Plan with AI and label reading, with your own Gemini, Claude or OpenAI key.', 'aisetup'],
  ] : [];
  const need = items.filter(i => i[0] !== 'ai' && i[0] !== 'pin'), done = need.filter(i => i[2]).length;
  // ?start shows it anyway (with Home Assistant too, or after "Hide this").
  box.hidden = !L || (!Q.has('start') && (L.ha || wizHidden() || (done === need.length && !newTopic)));  // a new ntfy topic stays on screen
  if (box.hidden) return;
  const ntfy = L.authed && !L.set.ntfy
    ? `<div class="btns"><button class="btn pri" data-a="quickntfy">Set up ntfy in one tap</button></div>`
    : '';
  put('start', `<h3><span>Get started</span><span class="chip">${done} of ${need.length} done</span></h3>
    <p class="note" style="margin-top:0">No Home Assistant? Everything works from this page. A few things to set up first:</p>
    ${items.map(([k, t, ok, why, card]) => `<div class="row start-item${ok ? ' done' : ''}"><span><b>${ok ? '✓ ' : ''}${esc(t)}</b>${ok ? '' : `<br><span class="muted small">${esc(why)}</span>`}
      ${k === 'notify' && !ok ? ntfy : ''}${k === 'notify' && newTopic ? `<br><span class="small">Your topic: <code>${esc(newTopic)}</code>. Install the ntfy app, tap +, and subscribe to it.</span>` : ''}</span>
      ${ok ? '' : `<button class="btn" data-a="opencard" data-c="${card}">${k === 'pin' ? 'Set it' : 'Set up'}</button>`}</div>`).join('')}
    <div class="btns"><button class="btn" data-a="hidestart">Hide this</button></div>`);
}

// ---------------------------------------------------------------- the AI on the controller (stage 3)
let AI = null, aiPoll = 0, aiPlanSeen;  // (the AI plan last seen: undefined until the AI is first read)
const AI_PROVIDERS = [['', 'Off'], ['gemini', 'Google Gemini'], ['claude', 'Anthropic Claude'], ['openai', 'OpenAI']];
const AI_KEYS = { gemini: 'aistudio.google.com → Get API key', claude: 'console.anthropic.com → API keys', openai: 'platform.openai.com → API keys' };
async function loadAI() {
  try { AI = await local('ai'); } catch (e) { AI = null; }
  renderAI();
  clearTimeout(aiPoll);
  if (AI && Object.values(AI.busy || {}).some(Boolean)) aiPoll = setTimeout(loadAI, 3000);  // an answer is on its way
}
async function aiPost(path, body) {
  try { AI = await local(path, body); renderAI(); clearTimeout(aiPoll); aiPoll = setTimeout(loadAI, 2500); return true; }
  catch (e) { if (/PIN/.test(e.message)) needPin(); else toast(e.message); return false; }
}
const aiWhen = t => t ? `<span class="muted small">${atClock(t)}</span>` : '';
const aiRecs = list => (Array.isArray(list) ? list : []).map(r => `<div class="row"><span><b>${esc(r.title || '')}</b>${r.detail ? `<br><span class="muted small">${esc(r.detail)}</span>` : ''}</span><span class="r small">${esc(r.when || '')}</span></div>`).join('');
// A photo shrunk in the browser (about 1 MP JPEG) so it fits the controller's memory.
async function aiPhoto(file) {
  if (!file) return;
  try {
    const bmp = await createImageBitmap(file), k = Math.min(1, 1024 / Math.max(bmp.width, bmp.height));
    const c = doc.createElement('canvas'); c.width = Math.round(bmp.width * k); c.height = Math.round(bmp.height * k);
    c.getContext('2d').drawImage(bmp, 0, 0, c.width, c.height);
    let q = 0.8, url = c.toDataURL('image/jpeg', q);
    while (url.length > 360000 && q > 0.35) { q -= 0.15; url = c.toDataURL('image/jpeg', q); }
    await aiPost('ai/label', { image: url.slice(url.indexOf(',') + 1) });
  } catch (e) { toast('Couldn\'t read that photo'); }
}
function renderAI() {
  const L = LOCAL, A = AI, sect = $('s-ai'), nav = $('ainav');
  const ready = !!(A && L && A.provider && A.key);
  // The AI section is there whenever the firmware has the AI; until a provider and key are set, it says how.
  if (sect) sect.hidden = !A;
  if (nav) nav.hidden = !A;
  // Until a provider and key are set the AI section stays out of the page and the bar: Setup › AI is where it's set
  // up (Plan's "Plan with AI" says so too).
  SECT.away('ai', !ready);
  if (A) SECT.want('ai', false, '');
  if (A && !ready) {
    put('aisub', '');
    put('aiadv', `<h3>Not set up yet</h3><p class="note" style="margin-top:0">Set up the AI with your own key (Gemini, Claude or OpenAI): advice during a cook, Plan with AI and label reading.</p>
      <div class="btns"><button type="button" class="btn pri" data-a="opencard" data-c="aisetup">Set up the AI</button></div>`);
  }
  if (!ready) {
    put('aiplan', !A ? '<p class="note" style="margin-top:0">Plan with AI needs firmware 0.2.31 or later. Or build the cook yourself.</p>'
      : `<p class="note" style="margin-top:0">Plan with AI needs the AI (your own key). Or build the cook yourself.</p>
      <div class="btns"><button type="button" class="btn pri" data-a="opencard" data-c="aisetup">Set up the AI</button></div>`);
    put('ailabel', '');
    renderFoods();
  }
  if (!A || !L) { put('aisetup', L ? '<h3>AI pitmaster</h3><p class="note">The AI on the controller needs firmware 0.2.31 or later.</p>' : ''); return; }
  const busy = A.busy || {}, au = L.authed;
  const lockNote = what => `<p class="note">Unlock this page to ${what}. <button class="btn" data-a="unlock">Unlock</button></p>`;
  put('aisetup', `<h3><span>AI pitmaster</span>${ready ? '<span class="chip ok">on</span>' : '<span class="chip">off</span>'}</h3>
    <p class="note" style="margin-top:0">Advice during a cook, Plan with AI and reading package labels, with your own key: the provider charges per question
      (pennies a cook). The controller sends the cook's numbers and your journal notes; never your area, Wi-Fi or other keys.</p>
    ${au ? `<div class="row"><span>Provider</span><select data-c="aiprov" aria-label="AI provider">${AI_PROVIDERS.map(([v, t]) => `<option value="${v}"${A.provider === v ? ' selected' : ''}>${esc(t)}</option>`).join('')}</select></div>
      ${A.provider ? `<div class="row"><span>API key<br><span class="muted small">${esc(AI_KEYS[A.provider] || '')}</span></span><span class="entry"><input id="sec-ai_key" type="password" autocomplete="off" placeholder="${A.key ? 'set · type to replace' : 'paste the key'}" aria-label="AI API key" style="width:160px"><button class="btn" data-a="secret" data-k="ai_key">Save</button></span></div>
      <div class="row"><span>Model<br><span class="muted small">default ${esc(A.default_model)}</span></span><span class="entry"><input id="aimodel" type="text" autocomplete="off" spellcheck="false" maxlength="47" value="${esc(A.model === A.default_model ? '' : A.model)}" placeholder="${esc(A.default_model)}" style="width:160px" aria-label="AI model"><button class="btn" data-a="aimodel">Save</button></span></div>
      ${A.key ? `<div class="btns"><button class="btn" data-a="aitest"${busy.test ? ' disabled' : ''}>${busy.test ? 'Checking…' : 'Test the key'}</button><button class="btn" data-a="secret" data-k="ai_key" data-clear="1">Remove the key</button></div>` : ''}
      ${A.test ? `<p class="note">${esc(A.test)}</p>` : ''}
      ${A.key && A.calls_today != null ? `<p class="note">${fmt(A.calls_today)} of ${fmt(A.daily_limit)} questions today (a daily limit, so a fault can't run up a bill). It only asks on its own during a cook.</p>` : ''}` : ''}` : lockNote('set up the AI')}`);
  if (!ready) return;
  put('aisub', busy.advise || busy.plan || busy.label ? 'thinking…' : esc((AI_PROVIDERS.find(p => p[0] === A.provider) || [])[1] || ''));
  const adv = A.advice, err = A.error && !busy.advise && !busy.plan && !busy.label ? `<p class="err" role="alert">${esc(A.error)}</p>` : '';
  put('aiadv', `<h3><span>Second opinion</span>${adv ? aiWhen(adv.at) : ''}</h3>
    ${adv ? `<p style="margin:0 0 6px">${esc(adv.summary || '')}</p>${adv.suggestion ? `<p class="note" style="margin:0 0 6px"><b>Next:</b> ${esc(adv.suggestion)}</p>` : ''}
      ${typeof adv.finish_estimate_min === 'number' ? row('AI\'s finish estimate', '~' + mins(adv.finish_estimate_min)) : ''}${aiRecs(adv.recommendations)}`
    : '<p class="note" style="margin-top:0">Ask during a cook: it reads the pit, the probes, the weather, this grill\'s past cooks and your journal.</p>'}
    ${A.private ? `<p class="note">${esc(A.private)}</p>` : ''}
    ${err}
    ${A.cook_on === false ? '<p class="note">The AI only works on a cook: it waits until one is underway, or planned (Serve by, under Plan a cook), so it never spends your credits on an idle grill.</p>' : ''}
    <div class="btns"><button class="btn pri" data-a="aiadvise"${busy.advise || A.cook_on === false ? ' disabled' : ''}>${busy.advise ? 'Thinking…' : 'Ask now'}</button></div>
    ${au ? `<div class="row"><span>Every ${fmt(A.interval)} min during a cook<br><span class="muted small">one question each time, on your key</span></span><button class="tg${A.auto ? ' on' : ''}" data-a="aiauto" data-v="${A.auto ? 0 : 1}" role="switch" aria-checked="${!!A.auto}" aria-label="Ask the AI every ${fmt(A.interval)} minutes during a cook"></button></div>` : ''}`);
  const pl = A.plan;
  // A new plan this browser asked for: its stages open in the step editor (not loaded yet). One asked elsewhere (another
  // browser, perhaps one without the PIN) waits behind "Edit the stages".
  if (pl && pl.at && pl.program && aiPlanSeen !== undefined && pl.at !== aiPlanSeen) {
    const mine = aiAskedPlan != null && pl.at !== aiAskedPlan;
    aiAskedPlan = null;
    // (Unsent edits in the editor aren't overwritten: the plan waits behind "Edit the stages".)
    if (!mine) toast(A.plan_locked ? 'A new AI plan was asked for from a page without the PIN: "Edit the stages" opens it' : 'A new plan from the AI is ready: "Edit the stages" opens it');
    else if (progEd.state.touched) toast('A new plan from the AI is ready: "Edit the stages" opens it (your unsent edits are still in the editor)');
    else { fromAI = true; progEd.open(pl.program, true); cookTab = 'build'; setTimeout(renderProg, 0); }
  }
  aiPlanSeen = (pl && pl.at) || aiPlanSeen || 0;
  put('aiplan', `<p class="note" style="margin-top:0">Say what you're cooking, how much, and when you want to eat. The AI writes the stages; you can change them before you start.${pl ? ' ' + aiWhen(pl.at) : ''}</p>
    <textarea id="aiplanin" rows="2" maxlength="600" style="width:100%;box-sizing:border-box" placeholder="e.g. 9 lb pork shoulder, eating at 6 pm Saturday, 8 people" aria-label="Describe the cook"></textarea>
    <div class="btns"><button class="btn pri" data-a="aiplan"${busy.plan ? ' disabled' : ''}>${busy.plan ? 'Planning…' : 'Plan it'}</button></div>
    ${pl ? `<p style="margin:8px 0 6px">${esc(pl.summary || '')}</p>${pl.light_at ? row('Light the grill', esc(pl.light_at)) : ''}${aiRecs(pl.steps)}
      ${pl.program_note ? `<p class="note">Adjusted for the grill: ${esc(pl.program_note)}.</p>` : ''}${pl.program_error ? `<p class="err">${esc(pl.program_error)}</p>` : ''}
      ${pl.program ? `<details class="more" data-k="aiprog"><summary>Its cook program</summary><pre class="small" style="white-space:pre-wrap;margin:6px 0">${esc(pl.program)}</pre></details>
        <div class="btns"><button class="btn" data-a="aiedit">Edit the stages</button>${au ? '<button class="btn pri" data-a="aiload">Load as program</button>' : ''}</div>` : ''}` : ''}`);
  const at = (A.labels && A.labels.at) || 0, items = (A.labels && Array.isArray(A.labels.items)) ? A.labels.items : [];
  if (labelsAdded.at !== at) { labelsAdded.at = at; labelsAdded.done = new Set(); }
  const left = items.map((it, i) => [it, i]).filter(([, i]) => !labelsAdded.done.has(i));
  put('ailabel', `<p class="note" style="margin-top:0">Photograph a package label and the AI reads the cut and weight. ${aiWhen(at)}</p>
    ${left.map(([it, i]) => `<div class="row"><span><b>${esc(it.name || it.profile || 'Item')}</b><br><span class="muted small">${esc(it.profile || '')}${typeof it.weight_lb === 'number' ? ' · ' + fmt(it.weight_lb, 1) + ' lb' : ' · no weight on the label'}</span></span>
      ${au ? `<span class="entry"><button class="btn pri" data-a="aiassign" data-i="${i}">Add</button><button class="btn" data-a="aidrop" data-i="${i}" aria-label="Not this one">×</button></span>` : ''}</div>`).join('')}`);
  renderFoods();
}

// ==== BEGIN page sections (shared block) ====
// Identical in firmware/device-ui/ui.js (the controller's page) and custom_components/smoker/frontend/page.html (Home
// Assistant's): tests/render_page.py checks. Both pages have the same sections (data-sect), in the same order, and
// every section folds from its heading. Planning comes first while nothing is cooking; during a cook, the cook does.
// A section's starting fold is set by the page (SECT.want); a fold this browser chooses is remembered and wins.
// Setup is a page of its own: the section bar's last entry (Setup, with the gear) shows it alone, without
// the section bar or that row, with one "Back to the cook" at its top, so the cook isn't buried under settings; the
// browser's (and the phone's) back returns too.
const SECT = (() => {
  const KEY = 'smoker-sections', MODE_KEY = 'smoker-mode';
  // Basic: what the Char-Griller app does (pit and food temperatures and targets, a timer, turbo/fan/lid, the chart,
  // settings). Advanced: everything. Only the page changes: alerts and programs run either way.
  const BASIC = ['food', 'chart', 'setup'];
  let basic = false;
  try {
    const m = localStorage.getItem(MODE_KEY);
    basic = m ? m === 'basic' : !localStorage.getItem(KEY);  // new here: Basic; already using the page: Advanced
  } catch (e) { /* private window: Advanced */ }
  // (the pit, the program's status, the cook time and the weather are in the header, above the sections; the cook
  // program is in Plan)
  const IDLE = ['cook', 'food', 'charcoal', 'chart', 'ai', 'journal', 'setup'];
  const COOKING = ['food', 'cook', 'charcoal', 'chart', 'ai', 'journal', 'setup'];
  let mine = {};
  try { mine = JSON.parse(localStorage.getItem(KEY) || '{}') || {}; } catch (e) { /* private window: not remembered */ }
  const dflt = {}, sums = {}, peek = {}, gone = {};  // gone: a section with nothing to offer yet (the AI before it's set up)
  const sec = k => document.querySelector(`[data-sect="${k}"]`);
  let inSetup = false, pushed = false, after = null, pin = null, cur = null;
  // The section bar sticks under Home Assistant's site bar when there is one (the home-dashboards project).
  const barTop = () => { const site = document.querySelector('nav.site'); return site ? Math.max(0, site.getBoundingClientRect().height - 1) : 0; };
  // A section jumped to (a link, scrollIntoView) stops just under the bar, as goTo() does: the bar's height (+10 px) is
  // the sections' scroll-margin-top (--secbar-h).
  function barH() {
    const bar = document.getElementById('secbar'); if (!bar) return;
    document.documentElement.style.setProperty('--secbar-h', Math.ceil(barTop() + bar.offsetHeight + 10) + 'px');
  }
  // The section bar marks the section under it; a section chosen from the bar stays marked until you scroll yourself
  // (one near the end of the page can't reach the top, and the next one would be marked instead).
  function mark() {
    const bar = document.getElementById('secbar'); if (!bar || inSetup) return;
    const links = [...bar.querySelectorAll('a[href^="#"]')], y = barTop() + bar.offsetHeight + 40;
    let k = -1;
    links.forEach((a, i) => {
      const s = document.getElementById(a.getAttribute('href').slice(1));
      if (!s || s.offsetParent === null || s.classList.contains('view-off') || s.classList.contains('mode-off')) return;
      const top = s.getBoundingClientRect().top;
      if (k < 0 || top <= y) k = i;
      else if (!pin && innerHeight + scrollY >= document.documentElement.scrollHeight - 4 && top < innerHeight) k = i;  // the end of the page
    });
    if (pin) { const i = links.findIndex(a => a.getAttribute('href') === '#' + pin); if (i >= 0) k = i; }
    const a = links[k];
    if (!a || a === cur) return;
    cur = a;
    links.forEach(l => { if (l === a) l.setAttribute('aria-current', 'true'); else l.removeAttribute('aria-current'); });
    if (bar.scrollWidth > bar.clientWidth) bar.scrollTo({ left: a.offsetLeft - (bar.clientWidth - a.offsetWidth) / 2, behavior: 'smooth' });
  }
  const setupLink = () => document.getElementById('setupbtn');
  let cameFrom = null;
  function view(setup, scroll) {
    const was = inSetup;
    if (setup && !was) cameFrom = window.scrollY;  // leaving Setup goes back to the same place on the cook page
    inSetup = !!setup;
    document.documentElement.classList.toggle('setup-view', inSetup);
    document.querySelectorAll('[data-sect]').forEach(s => s.classList.toggle('view-off', inSetup ? s.dataset.sect !== 'setup' : s.dataset.sect === 'setup'));
    const a = setupLink(), st = sec('setup');
    if (a) a.setAttribute('aria-expanded', String(inSetup));
    // (On the Setup page only Setup is marked: the section marked before leaving the cook isn't left lit.)
    if (inSetup) document.querySelectorAll('#secbar a[aria-current]').forEach(l => { if (l !== a) l.removeAttribute('aria-current'); });
    cur = null; if (inSetup) pin = null;
    if (inSetup) { peek.setup = true; apply('setup'); }
    if (scroll) window.scrollTo(0, !inSetup && was && cameFrom != null ? cameFrom : 0);
    if (!inSetup) cameFrom = null;
    // Focus follows the change of page (keyboard and screen-reader users aren't left on a hidden control).
    if (was !== inSetup) {
      if (inSetup) { const h = st && st.querySelector('h2.sec'); if (h) { h.setAttribute('tabindex', '-1'); h.focus({ preventScroll: true }); } }
      else if (a && document.activeElement && (document.activeElement === document.body || (st && st.contains(document.activeElement)))) a.focus({ preventScroll: true });
      document.dispatchEvent(new CustomEvent('sect-view', { detail: { setup: inSetup } }));
    }
    mark();
  }
  // Leaving Setup for another section: the history entry Setup added is used up first (so the next Back leaves the
  // page as expected), then the section is shown.
  // Scrolls a section to just under the bar; near the end of the page, room is added below so that it can.
  function goTo(id) {
    const t = document.getElementById(id), bar = document.getElementById('secbar');
    if (!t) return;
    if (t.dataset.sect && t.classList.contains('folded')) { peek[t.dataset.sect] = true; apply(t.dataset.sect); }
    let sp = document.getElementById('sect-room');
    if (!sp) { sp = document.createElement('div'); sp.id = 'sect-room'; sp.setAttribute('aria-hidden', 'true'); document.body.appendChild(sp); }
    sp.style.height = '0px';
    const top = t.getBoundingClientRect().top + window.scrollY - barTop() - (bar ? bar.offsetHeight : 0) - 10;
    const max = document.documentElement.scrollHeight - innerHeight;
    if (top > max) sp.style.height = Math.ceil(top - max) + 'px';
    pin = id; cur = null; mark();
    const calm = window.matchMedia && matchMedia('(prefers-reduced-motion: reduce)').matches;
    window.scrollTo({ top: Math.max(0, top), behavior: calm ? 'auto' : 'smooth' });
  }
  function openSetup() {
    if (inSetup) return;
    try { history.pushState({ smokerSetup: 1 }, ''); pushed = true; } catch (e) { pushed = false; }
    view(true, true);
  }
  function closeSetup() {
    if (!inSetup) return;
    if (pushed) { pushed = false; try { history.back(); return; } catch (e) { /* no history: below */ } }
    view(false, true);
  }
  function mode(b) {
    basic = !!b;
    try { localStorage.setItem(MODE_KEY, basic ? 'basic' : 'advanced'); } catch (e) { /* not remembered */ }
    show();
  }
  function show() {
    document.documentElement.classList.toggle('basic', basic);
    document.querySelectorAll('[data-sect]').forEach(s => s.classList.toggle('mode-off', (basic && !BASIC.includes(s.dataset.sect)) || !!gone[s.dataset.sect]));
    const bar = document.getElementById('secbar');
    if (bar) bar.querySelectorAll('a[href^="#"]').forEach(a => {
      const s = document.getElementById(a.getAttribute('href').slice(1));
      a.classList.toggle('mode-off', !!(s && s.classList.contains('mode-off')));
    });
    const sw = document.getElementById('modesw');
    if (sw) sw.querySelectorAll('button').forEach(b => b.setAttribute('aria-pressed', String((b.dataset.mode === 'basic') === basic)));
    cur = null; mark();
  }
  function apply(k) {
    const s = sec(k); if (!s) return;
    const f = !peek[k] && (k in mine ? mine[k] : !!dflt[k]);
    s.classList.toggle('folded', f);
    const b = s.querySelector('h2.sec .fold'); if (b) b.setAttribute('aria-expanded', String(!f));
    const m = s.querySelector('h2.sec .fsum'), t = f ? (sums[k] || '') : '';
    if (m && m.textContent !== t) m.textContent = t;
  }
  function toggle(k) {
    const s = sec(k); if (!s) return;
    mine[k] = !s.classList.contains('folded'); delete peek[k];
    try { localStorage.setItem(KEY, JSON.stringify(mine)); } catch (e) { /* not remembered */ }
    apply(k);
  }
  function init() {
    document.querySelectorAll('[data-sect]').forEach(s => {
      const h = s.querySelector('h2.sec'), k = s.dataset.sect;
      if (!h || h.querySelector('.fold')) return;
      const m = document.createElement('span'); m.className = 'fsum';
      const b = document.createElement('button'); b.type = 'button'; b.className = 'fold';
      b.setAttribute('aria-label', 'Show or hide ' + h.textContent.trim());
      b.innerHTML = '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M6 9l6 6 6-6"/></svg>';
      h.append(m, b);
      h.addEventListener('click', e => {
        if (k === 'setup' && inSetup) return;  // the Setup page's own title doesn't fold it away
        if (!e.target.closest('a,input,select,textarea,.seg,button:not(.fold)')) toggle(k);
      });
      apply(k);
    });
    // A section-bar link opens its section (for now: the remembered fold isn't changed); Setup opens its own page,
    // and any other link leaves it.
    const bar = document.getElementById('secbar');
    // On a narrow screen the bar scrolls sideways: its edges fade where there are more sections to see.
    const edges = () => {
      if (!bar) return;
      const more = bar.scrollWidth - bar.clientWidth;
      bar.classList.toggle('fade-l', more > 2 && bar.scrollLeft > 2);
      bar.classList.toggle('fade-r', more > 2 && bar.scrollLeft < more - 2);
    };
    if (bar) { bar.addEventListener('scroll', edges, { passive: true }); addEventListener('resize', edges); edges(); setTimeout(edges, 500); }
    if (bar) bar.addEventListener('click', e => {
      const a = e.target.closest('a[href^="#"]'), s = a && document.getElementById(a.getAttribute('href').slice(1));
      if (!s || !s.dataset.sect) return;
      if (s.dataset.sect === 'setup') { e.preventDefault(); e.stopImmediatePropagation(); if (inSetup) closeSetup(); else openSetup(); return; }
      if (inSetup && pushed) {
        e.preventDefault(); e.stopImmediatePropagation();
        after = s.id; pushed = false;
        try { history.back(); return; } catch (err) { /* below */ }
        view(false); goTo(after); after = null; return;
      }
      e.preventDefault(); e.stopImmediatePropagation();
      if (inSetup) view(false);
      goTo(s.id);
    }, true);
    // Your own scrolling (wheel, touch, keys) lets the bar follow the page again.
    const free = () => { if (pin) { pin = null; mark(); } };
    ['wheel', 'touchstart', 'keydown'].forEach(ev => window.addEventListener(ev, free, { passive: true }));
    window.addEventListener('pointerdown', e => { if (!(e.target.closest && e.target.closest('#secbar'))) free(); }, { passive: true });  // (the scroll bar too)
    let raf = 0;
    window.addEventListener('scroll', () => { if (!raf) raf = requestAnimationFrame(() => { raf = 0; mark(); }); }, { passive: true });
    window.addEventListener('resize', () => { cur = null; barH(); mark(); });
    barH();
    // Setup: the section bar's last entry (Basic too); it opens Setup's own page.
    const stp = sec('setup');
    if (bar && stp && !document.getElementById('setupbtn')) {
      const g = document.createElement('a'); g.href = '#' + stp.id; g.id = 'setupbtn'; g.className = 'setupnav';
      g.setAttribute('aria-expanded', 'false');
      g.innerHTML = '<svg class="ic" aria-hidden="true"><use href="#i-setup"/></svg>Setup';
      bar.appendChild(g);
    }
    // Basic / Advanced: just above the section bar (not on the Setup page itself).
    if (bar && !document.getElementById('modesw')) {
      const row = document.createElement('div'); row.className = 'viewrow'; row.id = 'viewrow';
      const sw = document.createElement('div');
      sw.id = 'modesw'; sw.className = 'modesw'; sw.setAttribute('role', 'group'); sw.setAttribute('aria-label', 'How much to show');
      sw.innerHTML = '<button type="button" data-mode="basic" title="The essentials, like the Char-Griller app">Basic</button>' +
        '<button type="button" data-mode="advanced" title="Everything: programs, AI, charcoal, planning, the journal">Advanced</button>';
      sw.addEventListener('click', e => { const b = e.target.closest('button[data-mode]'); if (b) mode(b.dataset.mode === 'basic'); });
      row.append(sw);
      bar.parentNode.insertBefore(row, bar);
    }
    const st = sec('setup'), h = st && st.querySelector('h2.sec');
    if (h && !st.querySelector('.sect-back')) {
      const b = document.createElement('button'); b.type = 'button'; b.className = 'btn sect-back';
      b.textContent = '← Back to the cook'; b.addEventListener('click', closeSetup);
      st.insertBefore(b, h);
    }
    // A settings row with one switch in it toggles from anywhere on the row (not just the small knob).
    document.addEventListener('click', e => {
      const row = e.target.closest && e.target.closest('.row');
      if (!row || e.target.closest('button,a,input,select,textarea,label,summary')) return;
      const tg = row.querySelectorAll('button.tg');
      if (tg.length === 1 && !tg[0].disabled) tg[0].click();
    });
    window.addEventListener('popstate', () => {
      if (!inSetup) return;
      pushed = false;
      const id = after; after = null;
      view(false, !id);
      if (id) goTo(id);
    });
    view(false);
    show();
  }
  // How a section starts unless this browser chose (folded or not), and the line its heading shows while folded.
  // Leave a section (and its entry in the section bar) out while it has nothing to offer.
  function away(k, g) { g = !!g; if (!!gone[k] === g) return; gone[k] = g; show(); }
  function want(k, folded, summary) { dflt[k] = !!folded; if (summary != null) sums[k] = summary; apply(k); }
  let was = null;
  function order(cooking) {
    cooking = !!cooking; if (was === cooking) return; was = cooking;
    const foot = document.getElementById('foot'), bar = document.getElementById('secbar');
    (cooking ? COOKING : IDLE).forEach(k => {
      const s = sec(k); if (!s || !foot) return;
      foot.parentNode.insertBefore(s, foot);
      const a = bar && bar.querySelector(`a[href="#${s.id}"]`); if (a) bar.appendChild(a);
    });
  }
  return { init, want, away, order, toggle, openSetup, closeSetup, inSetup: () => inSetup, basic: () => basic, mode };
})();
// ==== END page sections (shared block) ====

// Run last: everything above (let/const) must be initialised first.
start();
