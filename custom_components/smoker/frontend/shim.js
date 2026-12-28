/* Smoker live-data shim (cut down from the home-dashboards / MagicbHAnds shim.js).
   The panel (panel.js) hands this frame the user's live `hass` object; this gives the page window.hdHA: states,
   history and a deliberately small set of controls (the smoker's own settings and actions). */
(function () {
  'use strict';
  function getHass() { try { return window.parent && window.parent !== window ? window.parent.__smHass : null; } catch (e) { return null; } }
  function lc(s) { return String(s || '').replace(/[‘’]/g, "'").toLowerCase().trim(); }
  var subs = [], spend = null;
  window.__smOnHass = function () {
    if (spend || !subs.length) return;
    spend = setTimeout(function () { spend = null; subs.forEach(function (cb) { try { cb(); } catch (e) { console.error('[smoker] update failed', e); } }); }, 150);
  };
  // Entity controls the page may use, and only on smoker entities (ids containing "smoker").
  var CTRL = { number: ['set_value'], select: ['select_option'], switch: ['turn_on', 'turn_off', 'toggle'], button: ['press'],
               text: ['set_value'], input_datetime: ['set_datetime'], input_number: ['set_value'], input_text: ['set_value'],
               input_boolean: ['turn_on', 'turn_off', 'toggle'], timer: ['start', 'cancel'] };
  var NOPRESS = /clear_cook_history|factory|safe_mode/;   // buttons the page may not press
  // Whole-integration actions: the controller's ESPHome actions and the package's scripts.
  var SVC = { esphome: ['gravity980_load_program', 'gravity980_start_program', 'gravity980_pause_program', 'gravity980_resume_program',
                        'gravity980_skip_step', 'gravity980_stop_program', 'gravity980_set_pit_target',
                        'gravity980_fuel_level', 'gravity980_fuel_refilled', 'gravity980_fuel_added', 'gravity980_fuel_end'],
              script: ['smoker_plan_cook', 'smoker_ai_advise'],
              smoker: ['test_grill'] };  // the integration's test grill (admin only in Home Assistant itself)
  var idxFor = null, idx = {};
  // A smoker entity: one of the smoker controller's own (by its device's model in Home Assistant's registry, so renamed
  // ones count), or a device-less helper of the package (ids starting smoker_). No registry (older Home Assistant): the
  // id. (A renamed Factory reset button would pass, but the page never presses it, and a page that's been tampered
  // with could reach Home Assistant directly anyway: this bridge is a guard rail, not a security boundary.)
  function isSmoker(h, eid) {
    var obj = String(eid).split('.')[1] || '';
    var reg = h && h.entities && h.entities[eid];
    if (reg && reg.device_id && h.devices) {
      var dev = h.devices[reg.device_id] || {};
      return /gravity980|smoker-onebox/i.test(String(dev.model || ''));  // the controller itself (by model: a name proves nothing)
    }
    if (h && h.entities) return obj.indexOf('smoker_') === 0;
    return String(eid).indexOf('smoker') >= 0;
  }
  function nameIndex(h) {
    if (idxFor === h.states) return idx;
    idx = {}; idxFor = h.states;
    for (var eid in h.states) { var k = lc((h.states[eid].attributes || {}).friendly_name); (idx[k] = idx[k] || []).push(eid); }
    return idx;
  }
  window.hdHA = {
    live: function () { var h = getHass(); return !!(h && h.states && h.callService); },
    state: function (eid) { var h = getHass(); return (h && h.states && h.states[eid]) || null; },
    // The controller's own page (its address as ESPHome reports it in Home Assistant's device registry), for a link.
    controllerPage: function () {
      var h = getHass(); if (!h || !h.devices) return null;
      for (var id in h.devices) {
        var d = h.devices[id] || {}, u = String(d.configuration_url || '');
        if (/gravity980|smoker-onebox/i.test(String(d.model || '')) && /^https?:\/\/[^\s"'<>]+$/i.test(u)) return u;
      }
      return null;
    },
    find: function (name, doms) {
      var h = getHass(); if (!h || !h.states) return null;
      var best = null, bs = -1;
      (nameIndex(h)[lc(name)] || []).forEach(function (eid) {
        if (!h.states[eid]) return;
        var di = doms ? doms.indexOf(eid.split('.')[0]) : 0; if (di < 0) return;
        var sc = (h.states[eid].state !== 'unavailable' ? 100 : 0) + (doms ? doms.length - di : 0);
        if (sc > bs) { bs = sc; best = eid; }
      });
      return best;
    },
    call: function (domain, service, eid, data) {
      var h = getHass(); if (!h || !h.callService) return Promise.reject(new Error('Home Assistant is not connected'));
      if (String(eid).split('.')[0] !== domain || !CTRL[domain] || CTRL[domain].indexOf(service) < 0) return Promise.reject(new Error('not allowed: ' + domain + '.' + service));
      if (!isSmoker(h, eid)) return Promise.reject(new Error('not a smoker entity: ' + eid));
      if (domain === 'button' && NOPRESS.test(eid)) return Promise.reject(new Error('not allowed from this page: ' + eid));
      // The checked entity always wins: a caller's entity_id / target / device_id / area_id never widens the call.
      var d = {}; for (var k in (data || {})) if (['entity_id', 'target', 'device_id', 'area_id', 'label_id', 'floor_id'].indexOf(k) < 0) d[k] = data[k];
      d.entity_id = eid;
      return h.callService(domain, service, d);
    },
    service: function (domain, service, data, resp) {
      var h = getHass(); if (!h || !h.callWS) return Promise.reject(new Error('Home Assistant is not connected'));
      if (!SVC[domain] || SVC[domain].indexOf(service) < 0) return Promise.reject(new Error('not allowed: ' + domain + '.' + service));
      return h.callWS({ type: 'call_service', domain: domain, service: service, service_data: data || {}, return_response: !!resp })
        .then(function (r) { return resp ? (r && r.response) : r; });
    },
    subscribe: function (cb) { subs.push(cb); return function () { subs = subs.filter(function (x) { return x !== cb; }); }; },
    all: function () { var h = getHass(); return (h && h.states) || {}; },
    // The Smoker integration's own API (journal, next-cook draft, package photos), with the user's login.
    api: function (method, path, body) {
      var h = getHass(); if (!h || !h.fetchWithAuth) return Promise.reject(new Error('Home Assistant is not connected'));
      if (!/^\/api\/smoker\/(journal(\/[0-9a-f]{6,16}(\/replay)?)?|draft|identify|grill_photo|photo\/[0-9a-f-]+\.(jpg|png)|sharing(\/(export|withdraw|(share|decline)\/[0-9a-f]{6,16}))?)$/.test(path) ||
          ['GET', 'POST', 'DELETE'].indexOf(method) < 0) return Promise.reject(new Error('not allowed: ' + method + ' ' + path));
      var opt = { method: method };
      if (body instanceof FormData) opt.body = body;
      else if (body !== undefined) { opt.body = JSON.stringify(body); opt.headers = { 'Content-Type': 'application/json' }; }
      return h.fetchWithAuth(path, opt).then(function (r) {
        if (!r.ok) return r.json().then(function (j) { throw new Error((j && j.message) || ('HTTP ' + r.status)); },
                                        function () { throw new Error('HTTP ' + r.status); });
        var ct = r.headers.get('Content-Type') || '';
        return ct.indexOf('application/json') >= 0 ? r.json() : r.blob();
      });
    },
    // history and logbook, read-only
    ws: function (msg) {
      var h = getHass(); if (!h || !h.callWS) return Promise.reject(new Error('Home Assistant is not connected'));
      var ok = ['history/history_during_period', 'logbook/get_events'];
      if (!msg || ok.indexOf(msg.type) < 0) return Promise.reject(new Error('not allowed: ' + (msg && msg.type)));
      return h.callWS(msg);
    }
  };
})();
