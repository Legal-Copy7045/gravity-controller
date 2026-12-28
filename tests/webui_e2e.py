#!/usr/bin/env python3
"""Device page test: firmware/device-ui in Chromium, against the host build and the simulated grill.

    tools/fake_grill.py  <-TCP->  host firmware (tests/host-bridge.yaml)  <-native API->  tests/webui_bridge.py
    (ESPHome web_server's /events + REST, which the host platform lacks)  <-HTTP->  the page in Chromium

Checks at 1440 and 390 px: no console errors, the pit temperature and a food card render, pressing pit + changes
the target the grill reports, a probe-source select reaches the device, no horizontal overflow; ?classic no longer
loads ESPHome's stock page from the internet. Every request off 127.0.0.1 is blocked (the page must work offline).

    esphome compile tests/host-bridge.yaml
    python3 tests/webui_e2e.py [screenshot dir]

ESPHOME_PYTHON: the interpreter for the bridge (needs aioesphomeapi + aiohttp; default: this one).
"""

import json
import os
import re
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.parse
import urllib.request

from playwright.sync_api import sync_playwright

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
PROGRAM = os.path.join(HERE, ".esphome/build/smoker-host-test/.pioenvs/smoker-host-test/program")
HTTP = 18080
BASE = f"http://127.0.0.1:{HTTP}"
failures = []
EDITOR_SHOTS = os.environ.get("EDITOR_SHOTS")  # where the editor screenshot goes (default: the screenshot dir)
PAGE = None  # while a page is open, waits pump Playwright (its routes serve the page's requests)


def check(cond, msg):
    print(("  ok   " if cond else "  FAIL ") + msg)
    if not cond:
        failures.append(msg)


def get(path):
    with urllib.request.urlopen(BASE + urllib.parse.quote(path), timeout=5) as r:
        return json.loads(r.read())


def post(path, **params):
    q = ("?" + urllib.parse.urlencode(params)) if params else ""
    req = urllib.request.Request(BASE + urllib.parse.quote(path) + q, method="POST", data=b"", headers={"X-Smoker": "1"})
    with urllib.request.urlopen(req, timeout=5) as r:
        return r.status


def tiny_png(w=40, h=29):
    import struct, zlib
    raw = b"".join(b"\x00" + b"\x88\x88\x88" * w for _ in range(h))
    chunk = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xffffffff)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def sval(domain, name):
    try:
        return str(get(f"/{domain}/{name}").get("value") or get(f"/{domain}/{name}").get("state") or "")
    except Exception:
        return None


def value(domain, name):
    try:
        v = get(f"/{domain}/{name}")["value"]
        return float(v) if v not in (None, "NaN") else None
    except Exception:
        return None


def wait(pred, timeout, what):
    t0 = time.monotonic()
    while time.monotonic() - t0 < timeout:
        if pred():
            return True
        PAGE.wait_for_timeout(250) if PAGE else time.sleep(0.25)
    print(f"  (timed out waiting for {what})")
    return False


def main():
    shots = sys.argv[1] if len(sys.argv) > 1 else None
    if shots:
        os.makedirs(shots, exist_ok=True)
    logs = {n: open(os.path.join(HERE, f"webui-{n}.log"), "w") for n in ("grill", "device", "bridge")}
    procs = [subprocess.Popen([sys.executable, "-u", os.path.join(ROOT, "tools/fake_grill.py"), "--port", "13333",
                               "--bind", "127.0.0.1", "--speed", "120"], stdout=logs["grill"], stderr=subprocess.STDOUT)]
    time.sleep(1)
    env = dict(os.environ, ESPHOME_PREFDIR=tempfile.mkdtemp(prefix="smoker-webui-prefs-"))
    procs.append(subprocess.Popen([PROGRAM], stdout=logs["device"], stderr=subprocess.STDOUT, env=env))
    py = os.environ.get("ESPHOME_PYTHON", sys.executable)
    procs.append(subprocess.Popen([py, "-u", os.path.join(HERE, "webui_bridge.py"), "--http", str(HTTP)],
                                  stdout=logs["bridge"], stderr=subprocess.STDOUT))
    try:
        if not wait(lambda: value("sensor", "Pit temperature") is not None, 40, "the bridge and a pit reading"):
            check(False, "bridge up with a pit temperature")
            return
        check(wait(lambda: value("sensor", "Food 1 temperature") is not None, 20, "food 1"), "food 1 has a reading")
        with sync_playwright() as p:
            exe = os.environ.get("CHROMIUM", "/opt/pw-browsers/chromium-1243/chrome-linux64/chrome")
            b = p.chromium.launch(executable_path=exe) if os.path.exists(exe) else p.chromium.launch()
            for width, height in ((1440, 1000), (390, 844)):
                run_page(b, width, height, shots)
            no_classic(b)
            other_sites()
            pin_flow(b)  # last: once a PIN is set, a fresh browser is locked
            b.close()
    finally:
        for pr in procs:
            pr.terminate()
        for pr in procs:
            try:
                pr.wait(5)
            except subprocess.TimeoutExpired:
                pr.kill()
    print("FAILED: " + "; ".join(failures) if failures else "all device page checks passed")
    sys.exit(1 if failures else 0)


def section_chips(fr):
    """Each section-bar chip scrolls its section to just under the bar and is the one marked, even near the end of the
    page (the next, shorter section used to be marked instead)."""
    fails = []
    hrefs = fr.evaluate("""() => { const bar = document.getElementById('secbar'), m = bar.querySelector('a[aria-current="true"]');
      return [...bar.querySelectorAll('a')].filter(a => a.offsetParent !== null && !a.hidden).map(a => a.getAttribute('href'))
        .filter(h => document.querySelector(h).dataset.sect !== 'setup'); }""")
    for h in hrefs + hrefs[::-1]:
        for attempt in (1, 2):  # a second go when the page changed under the click (the simulated cook started: the
            fr.click(f'#secbar a[href="{h}"]')  # sections reorder and the journal folds)
            time.sleep(0.9)
            mark, gap = fr.evaluate("""(h) => { const bar = document.getElementById('secbar'), m = bar.querySelector('a[aria-current="true"]');
      return [m ? m.getAttribute('href') : null, Math.round(document.querySelector(h).getBoundingClientRect().top - bar.getBoundingClientRect().bottom)]; }""", h)
            if mark == h and abs(gap - 10) <= 3:
                break
        if mark != h or abs(gap - 10) > 3:
            fails.append(f"section bar: {h} marked {mark}, {gap}px under the bar")
    return fails


def basic_mode(fr):
    """The Basic / Advanced switch: Basic shows only the Char-Griller app's essentials (food, chart, setup; temperature
    and target on the food cards; the timer), Advanced everything; the choice is remembered."""
    fails = []
    if fr.locator("#modesw").count() != 1:
        return ["basic mode: no Basic/Advanced switch"]
    fr.click('#modesw button[data-mode="basic"]'); time.sleep(0.3)
    vis = fr.evaluate("""() => [...document.querySelectorAll('[data-sect]')].filter(s => s.offsetParent !== null).map(s => s.dataset.sect)""")
    if set(vis) - {"food", "chart"} or "food" not in vis or "chart" not in vis:
        fails.append(f"basic mode: sections shown {vis}")
    links = fr.evaluate("""() => [...document.querySelectorAll('#secbar a')].filter(a => a.offsetParent !== null).map(a => a.textContent.trim())""")
    if links != ["Food", "Temperatures", "Setup"]:  # (Setup is the bar's last entry, in Basic too)
        fails.append(f"basic mode: section bar {links}")
    if fr.evaluate("[...document.querySelectorAll('.adv')].some(e => e.offsetParent !== null)"):
        fails.append("basic mode: advanced parts of the food cards still shown")
    if not fr.evaluate("!!document.querySelector('.timer') && document.querySelector('.timer').offsetParent !== null"):
        fails.append("basic mode: no timer card")
    if fr.evaluate("localStorage.getItem('smoker-mode')") != "basic":
        fails.append("basic mode: choice not remembered")
    # Basic's Setup: only Connection and Resume after a power cut; the rest appears in Advanced.
    fr.click('#setupbtn'); time.sleep(0.4)
    bs = fr.evaluate("""() => { const v = e => e.offsetParent !== null, st = document.getElementById('s-setup');
      return { groups: [...st.querySelectorAll('details.sgrp')].filter(v).map(d => d.dataset.g),
               basic: v(document.getElementById('setbasic')) ? document.getElementById('setbasic').innerText : '',
               toggles: [...st.querySelectorAll('button.tg')].filter(v).map(b => b.getAttribute('aria-label')).filter(l => !/Bluetooth|Bridge|Alerts/.test(l)) }; }""")
    if bs["groups"] != ["conn"] or "Resume after a power cut" not in bs["basic"] or bs["toggles"] != ["Resume after a power cut"]:
        fails.append(f"basic mode: Setup shows only Connection and power-cut resume: {bs}")
    if fr.evaluate("document.getElementById('modesw').offsetParent !== null"):
        fails.append("basic mode: the Basic/Advanced switch is shown on the Setup page")
    fr.click("[data-sect=setup] .sect-back"); time.sleep(0.4)
    fr.click('#modesw button[data-mode="advanced"]'); time.sleep(0.3)
    fr.click('#setupbtn'); time.sleep(0.4)
    if fr.evaluate("[...document.querySelectorAll('#s-setup details.sgrp')].filter(d => d.offsetParent !== null).length") != 7:
        fails.append("advanced mode: Setup's groups not all shown")
    fr.click("[data-sect=setup] .sect-back"); time.sleep(0.4)
    if fr.evaluate("document.querySelector('[data-sect=cook]').offsetParent === null"):
        fails.append("advanced mode: Plan still hidden")
    return fails


def offline(ctx):
    # LAN only: block everything else (the optional web fonts fail and the system fonts take over).
    ctx.route("**/*", lambda r: r.continue_() if r.request.url.startswith(BASE) else r.abort())


def run_page(browser, width, height, shots):
    print(f"-- {width}px")
    ctx = browser.new_context(viewport={"width": width, "height": height})
    ctx.add_init_script("try { localStorage.getItem('smoker-mode') || localStorage.setItem('smoker-mode', 'advanced'); } catch (e) {}")  # Advanced (the checks below are for it); basic_mode() tests Basic
    offline(ctx)
    global PAGE
    pg = PAGE = ctx.new_page()
    # The page's state, for the program editor check (the host build has no "Program" text: see program_editor()).
    src = open(os.path.join(ROOT, "firmware/device-ui/ui.js"), encoding="utf-8").read()
    pg.route(BASE + "/0.js", lambda r: r.fulfill(status=200, content_type="text/javascript",
                                                  body=src + "\nwindow.__gxTest = { ents, render, progEd, loadLocal, renderPlan, serveLine, serveTogether, serveFoods, RP, replayCook };\n"))
    errors = []
    pg.on("pageerror", lambda e: errors.append(str(e)))
    pg.on("console", lambda m: m.type == "error" and not (m.location or {}).get("url", "").startswith(
        "https://fonts.") and errors.append(m.text))
    pg.goto(BASE + "/")
    try:
        pg.wait_for_function("document.querySelector('#hero .big') && /\\d/.test(document.querySelector('#hero .big').textContent)", timeout=15000)
    except Exception:
        check(False, f"page drew the hero at {width}px (errors: {errors[:3]}, body: {pg.inner_html('body')[:300]!r})")
        ctx.close()
        return
    # the simulation runs at 120x: the hero must catch up with the device's reading within a few seconds
    shown = lambda: float(pg.inner_text("#hero .big").replace("\n", "").split("°")[0])
    ok = wait(lambda: abs(shown() - value("sensor", "Pit temperature")) <= 1, 6, "the hero to follow the pit")
    check(ok, f"hero shows the pit temperature ({shown():.0f}; device {value('sensor', 'Pit temperature'):.0f})")
    check(pg.locator("#grillpic svg").count() == 1, "grill drawing rendered")
    # The goose stands by a quiet grill that's off or not connected (states changed on the page only, then put back).
    gz = pg.evaluate("""() => {
      const { ents, render } = window.__gxTest, keep = Object.assign({}, ents), out = {};
      const show = set => {
        const want = Object.assign({ 'Grill connected': false, 'Grill on': false, 'Cook active': false, 'Grill alarm': false }, set);
        for (const [n, v] of Object.entries(want)) { const k = 'binary_sensor/' + n;
          if (v === null) delete ents[k]; else ents[k] = Object.assign({}, keep[k], { domain: 'binary_sensor', name: n, value: v, state: v ? 'ON' : 'OFF' }); }
        for (let i = 1; i <= 6; i++) { const k = `sensor/Food ${i} temperature`;
          ents[k] = Object.assign({}, keep[k], { domain: 'sensor', name: `Food ${i} temperature`, value: i === 1 && set.food ? 70 : null, state: '' }); }
        render(); return document.querySelectorAll('#grillpic .goose').length; };
      out.away = show({}); out.idle = show({ 'Grill connected': true });
      out.on = show({ 'Grill connected': true, 'Grill on': true }); out.cook = show({ 'Cook active': true });
      out.alarm = show({ 'Grill alarm': true }); out.food = show({ food: 1 }); out.unknown = show({ 'Cook active': null });
      for (const k of Object.keys(ents)) if (!(k in keep)) delete ents[k];
      Object.assign(ents, keep); render(); return out; }""")
    check(gz == {"away": 1, "idle": 1, "on": 0, "cook": 0, "alarm": 0, "food": 0, "unknown": 0},
          f"the goose stands by a quiet grill that's off or not connected ({gz})")
    art = pg.evaluate("""async src => { const i = new Image(); i.src = src; await i.decode(); return i.naturalHeight; }""",
                      re.search(r'href="(data:image/webp;base64,[^"]+)"', open(os.path.join(ROOT, "firmware/device-ui/ui.js"),
                                                                              encoding="utf-8").read()).group(1))
    check(art >= 400, "the goose is the shaded artwork, and it loads")
    top = pg.inner_text("#topbar")
    check("Grill connected" in top, f"status strip first on the page says connected ({top[:80]!r})")
    check(pg.evaluate("document.querySelector('.wrap').firstElementChild.id") == "topbar", "status strip is the first thing on the page")
    pg.wait_for_selector("#food .food[data-slot='1'] .ptemp", timeout=10000)
    check(pg.locator("#food .food").count() >= 1, "a food card renders")
    # pit +: the grill must report the new target
    before = value("sensor", "Pit target reported")
    check(before is not None, f"grill reports a pit target ({before})")
    pg.locator("#hero [data-a=pit][data-d='1']").click()
    ok = wait(lambda: (value("sensor", "Pit target reported") or 0) > (before or 0), 15, "the grill's reported target")
    check(ok, f"pit + changed the grill's target ({before} -> {value('sensor', 'Pit target reported')})")
    pg.wait_for_function(f"document.querySelector('#heropit').value.startsWith('{value('number', 'Pit target'):.0f}')", timeout=10000)
    check(True, "page shows the new target")
    # The header has what the old Pit & program section had; that section and Plan are gone, Cook has their parts.
    check(pg.locator("[data-sect=pit], [data-sect=plan], #pitval, #secbar a[href='#s-plan']").count() == 0, "no Pit & program or Plan section")
    check(pg.evaluate("[...document.querySelectorAll('#secbar a')].map(a => a.textContent.trim()).includes('Plan')"), "Plan in the section bar")
    check(pg.locator("#ckfoods [data-fa=add]").count() == 1, "What's cooking: an Add food button")
    if width >= 1000:
        foods_flow(pg)
    check(pg.locator("#s-cook #ctab-ai").count() == 1 and pg.locator("#s-cook #ctab-build").count() == 1, "Build the cook: Plan with AI and Build it yourself")
    check("When" in pg.inner_text("#plan") and "Serve by" in pg.inner_text("#plan"), "When: the serve-by time")
    check(pg.evaluate("!!document.getElementById('s-pit') && document.getElementById('s-pit').classList.contains('hero')"),
          "old #s-pit links (notifications) land on the header")
    # The pit target in the top card: type it and Set.
    pg.evaluate("window.scrollTo(0, 0)")
    pg.fill("#heropit", "240")
    pg.click("#hero .hero-tgt .btn.pri")
    check(wait(lambda: value("number", "Pit target") == 240, 10, "the top card's target"), "the top card sets the pit target")
    for f in basic_mode(pg):
        check(False, f)
    check(True, f"Basic / Advanced at {width}px")
    for f in section_chips(pg):
        check(False, f)
    check(True, f"section bar chips at {width}px")
    pg.mouse.move(width // 2, height // 2)
    pg.mouse.wheel(0, -100000)
    time.sleep(0.8)
    first = pg.evaluate("document.querySelector('#secbar a[aria-current=true]').getAttribute('href')")
    check(first == pg.evaluate("document.querySelector('#secbar a').getAttribute('href')"), f"scrolling back to the top marks the first section ({first})")
    # a select through REST: Food 1 reads the spare probe (135.5 °F), then back. Which probe a food reads is set from
    # its Food card ("Edit" opens it in Cook > Foods with its editor open); Setup has no per-food probe menus.
    check(pg.locator("#sources select[data-n='Food 1 probe']").count() == 0, "no per-food probe menus in Setup")
    fc = pg.evaluate("""() => [...document.querySelectorAll('#food .food[data-slot]')].map(c => {
        const bs = [...c.querySelectorAll('button.btn')].filter(b => /probe|food|Change|Edit/.test(b.textContent));
        return [bs.map(b => b.textContent + '|' + b.getAttribute('aria-label')), bs.length ? bs[0].closest('.row').textContent : '']; })""")
    check(fc and all(len(b) == 1 and b[0].startswith("Edit food|Edit ") for b, _ in fc), f"one Edit button on each food card ({fc})")
    check(bool(fc) and ("probe" in fc[0][1].lower() or "Spare" in fc[0][1] or "Grill" in fc[0][1]),
          f"the Edit row shows the food's probe ({fc})")
    pg.click("#food .food[data-slot='1'] [data-a=openfood]")
    src = pg.locator("#ckfoods select[data-ff=src][data-n='1']")
    src.wait_for(timeout=5000)
    pg.wait_for_timeout(700)
    check(pg.locator("#ckfoods .fd.open").count() == 1 and "Foods" in pg.inner_text("#cookfood h3"),
          "Edit opens the food in Cook > Foods with its editor (and probe menu) open")
    first = src.input_value()
    src.select_option("Spare")
    check(wait(lambda: get("/select/Food 1 probe")["value"] == "Spare", 10, "the select"), "probe source select reached the device")
    check(wait(lambda: abs((value("sensor", "Food 1 temperature") or 0) - 135.5) < 0.6, 15, "food 1 on the spare probe"),
          f"food 1 now reads the spare probe ({value('sensor', 'Food 1 temperature')})")
    pg.locator("body").click(position={"x": 1, "y": 1})
    pg.locator("#ckfoods select[data-ff=src][data-n='1']").select_option(first)
    wait(lambda: abs((value("sensor", "Food 1 temperature") or 0) - 135.5) > 0.6, 15, "food 1 back on its probe")
    pg.locator("body").click(position={"x": 1, "y": 1})
    if pg.locator("#ckfoods [data-fa=done]").count():
        pg.click("#ckfoods [data-fa=done]")
    pg.wait_for_timeout(3000)  # let the toast go
    # Your grill photo: with "Grill photo URL" set, the readings are pinned on the photo; cleared, the drawing returns.
    png = tiny_png()
    pg.context.route("http://photo.test/**", lambda r: r.fulfill(status=200, content_type="image/png", body=png))
    pg.context.route("http://homeassistant.local:8123/**", lambda r: r.fulfill(status=200, content_type="image/png", body=png))
    # Any other address is ignored (the owner's browser would load it): the drawing stays.
    post("/text/Grill photo URL/set", value="http://photo.test/grill.png")
    pg.wait_for_timeout(1500)
    check(pg.locator("#grillpic .gphoto").count() == 0 and pg.locator("#grillpic svg").count() == 1,
          "a photo URL that isn't the integration's photo (or this controller's) is ignored")
    # The integration's photo path on a server on the internet: ignored too (only a host in the home network).
    post("/text/Grill photo URL/set", value="http://photo.test/api/smoker/grill_photo/image/abc123?token=x")
    pg.wait_for_timeout(1500)
    check(pg.locator("#grillpic .gphoto").count() == 0, "the integration's photo path on an internet host is ignored")
    post("/text/Grill photo URL/set", value="http://homeassistant.local:8123/api/smoker/grill_photo/image/abc123?token=x")
    try:
        pg.wait_for_selector("#grillpic .gphoto img", timeout=10000)
        pins = pg.locator("#grillpic .gphoto .pin").count()
        txt = pg.inner_text("#grillpic")
        check(pins >= 5 and "°" in txt, f"photo mode pins the readings on the photo ({pins} pins)")
    except Exception as e:
        check(False, f"photo mode didn't show ({e})")
    post("/text/Grill photo URL/set", value="")
    try:
        pg.wait_for_selector("#grillpic svg", timeout=10000)
        check(True, "photo cleared: the drawing is back")
    except Exception:
        check(False, "drawing didn't come back after clearing the photo")
    program_editor(pg, width, shots)
    serve_together(pg, width)
    replay_and_picture(pg, width, shots)
    over = pg.evaluate("document.documentElement.scrollWidth - window.innerWidth")
    check(over <= 0, f"no horizontal overflow at {width}px ({over}px)")
    check(not errors, f"no console errors at {width}px {errors[:3]}")
    if shots:
        pg.evaluate("window.scrollTo(0,0)")
        pg.screenshot(path=os.path.join(shots, f"device-{width}-light.png"), full_page=True)
        pg.emulate_media(color_scheme="dark")
        pg.wait_for_timeout(300)
        pg.screenshot(path=os.path.join(shots, f"device-{width}-dark.png"), full_page=True)
    ctx.close()
    PAGE = None


def local_json(path, body):
    req = urllib.request.Request(BASE + path, method="POST", data=json.dumps(body).encode(),
                                 headers={"X-Smoker": "1", "Content-Type": "application/json"})
    with urllib.request.urlopen(req, timeout=5) as r:
        return json.loads(r.read())


def png_size(data):
    """(width, height) of a PNG, or None."""
    import struct
    return struct.unpack(">II", data[16:24]) if data[:8] == b"\x89PNG\r\n\x1a\n" and data[12:16] == b"IHDR" else None


def serve_together(pg, width):
    """Plan: with a serve time and two foods set up, when each goes on (the controller lights the grill with the first)."""
    local_json("/local/plan", {"serve_by": int(time.time()) + 10 * 3600, "rest_min": 60})
    # Two more food slots (the host build has Food 1 and 2): set up with a weight, an estimate and a cut.
    pg.evaluate("""async () => { const E = __gxTest.ents;
        const add = (dom, name, v) => { E[dom + '/' + name] = { domain: dom, name, value: v, state: String(v), option: [] }; };
        add('sensor', 'Food 5 estimated total cook time', 540); add('number', 'Food 5 weight', 8); add('select', 'Food 5 protein', 'Pork shoulder');
        add('sensor', 'Food 6 estimated total cook time', 150); add('number', 'Food 6 weight', 2.5); add('select', 'Food 6 protein', 'Poultry');
        add('sensor', 'Food 4 estimated total cook time', 400); add('select', 'Food 4 protein', 'Brisket');  // no weight: not in the plan
        await __gxTest.loadLocal(); __gxTest.renderPlan(); }""")
    pg.wait_for_function("document.querySelectorAll('#plan .stt li').length >= 3", timeout=5000)
    steps = pg.evaluate("[...document.querySelectorAll('#plan .stt li .stt-w')].map(e => e.textContent)")
    check(steps[:2] == ["Light the grill, pork shoulder on", "Poultry on"] and steps[-1] == "Serve" and "Brisket on" not in steps,
          f"serve together at {width}px: {steps}")
    line = pg.evaluate("__gxTest.serveLine(__gxTest.serveTogether(Date.now() + 36000e3, 60, 0, __gxTest.serveFoods()))")
    check(" pork shoulder on · " in line and " poultry on · " in line and line.endswith(" serve"), f"serve together as one line: {line!r}")
    check("each food should go on" in pg.inner_text("#plan"), "the plan says a notification comes for each food")
    wide = pg.evaluate("""() => [...document.querySelectorAll('#plan .stt *')].filter(e => e.getBoundingClientRect().right >
        document.getElementById('plan').getBoundingClientRect().right + 1).length""")
    check(wide == 0, f"the timeline fits the card at {width}px")
    local_json("/local/plan", {"serve_by": 0})
    pg.evaluate("async () => { await __gxTest.loadLocal(); __gxTest.renderPlan(); }")


def replay_and_picture(pg, width, shots):
    """Journal: replay a cook (curves, scrubber, play, events, compare) and share it as a picture (a PNG download here)."""
    pg.wait_for_selector("#journal [data-a=jreplay][data-id=a1b2c3d4]", state="attached", timeout=10000)
    pg.evaluate("document.querySelector('#journal [data-a=jreplay][data-id=a1b2c3d4]').click()")
    try:
        pg.wait_for_selector("#rp:not([hidden]) #rp-chart svg", timeout=8000)
    except Exception:
        check(False, f"replay opened at {width}px ({pg.inner_text('#toast')!r})")
        return
    check(pg.locator("#rp-chart svg path").count() >= 2, "replay: the pit and food curves are drawn")
    evs = pg.inner_text("#rp-evs")
    check(all(w in evs for w in ("Lid open 2 min", "Stall began (Food 1)", "Charcoal topped up to 85%", "Wrapped (Food 1)",
                                 "Program step 2", "Stall ended (Food 1)", "Off the grill (Food 1)")), f"replay: the events {evs!r}")
    check(pg.locator("#rp-chart .rp-mk").count() == 7, "replay: a marker for each event on the chart")
    pg.evaluate("() => { const r = document.getElementById('rp-pos'); r.value = 500; r.dispatchEvent(new Event('input', { bubbles: true })); }")
    rd = pg.inner_text("#rp-read")
    check("5 h 48 min in" in rd and "Pit 2" in rd and "Food 1 " in rd, f"replay: the scrubber shows the temperatures then ({rd!r})")
    pg.click("#rp-evs button:has-text('Wrapped')")
    check(pg.inner_text("#rp-read").startswith("6 h 00 min in"), f"replay: an event jumps there ({pg.inner_text('#rp-read')[:40]!r})")
    box = pg.locator("#rp-chart svg").bounding_box()
    pg.mouse.click(box["x"] + box["width"] * 0.25, box["y"] + box["height"] * 0.6)
    p1 = pg.evaluate("__gxTest.RP.state().pos")
    check(0.1 < p1 < 0.3, f"replay: a tap on the chart moves there ({p1:.2f})")
    pg.click("#rp-play")
    pg.wait_for_timeout(800)
    p2 = pg.evaluate("__gxTest.RP.state().pos")
    check(p2 > p1 and pg.inner_text("#rp-play") == "Pause", f"replay: Play moves on ({p1:.3f} -> {p2:.3f})")
    pg.click("#rp-play")
    check(pg.inner_text("#rp-play") == "Play", "replay: Pause stops it")
    pg.select_option("#rp-cmp", "b2c3d4e5")
    pg.wait_for_function("__gxTest.RP.state().cmp === 'b2c3d4e5'", timeout=5000)
    check(pg.locator("#rp-chart svg path[stroke-dasharray='6 5']").count() >= 2 and "Other " in pg.inner_text("#rp-read"),
          "replay: a second cook overlaid (dashed), with its temperature at that point")
    ow = pg.evaluate("(() => { const d = document.getElementById('rp'); return d.scrollWidth - d.clientWidth; })()")
    check(ow <= 1, f"replay: fits the screen at {width}px ({ow}px over)")
    if shots:
        pg.screenshot(path=os.path.join(shots, f"device-replay-{width}.png"))
    with pg.expect_download(timeout=15000) as dl:
        pg.click("#rp [data-rp=png]")
    data = open(dl.value.path(), "rb").read()
    check(png_size(data) == (1080, 1350) and len(data) > 20000 and dl.value.suggested_filename.endswith(".png"),
          f"the picture from the replay: a 1080 x 1350 PNG ({png_size(data)}, {len(data)} bytes, {dl.value.suggested_filename})")
    if shots:
        open(os.path.join(shots, f"device-cook-card-{width}.png"), "wb").write(data)
    pg.keyboard.press("Escape")
    check(pg.evaluate("document.getElementById('rp').hidden"), "replay: Escape closes it")
    # Share image straight from the journal (no Web Share here: a download).
    with pg.expect_download(timeout=15000) as dl:
        pg.evaluate("document.querySelector('#journal [data-a=jimg][data-id=b2c3d4e5]').click()")
    check(png_size(open(dl.value.path(), "rb").read()) == (1080, 1350), "Share image from the journal downloads the picture")
    # The picture follows the page's colours: its background is the card colour.
    bg = pg.evaluate("""async () => { const c = await __gxTest.replayCook('a1b2c3d4'), b = await __gxTest.RP.png(c), i = await createImageBitmap(b);
        const cv = document.createElement('canvas'); cv.width = i.width; cv.height = i.height; const x = cv.getContext('2d'); x.drawImage(i, 0, 0);
        return [...x.getImageData(20, 700, 1, 1).data].slice(0, 3).join(','); }""")
    check(bg == "255,255,255", f"the picture's background is the page's card colour ({bg})")


def _png(w, h):
    """A small valid PNG (solid colour) for the label photo."""
    import struct, zlib
    raw = b"".join(b"\x00" + bytes((200, 120, 80)) * w for _ in range(h))
    chunk = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)  # noqa: E731
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def _png_clear(w, h):
    """A PNG with a transparent border around an opaque middle (a cut-out grill photo)."""
    import struct, zlib
    rows = []
    for y in range(h):
        inside = h // 4 <= y < 3 * h // 4
        rows.append(b"\x00" + b"".join(bytes((40, 90, 160, 255)) if inside and w // 4 <= x < 3 * w // 4 else b"\0\0\0\0"
                                       for x in range(w)))
    chunk = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)  # noqa: E731
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(b"".join(rows))) + chunk(b"IEND", b""))


def other_sites():
    """Another website (its script in the owner's browser) can't read or change anything; the page's own requests
    (no Origin on reads, its own on posts, X-Smoker on every change) still work. Mirrors components/standalone."""
    print("-- other websites")

    def status(path, method="GET", headers=None):
        req = urllib.request.Request(BASE + urllib.parse.quote(path), method=method, headers=headers or {},
                                     data=b"" if method == "POST" else None)
        try:
            with urllib.request.urlopen(req, timeout=5) as r:
                return r.status
        except urllib.error.HTTPError as e:
            return e.code
    evil = {"Origin": "http://evil.example"}
    check(status("/button/Forget the grill/press", "POST") == 403, "a change without X-Smoker is refused (a form, an <img>)")
    check(status("/button/Forget the grill/press", "GET") == 403, "a REST action sent as GET without X-Smoker is refused")
    check(status("/switch/Turbo/turn_on", "POST", {**evil, "X-Smoker": "1"}) == 403, "another origin can't change things")
    check(status("/local/pin", "POST", {"Origin": "null", "X-Smoker": "1", "Content-Type": "application/json"}) == 403,
          'an opaque ("null") origin can\'t claim the first PIN')
    check(status("/local/status", "GET", evil) == 403, "another origin can't read /local/status")
    check(status("/sensor/Pit temperature", "GET", evil) == 403, "another origin can't read the entities")
    check(status("/local/status", "OPTIONS", {**evil, "Access-Control-Request-Method": "POST"}) == 403,
          "a CORS preflight from another origin is refused")
    check(status("/local/status") == 200 and status("/sensor/Pit temperature") == 200, "a plain visit still reads")
    own = {"Origin": BASE, "X-Smoker": "1"}
    check(status("/local/status", "GET", {"Origin": BASE}) == 200, "the page's own origin reads")
    check(status("/text/Grill photo URL/set", "POST", own) == 200, "the page's own origin changes things")


def pin_flow(browser):
    """The device page's PIN: set it, store a key (write-only), lock, refused changes, unlock."""
    print("-- PIN")
    ctx = browser.new_context(viewport={"width": 390, "height": 844})
    ctx.add_init_script("try { localStorage.getItem('smoker-mode') || localStorage.setItem('smoker-mode', 'advanced'); } catch (e) {}")  # Advanced (the checks below are for it); basic_mode() tests Basic
    offline(ctx)
    pg = ctx.new_page()
    src = open(os.path.join(ROOT, "firmware/device-ui/ui.js"), encoding="utf-8").read()  # (as run_page: the step editor below)
    pg.route(BASE + "/0.js", lambda r: r.fulfill(status=200, content_type="text/javascript", body=src + "\nwindow.__gxTest = { ents, render };\n"))
    errors = []
    pg.on("pageerror", lambda e: errors.append(str(e)))
    def setup(open_=True):  # Setup is a page of its own, opened from the section bar's last entry
        if pg.evaluate("document.documentElement.classList.contains('setup-view')") != open_:
            if open_:
                pg.click('#setupbtn')
            else:
                pg.click("[data-sect=setup] .sect-back")
            pg.wait_for_timeout(300)
        if open_:  # (Setup's groups fold; only Connection starts open: the checks below use every card)
            pg.evaluate("document.querySelectorAll('#s-setup details.sgrp').forEach(d => d.open = true)")

    pg.goto(BASE + "/")
    pg.wait_for_selector("#lock h3", state="attached", timeout=15000)
    check(pg.locator("#s-setup").is_hidden() and pg.locator("#s-food").is_visible(), "Setup isn't on the main page")
    setup()
    check(pg.locator("#s-setup").is_visible() and pg.locator("#s-food").is_hidden() and pg.locator(".sect-back").is_visible(),
          "Setup opens as a page of its own, with Back to the cook")
    sb = pg.evaluate("""() => { const st = document.getElementById('s-setup'), backs = [...document.querySelectorAll('button')].filter(b => /Back to the cook/.test(b.textContent));
        return [getComputedStyle(document.getElementById('secbar')).display, backs.length,
          backs.length === 1 && backs[0].compareDocumentPosition(st.querySelector('h2.sec')) === Node.DOCUMENT_POSITION_FOLLOWING]; }""")
    check(sb == ["none", 1, True], f"Setup hides the section bar and has one Back to the cook, at its top ({sb})")
    ot = pg.inner_text("#s-setup .setup-other") if pg.locator("#s-setup .setup-other").count() == 1 else ""
    check("Home Assistant" in ot and "charcoal" in ot, f"Setup says what is set in Home Assistant instead ({ot!r})")
    grp = pg.evaluate("[...document.querySelectorAll('#s-setup details.sgrp')].map(d => d.querySelector('summary').textContent.trim())")
    check(grp == ["Connection", "Grill photo", "Notifications and weather", "Cook data", "AI", "Safety", "Maintenance"], f"Setup's groups, in order ({grp})")
    check("not set" in pg.inner_text("#lock"), "a new controller asks for a PIN")
    pg.go_back()
    pg.wait_for_timeout(300)
    check(pg.locator("#s-setup").is_hidden() and pg.locator("#s-food").is_visible(), "the browser's back returns to the cook")
    check(pg.locator("#secbar").is_visible(), "the section bar is back after leaving Setup")
    # First run without Home Assistant: the Get started checklist (the stand-in reports Home Assistant connected).
    pg.goto(BASE + "/?start")
    pg.wait_for_selector("#lock h3", state="attached", timeout=15000)
    check(pg.locator("#s-start").is_visible() and "Protect this page" in pg.inner_text("#start"), "Get started shows without Home Assistant")
    check(pg.locator("#start [data-a=quickntfy]").count() == 1, "one-tap ntfy works without a PIN (the PIN is optional)")
    pg.click("#start [data-a=opencard][data-c=lock]")
    pg.wait_for_timeout(300)
    check(pg.locator("#lock").is_visible(), "Get started's 'Set it' opens Setup at the PIN")
    check(pg.locator("#notif details[data-k=ntfy]").count() == 1 and "Set a PIN" not in pg.inner_text("#s-setup"),
          "without a PIN nothing is locked: keys can be stored")
    check("Optional" in pg.inner_text("#lock"), "the PIN card says it's optional")
    # The grill photo, kept on the controller (shows without Home Assistant): uploaded here (shrunk first), shown on
    # the grill with the readings pinned on it, and in Setup.
    setup()  # (every group open)
    check("No photo yet" in pg.inner_text("#gphotoset"), "Setup › Grill photo: none yet, the drawing")
    pg.set_input_files("#gphotofile", files=[{"name": "grill.png", "mimeType": "image/png", "buffer": _png(1600, 1200)}])
    pg.wait_for_function("document.getElementById('toast').innerText.includes('Photo saved on the controller')", timeout=8000)
    check(True, "a grill photo is uploaded to the controller")
    pg.wait_for_function("(() => { const i = document.querySelector('#grillpic .gphoto img'); return !!i && i.src.startsWith('blob:') && i.naturalWidth > 0; })()", timeout=8000)
    gw = pg.evaluate("document.querySelector('#grillpic .gphoto img').naturalWidth")
    check(gw <= 960, f"the grill shows the controller's own photo, shrunk to at most 960 px ({gw})")
    check(pg.locator("#grillpic .gphoto .pin").count() >= 3, "the readings are pinned on it")
    check(pg.locator("#gphotoset img.gphoto-prev").count() == 1 and "Uploaded on this page" in pg.inner_text("#gphotoset"),
          "Setup shows it and where it came from")
    ph = urllib.request.urlopen(BASE + "/local/photo", timeout=5)
    check(ph.headers.get("X-Content-Type-Options") == "nosniff" and ph.headers.get_content_type() == "image/jpeg",
          "it's served as an image only (nosniff)")
    check(pg.locator("#s-setup details.sgrp[data-g=safety] #lock").count() == 1, "the PIN card is under Safety")
    pg.fill("#pin1", "123456")
    pg.fill("#pin2", "123456")
    pg.click("#lock [data-a=pinset]")
    pg.wait_for_timeout(500)
    check("not set" in pg.inner_text("#lock"), "an easy PIN (123456) is refused")
    pg.fill("#pin1", "482913")
    pg.fill("#pin2", "482913")
    pg.click("#lock [data-a=pinset]")
    pg.wait_for_function("document.querySelector('#lock').innerText.includes('unlocked')", timeout=5000)
    check(True, "PIN set: this browser is unlocked")
    setup(False)
    check("1 of 3" in pg.inner_text("#start"), f"Get started counts the grill, not the optional PIN: {pg.inner_text('#start')[:60]!r}")
    pg.click("#start [data-a=quickntfy]")
    pg.wait_for_function("document.querySelector('#start code')", timeout=5000)
    topic = pg.inner_text("#start code")
    check(topic.startswith("smoker-") and len(topic) == 19, f"one-tap ntfy: a long random topic, shown once ({topic})")
    check(json.loads(urllib.request.urlopen(BASE + "/local/status", timeout=5).read())["set"]["ntfy"], "the topic is stored")
    pg.click("#start [data-a=hidestart]")
    pg.goto(BASE + "/")
    pg.wait_for_selector("#lock h3", state="attached", timeout=15000)
    check(pg.locator("#s-start").is_hidden(), "Get started stays hidden once hidden (and with Home Assistant)")
    setup()
    # A key: saved, shown only as set, never read back.
    pg.click("#notif details[data-k=ntfy] summary")
    pg.fill("#sec-ntfy_topic", "smoker-test-topic-k3v9")
    pg.click("#notif [data-a=secret][data-k=ntfy_topic]")
    pg.wait_for_function("document.querySelector('#notif').innerText.includes('ntfy ✓')", timeout=5000)
    check("smoker-test-topic-k3v9" not in pg.content(), "the ntfy topic is never shown back")
    # Time zone from the browser: offsets and DST rules.
    pg.click("#place [data-a=tz]")
    pg.wait_for_timeout(500)
    tz = json.loads(urllib.request.urlopen(BASE + "/local/status", timeout=5).read())
    check(tz["tz"] is True, "time zone sent")
    # Lock: a change is refused (401) and the grill target doesn't move; anyone without the PIN is refused too.
    pg.click("#lock [data-a=logout]")
    pg.wait_for_function("document.querySelector('#lock').innerText.includes('locked')", timeout=5000)
    # Locked: the photo isn't shown or served (like its address before), until the page is unlocked.
    try:
        urllib.request.urlopen(BASE + "/local/photo", timeout=5)
        check(False, "locked: the photo was served without the PIN")
    except urllib.error.HTTPError as e:
        check(e.code == 401, f"locked: the photo needs the PIN ({e.code})")
    pg.wait_for_function("!document.querySelector('#grillpic .gphoto')", timeout=8000)
    check("Unlock this page" in pg.inner_text("#gphotoset"), "locked: Setup › Grill photo offers Unlock")
    # Basic's Setup hides the PIN card, but a locked page can still be unlocked there.
    setup(False)  # (the Basic/Advanced switch sits beside the Setup button, not on the Setup page)
    pg.click('#modesw button[data-mode="basic"]')
    pg.wait_for_timeout(300)
    setup()
    check(pg.locator("#lock").is_hidden() and pg.locator("#setbasic [data-a=unlock]").is_visible(),
          "Basic's Setup: a locked page offers Unlock")
    pg.click("#setbasic [data-a=unlock]")
    pg.wait_for_timeout(300)
    check(pg.locator("#pinsheet").is_visible(), "Basic's Setup: Unlock asks for the PIN")
    pg.click("#pinsheet [data-a=pinsheetclose]")
    setup(False)
    pg.click('#modesw button[data-mode="advanced"]')
    pg.wait_for_timeout(300)
    before = value("number", "Pit target")
    pg.locator("#hero [data-a=pit][data-d='1']").click()
    pg.wait_for_timeout(1500)
    check(value("number", "Pit target") == before, f"locked: pit + changed nothing ({before} -> {value('number', 'Pit target')})")
    check(pg.locator("#pinsheet").is_visible(), "locked: the page asks for the PIN right there")
    check("Smoker: Set the device page PIN" in pg.inner_text("#lock"), "a forgotten PIN: Home Assistant can set a new one")
    try:
        post("/number/Pit target/set", value="300")
        check(False, "a POST without the PIN was accepted")
    except urllib.error.HTTPError as e:
        check(e.code == 401, f"a POST without the PIN is refused ({e.code})")
    # Wrong then right PIN, in the panel.
    pg.fill("#pinsheet-in", "000000")
    pg.click("#pinsheet [data-a=pinsheetgo]")
    pg.wait_for_function("document.getElementById('pinsheet-msg').innerText.includes('Wrong')", timeout=5000)
    check(pg.locator("#pinsheet").is_visible(), "a wrong PIN doesn't unlock")
    pg.fill("#pinsheet-in", "482913")
    pg.click("#pinsheet [data-a=pinsheetgo]")
    pg.wait_for_function("document.getElementById('pinsheet').hidden", timeout=5000)
    check(True, "the right PIN unlocks from the panel")
    pg.wait_for_timeout(2600)
    pg.locator("#hero [data-a=pit][data-d='1']").click()
    check(wait(lambda: (value("number", "Pit target") or 0) > (before or 0), 10, "the new target"), "unlocked: pit + works")
    # Unlocked again: the photo is back; Remove takes two taps, then the drawing is back.
    pg.wait_for_function("!!document.querySelector('#grillpic .gphoto img')", timeout=8000)
    check(True, "unlocked: the grill photo shows again")
    setup()
    pg.click("#gphotoset [data-a=gphotodel]")
    check("Tap again" in pg.inner_text("#gphotoset"), "Remove asks for a second tap")
    pg.click("#gphotoset [data-a=gphotodel]")
    pg.wait_for_function("document.getElementById('toast').innerText.includes('Photo removed')", timeout=6000)
    pg.wait_for_function("!document.querySelector('#grillpic .gphoto') && !!document.querySelector('#grillpic svg')", timeout=8000)
    check(True, "removed: the drawing is back")
    # A photo with a transparent background stays transparent (WebP, not a JPEG on a white box).
    pg.set_input_files("#gphotofile", files=[{"name": "grill.png", "mimeType": "image/png", "buffer": _png_clear(1600, 1200)}])
    pg.wait_for_function("(() => { const i = document.querySelector('#grillpic .gphoto img'); return !!i && i.naturalWidth > 0; })()", timeout=8000)
    seen = pg.evaluate("""async () => { const i = document.querySelector('#grillpic .gphoto img');
        const type = (await (await fetch(i.src)).blob()).type;
        const c = document.createElement('canvas'); c.width = i.naturalWidth; c.height = i.naturalHeight;
        const x = c.getContext('2d'); x.drawImage(i, 0, 0);
        return [type, x.getImageData(2, 2, 1, 1).data[3], x.getImageData(c.width >> 1, c.height >> 1, 1, 1).data[3]]; }""")
    check(seen[0] in ("image/webp", "image/png") and seen[1] == 0 and seen[2] == 255,
          f"a transparent photo stays transparent ({seen})")
    pg.click("#gphotoset [data-a=gphotodel]")
    pg.click("#gphotoset [data-a=gphotodel]")
    pg.wait_for_function("!document.querySelector('#grillpic .gphoto') && !!document.querySelector('#grillpic svg')", timeout=8000)
    setup(False)
    # Stage 2: chart, plan, journal (stars, tags, notes), Open Pitmaster sharing.
    check(pg.locator("#chart svg path").count() >= 2, "the chart draws the history")
    pg.click("#s-chart [data-a=range][data-h='12']")
    pg.wait_for_timeout(400)
    check(pg.locator("#range [aria-pressed=true]").inner_text() == "12h", "chart range buttons")
    pg.click("#fuel [data-a=fuelmode][data-m=refill]")
    pg.click("#fuel [data-a=fuel][data-p='75']")
    pg.wait_for_timeout(400)
    check("Topped up to 75%" in pg.inner_text("#toast"), "charcoal logged from the controller's page")
    pg.fill("#servein", "18:00")
    pg.dispatch_event("#servein", "change")  # (saved as it changes: no Save button since 1.5.0)
    try:
        pg.wait_for_function("document.querySelector('#plan').innerText.includes('Light the grill by')", timeout=8000)
        check(True, "plan saved, light-by shown")
    except Exception:
        check(False, f"plan saved, light-by shown (toast {pg.inner_text('#toast')!r}; plan {pg.inner_text('#plan')[:200]!r})")
    # A rest change sends only the rest: Serve by is time-only, so re-sending it could move the serve time a day.
    if pg.locator("#restin").count():
        with pg.expect_request(lambda r: "/local/plan" in r.url and r.method == "POST", timeout=8000) as rq:
            pg.fill("#restin", "45")
            pg.dispatch_event("#restin", "change")
        body = json.loads(rq.value.post_data or "{}")
        check(body.get("rest_min") == 45 and "serve_by" not in body, f"a rest change keeps Serve by ({body})")
    pg.click('#secbar a[href="#s-journal"]')  # (folded during a cook: the simulated one may have started by now)
    pg.wait_for_timeout(600)
    pg.click("#journal [data-a=jrate][data-n='4']")
    pg.wait_for_timeout(400)
    pg.click("#journal [data-a=jtag][data-t='juicy']")
    pg.wait_for_timeout(400)
    j = json.loads(urllib.request.urlopen(BASE + "/local/journal", timeout=5).read())["entries"][0]
    check(j.get("rating") == 4 and j.get("tags") == ["juicy"], f"journal: stars and 'How was it?' saved ({j.get('rating')}, {j.get('tags')})")
    # The notes save themselves a moment after typing stops (no Save button).
    check(pg.locator("#journal [data-a=jnote]").count() == 0, "journal: no Save notes button")
    jid = j.get("id")
    pg.evaluate("id => { const d = document.querySelector('#jn-' + id); if (d) d.closest('details').open = true; }", jid)
    pg.fill(f"#jn-{jid}", "Bark set early")
    try:
        pg.wait_for_function("document.querySelector('.jns') && /Saved\./.test(document.querySelector('.jns').textContent)", timeout=6000)
    except Exception:
        pass
    j = json.loads(urllib.request.urlopen(BASE + "/local/journal", timeout=5).read())["entries"][0]
    check(j.get("notes") == "Bark set early", f"journal: notes saved as you type ({j.get('notes')!r})")
    # Remove this cook: a quiet link at the end of the entry; the first tap only arms it.
    n0 = len(json.loads(urllib.request.urlopen(BASE + "/local/journal", timeout=5).read())["entries"])
    pg.locator("#journal .je .jdel [data-a=jdel]").first.click()
    pg.wait_for_timeout(400)
    check(len(json.loads(urllib.request.urlopen(BASE + "/local/journal", timeout=5).read())["entries"]) == n0
          and "Tap again" in pg.locator("#journal .je .jdel").first.inner_text(), "Remove this cook needs a second tap")
    setup()  # (sharing is set up in Setup since 1.5.0, as on Home Assistant; the per-cook prompt stays in the journal)
    pg.click("#share [data-a=sharecfg][data-k=enabled]")
    setup(False)
    check(pg.locator("[data-sect=setup] .setup-back").count() == 0 and pg.locator("[data-sect=setup] .sect-back").count() == 1,
          "Setup has one Back to the cook (at its top, none at its foot)")
    pg.click('#secbar a[href="#s-journal"]')
    pg.wait_for_function("document.querySelector('#journal').innerText.includes('Share this cook')", timeout=5000)
    check("juicy" in pg.inner_text("#journal .sharebox"), "the share prompt shows the record in words")
    pg.click("#journal .sharebox [data-a=jshare]")
    pg.wait_for_function("document.querySelector('#journal').innerText.includes('shared')", timeout=5000)
    check(True, "shared from the controller's page")
    # The notification route menu saves (it used to be ignored: no data-n).
    setup()
    pg.select_option("#notif select[data-c=route]", "both")
    pg.wait_for_timeout(500)
    st = json.loads(urllib.request.urlopen(BASE + "/local/status", timeout=5).read())
    check(st["route"] == "both", f"notification route saved ({st['route']})")
    # Stage 3: the AI on the controller.
    check(pg.locator("#s-ai").count() == 1 and not pg.evaluate("document.getElementById('s-ai').hidden")
          and "Set up the AI with your own key" in pg.evaluate("document.getElementById('aiadv').textContent")
          and pg.locator("#aiadv [data-a=opencard][data-c=aisetup]").count() == 1,
          "before it's set up, the AI section says how (and opens Setup at the AI)")
    pg.select_option("#aisetup select[data-c=aiprov]", "claude")
    pg.wait_for_function("document.querySelector('#aisetup').innerText.includes('claude-opus-5-5')", timeout=5000)
    check(True, "AI provider picked; its default model shown")
    pg.fill("#sec-ai_key", "sk-test-not-a-real-key-123")
    pg.click("#aisetup [data-a=secret][data-k=ai_key]")
    pg.wait_for_function("!document.querySelector('#s-ai').classList.contains('x') && document.querySelector('#s-ai').hidden === false", timeout=5000)
    check("sk-test-not-a-real-key-123" not in pg.content(), "the AI key is never shown back")
    for path in ("/local/status", "/local/ai", "/local/settings"):
        with urllib.request.urlopen(BASE + path, timeout=5) as r:
            check("sk-test-not-a-real-key" not in r.read().decode("utf-8", "replace"), f"{path} never returns the AI key")
    with open(os.path.join(HERE, "webui-device.log"), encoding="utf-8", errors="replace") as f:
        check("sk-test-not-a-real-key" not in f.read(), "the AI key never reaches the controller's log")
    pg.click("#aisetup [data-a=aitest]")
    pg.wait_for_function("document.querySelector('#aisetup').innerText.includes('Working')", timeout=5000)
    check(True, "Test the key")
    setup(False)
    pg.click("#aiadv [data-a=aiadvise]")
    pg.wait_for_function("document.querySelector('#aiadv').innerText.includes('stall')", timeout=5000)
    check("Wrap" in pg.inner_text("#aiadv"), "the AI's second opinion is shown")
    try:  # the host build has no "Program" text (see program_editor()): the page is given one, for the step editor
        get("/text/Program")
    except Exception:
        pg.evaluate("""() => { __gxTest.ents['text/Program'] = { domain: 'text', name: 'Program', value: '', state: '', max_length: 255 };
            __gxTest.render(); }""")
    pg.click("#ctab-ai")
    pg.fill("#aiplanin", "9 lb pork shoulder for 6 pm")
    pg.click("#aiplan [data-a=aiplan]")
    pg.wait_for_function("document.querySelector('#aiplan [data-a=aiload]')", timeout=5000)
    # A new plan opens in the step editor (Build it yourself), not loaded yet.
    pg.wait_for_function("document.getElementById('ctab-build').getAttribute('aria-selected') === 'true' && document.querySelectorAll('#progedit .pe-step').length > 0", timeout=5000)
    check("AI's plan" in pg.inner_text("#progfrom"), "the AI's plan opens as stages in the step editor")
    pg.click("#progfrom [data-a=cooktab]")
    pg.click("#aiplan [data-a=aiedit]")
    check(pg.is_visible("#progedit") and pg.locator("#progedit .pe-step").count() > 0, "Edit the stages shows the AI's program as steps")
    pg.click("#ctab-ai")
    pg.click("#aiplan [data-a=aiload]")
    pg.wait_for_function("document.getElementById('toast').innerText.includes('Program loaded')", timeout=6000)
    check(True, "Plan with AI: Load as program reports the controller's answer")
    pg.wait_for_timeout(2700)  # let that toast go before the next check reads it
    png = _png(64, 48)
    pg.set_input_files("#aifile", files=[{"name": "label.png", "mimeType": "image/png", "buffer": png}])
    pg.wait_for_function("document.querySelector('#ailabel').innerText.includes('pork butt')", timeout=8000)
    check(True, "a label photo is read")
    if pg.locator("#ailabel [data-a=aiassign]").count():
        pg.click("#ailabel [data-a=aiassign]")
        pg.wait_for_timeout(400)
        check("Added" in pg.inner_text("#toast") and "pork butt" not in pg.inner_text("#ailabel"),
              "Add puts the label's food on a free food slot")
    # With a PIN set, using the AI needs no unlocking; its set-up and loading a plan as the program do.
    def local_post(path, body):
        req = urllib.request.Request(BASE + path, method="POST", data=json.dumps(body).encode(),
                                     headers={"X-Smoker": "1", "Content-Type": "application/json"})
        try:
            with urllib.request.urlopen(req, timeout=5) as r:
                return r.status
        except urllib.error.HTTPError as e:
            return e.code
    check(local_post("/local/ai/advise", {}) == 200, "locked: asking the AI still works")
    check(local_post("/local/ai/plan", {"request": "ribs for 5 pm"}) == 200, "locked: Plan with AI still works")
    check(local_post("/local/ai/load-program", {}) == 401, "locked: loading the AI's plan as the program needs the PIN")
    check(local_post("/local/ai/settings", {"auto": True}) == 401, "locked: AI set-up needs the PIN")
    check(local_post("/local/factory-reset", {}) == 401 and local_post("/local/factory-reset", {}) == 401,
          "locked: a factory reset needs the PIN")
    # The firmware update (no Home Assistant): shown under This controller, installed after a second tap.
    setup()
    pg.wait_for_function("document.querySelector('#dev').innerText.includes('0.2.99')", timeout=5000)
    check("Update available" in pg.inner_text("#dev"), "This controller offers the firmware update")
    pg.click("#dev [data-a=fwinstall]")
    pg.wait_for_timeout(200)
    check(get("/update/Firmware")["installs"] == 0 and "Tap again" in pg.inner_text("#dev"), "Install asks for a second tap")
    pg.click("#dev [data-a=fwinstall]")
    check(wait(lambda: get("/update/Firmware")["installs"] == 1, 5, "the install"), "the second tap installs the update")
    pg.wait_for_function("document.querySelector('#dev').innerText.includes('installing')", timeout=5000)
    check(True, "the page shows it installing")
    # Factory reset: under Safety (next to the PIN), with a warning; never one tap (the first arms it, red).
    resets = lambda: json.loads(urllib.request.urlopen(BASE + "/local/test/resets", timeout=5).read())["resets"]  # noqa: E731
    dev = pg.inner_text("#reset")
    check("Factory reset" in dev and "Erases everything" in dev, "Setup offers a factory reset, with a warning")
    check(pg.locator("#s-setup details.sgrp[data-g=safety] #reset #freset").count() == 1, "the factory reset is under Safety")
    pg.click("#reset [data-a=freset]")
    pg.wait_for_function("document.querySelector('#reset [data-a=freset]').classList.contains('arm')", timeout=5000)
    check(resets() == 0 and "Tap again" in pg.inner_text("#reset [data-a=freset]"), "one tap only arms the factory reset (red)")
    pg.click("#reset [data-a=freset]")
    pg.wait_for_function("document.getElementById('toast').innerText.includes('Erasing everything')", timeout=5000)
    check(resets() == 1 and "arm" not in pg.get_attribute("#reset [data-a=freset]", "class"),
          "the second tap within 10 s erases the controller")
    check(not errors, f"no page errors in the PIN flow {errors[:3]}")
    ctx.close()


LOAD_PROGRAM = """
import asyncio, sys
from aioesphomeapi import APIClient
async def main():
    c = APIClient("127.0.0.1", 6053, None)
    await c.connect(login=True)
    _, services = await c.list_entities_services()
    await c.execute_service({s.name: s for s in services}["load_program"], {"program": sys.argv[1]})
    await asyncio.sleep(0.5)
    await c.disconnect()
asyncio.run(main())
"""


def foods_flow(pg):
    """What's cooking lists foods, not slots: add one, name it, put a second probe in it, then remove it."""
    def until(cond, what, t=8):
        ok = wait(cond, t, what)
        check(ok, what)
        if not ok:
            print("    states:", {k: sval(*k.split(":")) for k in ("text:Food 2 name", "select:Food 2 protein", "number:Food 2 weight", "text:Food 1 name")},
                  "| toast:", pg.inner_text("#toast"), "| foods:", pg.inner_text("#ckfoods")[:300].replace("\n", " / "))
        return ok
    def change(sel, v):
        pg.fill(sel, str(v))
        pg.dispatch_event(sel, "change")
    pg.click("#ckfoods [data-fa=add]")
    pg.wait_for_selector("#fdn-1", timeout=5000)
    check(True, "Add food opens a new food on Food 1")
    change("#fdn-1", "Turkey")
    until(lambda: sval("text", "Food 1 name") == "Turkey", "the food's name goes to the controller (Food 1 name)")
    pg.select_option("#ckfoods select[data-ff=prof]", "Poultry")
    until(lambda: sval("select", "Food 1 protein") == "Poultry", "its cut too")
    change("#fdw-1", "12")
    until(lambda: (value("number", "Food 1 weight") or 0) == 12, "and its weight")
    pg.click("#ckfoods [data-fa=addprobe]")
    until(lambda: sval("text", "Food 2 name") == "Turkey" and sval("select", "Food 2 protein") == "Poultry"
          and (value("number", "Food 2 weight") or 0) == 12, "Add another probe puts Food 2 in the same food (name, cut, weight)")
    pg.wait_for_selector("#fds-2", timeout=5000)
    change("#fds-2", "thigh")
    until(lambda: sval("text", "Food 2 spot") == "thigh", "where the second probe is (Food 2 spot)")
    pg.click("#ckfoods [data-fa=done]")
    pg.wait_for_function("document.querySelectorAll('#ckfoods .fd:not(.fd-l)').length === 1 && document.querySelector('#ckfoods').innerText.includes('thigh')", timeout=5000)
    check(pg.inner_text("#ckfoods").count("Turkey") == 1, "one Turkey with both probes listed under it")
    pg.click("#ckfoods [data-fa=edit]")
    pg.click("#ckfoods [data-fa=dropprobe][data-n='2']")
    until(lambda: sval("text", "Food 2 name") == "" and sval("select", "Food 2 protein") == "Auto", "Remove takes a probe out of the food")
    pg.click("#ckfoods [data-fa=remove]")
    until(lambda: sval("text", "Food 1 name") == "" and sval("select", "Food 1 protein") == "Auto" and not (value("number", "Food 1 weight") or 0),
          "Remove this food clears it")
    pg.wait_for_function("document.querySelector('#ckfoods').innerText.includes('Nothing added yet')", timeout=5000)
    check(True, "and the list is empty again")


def program_editor(pg, width, shots):
    """Build a 2-step program in the step editor, load it, and the controller takes it.

    core.yaml loads programs through its "Program" text (POST /text/Program/set). The host build
    (tests/host-bridge.yaml) has no such text, so the page gets a stand-in entity, the request is caught here and
    the text goes to the device's load_program action; the device's own Program status/error are then checked.
    """
    real = True
    try:
        get("/text/Program")
    except Exception:
        real = False
    sent = []
    if not real:
        pg.evaluate("""() => { __gxTest.ents['text/Program'] = { domain: 'text', name: 'Program', value: '', state: '', max_length: 255 };
            __gxTest.render(); }""")

        def catch(r):
            q = urllib.parse.parse_qs(urllib.parse.urlparse(r.request.url).query)
            sent.append(q.get("value", [""])[0])
            r.fulfill(status=200, body="")
        pg.route(BASE + "/text/Program/set*", catch)
    pg.wait_for_selector("#ctab-build", timeout=10000)
    if pg.is_visible("#progchg") and not pg.is_visible("#cookform"):  # a program runs: the builder is folded
        pg.click("#progchg")
    pg.click("#ctab-build")  # Cook → Program → Build it yourself
    if pg.evaluate("innerWidth <= 560"):
        check(pg.evaluate("!document.getElementById('progadj').open"), "on a phone the step editor starts folded (a preset, then Start)")
    pg.evaluate("document.getElementById('progadj').open = true")
    if pg.locator("#progedit #pe-simple").count():  # the AI's plan left it on the steps: the simple form
        pg.click("#pe-simple")
    pg.wait_for_selector("#progedit #ps-cut", timeout=10000)
    pg.select_option("#ps-cut", "chicken")
    check("name: Whole chicken; pit 325 until food1 >= 165" in pg.evaluate("document.querySelector('#progedit .pe-pre').textContent"), "the simple form fills in a whole chicken")
    pg.click("#pe-advanced")
    pg.wait_for_selector("#progedit #pe-addstep", timeout=10000)
    while pg.locator("#progedit .pe-step").count():  # start from an empty program
        pg.locator("#progedit [data-pe-act=del-step]").first.click()
    pg.fill("#pe-name", "Web cook")
    pg.click("#pe-addstep")
    pg.fill("#pe-s0-temp", "260")
    pg.fill("#pe-s0-c0-v", "110")
    pg.click("#pe-addstep")
    pg.select_option("#pe-s1-kind", "hold")
    pg.fill("#pe-s1-temp", "200")
    pg.fill("#pe-s1-note", "Done - rest it")
    pg.evaluate("document.activeElement.blur()")
    want = 'name: Web cook; pit 260 until food1 >= 110; hold 200 notify "Done - rest it"'
    got = pg.evaluate("__gxTest.progEd.text()")
    check(got == want, f"step editor builds the program ({got!r})")
    check(pg.locator("#progedit .pe-errs").count() == 0 and not pg.is_disabled("#pe-load"), "the program is valid and can be loaded")
    if shots and width < 600:
        pg.evaluate("document.querySelector('#progedit details.pe-prev').open = true")
        os.makedirs(EDITOR_SHOTS or shots, exist_ok=True)
        pg.evaluate("document.getElementById('secbar').style.position = 'static'")  # the sticky bar would cover the card
        pg.locator("#prog").screenshot(path=os.path.join(EDITOR_SHOTS or shots, "device-editor-phone-light.png"))
        pg.evaluate("document.getElementById('secbar').style.position = ''")
    pg.click("#pe-load")
    if real:
        ok = wait(lambda: get("/text/Program")["value"] == want, 10, "the Program text")
        check(ok, "Load set the Program text on the device")
    else:
        wait(lambda: sent, 5, "the Program text request")
        check(sent == [want], f"Load sends the program as the Program text ({sent})")
        if sent:
            subprocess.run([os.environ.get("ESPHOME_PYTHON", sys.executable), "-c", LOAD_PROGRAM, sent[0]], timeout=30, check=False)
            pg.evaluate("t => { const e = __gxTest.ents['text/Program']; e.value = e.state = t; __gxTest.render(); }", sent[0])
    status = lambda: get("/text_sensor/Program status").get("value") or ""
    err = lambda: get("/text_sensor/Program error").get("value")
    ok = wait(lambda: "Ready: Web cook (2 steps)" in status() and not err(), 10, "the device's program status")
    check(ok, f"the device took the program (status {status()!r}, error {err()!r})")
    ok = wait(lambda: "Ready: Web cook (2 steps)" in pg.inner_text("#progstat"), 10, "the page's program status")
    check(ok, f"the page shows the device's program status ({pg.inner_text('#progstat')[:80]!r})")
    check("controller's program" in pg.inner_text("#progedit .pe-load"), "the editor shows it as the controller's program")
    # The controller's own error is shown (a program it refuses).
    if not real:
        subprocess.run([os.environ.get("ESPHOME_PYTHON", sys.executable), "-c", LOAD_PROGRAM, "pit 250 until food9 >= 160"], timeout=30, check=False)
        ok = wait(lambda: "food9" in pg.inner_text("#progstat"), 10, "the device's program error on the page")
        check(ok, "the device's Program error shows in the program card")


def no_classic(browser):
    """?classic used to load ESPHome's stock page from oi.esphome.io into this origin (where the session token is)."""
    print("-- no ?classic")
    ctx = browser.new_context()
    ctx.add_init_script("try { localStorage.getItem('smoker-mode') || localStorage.setItem('smoker-mode', 'advanced'); } catch (e) {}")  # Advanced (the checks below are for it); basic_mode() tests Basic
    asked = []

    def route(r):
        if r.request.url.startswith(BASE):
            r.continue_()
        else:
            asked.append(r.request.url)
            r.abort()

    ctx.route("**/*", route)
    pg = ctx.new_page()
    pg.goto(BASE + "/?classic")
    pg.wait_for_selector(".wrap", timeout=10000)
    check(not asked, f"?classic loads nothing from other sites {asked[:2]}")
    check(pg.locator(".wrap").count() == 1, "?classic shows the smoker page")
    ctx.close()

if __name__ == "__main__":
    main()
