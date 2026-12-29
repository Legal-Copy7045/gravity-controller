#!/usr/bin/env python3
"""Two units on one grill (components/peer, docs/two-units.md), end to end on this machine.

A "garage controller" (prefers to hold the grill) and a "screen box", each a native build of tests/host-pair.yaml,
with tools/fake_grill.py as the grill (it serves one connection at a time, like the real grill's Bluetooth):
they find each other, pair with one action on the box, the box reads the grill through the garage unit and its
commands reach the grill; the garage unit dies and the box takes the grill over; it comes back and gets the grill
back; then the box forgets the pairing. Last, with nothing found on the network (as when mDNS doesn't get through),
the box is given the garage unit's address, pairs with it, and finds it again after a restart from the address it
remembers.

    esphome -s unit garage compile tests/host-pair.yaml
    esphome -s unit box -s unit_name "Screen box" -s api_port 6262 -s peer_port 16982 -s other_port 16981 \
        -s prefer false compile tests/host-pair.yaml
    python3 tests/e2e_pair.py
"""

import asyncio
import os
import re
import subprocess
import sys
import tempfile
import time

from aioesphomeapi import APIClient

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
GRILL_PORT = "13391"
UNITS = {
    "garage": {"api": 6261, "program": f"{HERE}/.esphome/build/pair-garage/.pioenvs/pair-garage/program"},
    "box": {"api": 6262, "program": f"{HERE}/.esphome/build/pair-box/.pioenvs/pair-box/program"},
}
failures = []


GARAGE_PEER_PORT, BOX_PEER_PORT = 16981, 16982


def check(cond, msg):
    print(("  ok   " if cond else "  FAIL ") + msg)
    if not cond:
        failures.append(msg)


class Unit:
    def __init__(self, name):
        self.name = name
        self.cfg = UNITS[name]
        self.prefs = tempfile.mkdtemp(prefix=f"smoker-pair-{name}-")
        self.log_path = os.path.join(HERE, f"e2e-pair-{name}.log")
        self.proc = None
        self.mark = 0

    def start(self, no_fixed=False):
        self.mark = self.size()
        log = open(self.log_path, "a")
        env = dict(os.environ, ESPHOME_PREFDIR=self.prefs)
        if no_fixed:  # nothing to find but a typed address (as with mDNS blocked on the network)
            env["PAIR_NO_FIXED"] = "1"
        self.proc = subprocess.Popen([self.cfg["program"]], stdout=log, stderr=subprocess.STDOUT, env=env)

    def stop(self):
        if self.proc and self.proc.poll() is None:
            self.proc.terminate()
            try:
                self.proc.wait(5)
            except subprocess.TimeoutExpired:
                self.proc.kill()

    def size(self):
        return os.path.getsize(self.log_path) if os.path.exists(self.log_path) else 0

    def text(self):
        with open(self.log_path, errors="replace") as f:
            f.seek(self.mark)
            return re.sub(r"\x1b\[[0-9;]*m", "", f.read())

    def since_now(self):
        self.mark = self.size()

    async def action(self, action_name, **args):
        c = APIClient("127.0.0.1", self.cfg["api"], None)
        await c.connect(login=True)
        _, services = await c.list_entities_services()
        s = next(x for x in services if x.name == action_name)
        r = c.execute_service(s, args)
        if asyncio.iscoroutine(r):
            await r
        await asyncio.sleep(0.3)
        await c.disconnect()


async def ask_to_pair(unit):
    """Pair on the unit with the first unit it has found. Right after a refused request the other unit can drop out of
    its list for a moment (it's found again within a couple of seconds), or a new request may have to wait a few
    seconds: try again for up to ~15 s, as a person tapping Pair again would."""
    for _ in range(8):
        unit.since_now()
        await unit.action("pair_first")
        if await wait_log(unit, r"pair -> \[\]", 2):
            return True
        await asyncio.sleep(1)
    return False


async def wait_log(unit, pattern, timeout):
    t0 = time.monotonic()
    while time.monotonic() - t0 < timeout:
        if re.search(pattern, unit.text()):
            return True
        await asyncio.sleep(0.25)
    return False


def grill_log():
    with open(os.path.join(HERE, "e2e-pair-grill.log"), errors="replace") as f:
        return f.read()


async def read_frame(reader):
    n = await reader.readexactly(2)
    return await reader.readexactly(n[0] | n[1] << 8)


async def impostor_request(claim_port, target_port):
    """A device on the network that copies a unit's id and name (from that unit's own hello) and sends a pairing
    request in its name to another unit. Returns what came back (b'' if the connection was closed)."""
    r, w = await asyncio.open_connection("127.0.0.1", claim_port)
    hello = await asyncio.wait_for(read_frame(r), 5)
    w.close()
    their_id, their_name = hello[2:10], hello[35:]
    r, w = await asyncio.open_connection("127.0.0.1", target_port)
    await asyncio.wait_for(read_frame(r), 5)  # the target's hello
    body = b"H\x01" + their_id + os.urandom(16) + bytes(8) + b"\x00" + their_name
    w.write(len(body).to_bytes(2, "little") + body)
    a = b"A" + os.urandom(32)
    w.write(len(a).to_bytes(2, "little") + a)
    await w.drain()
    got = b""
    try:
        while True:
            f = await asyncio.wait_for(read_frame(r), 3)
            if f[:1] != b"p":
                got = f
                break
    except (asyncio.IncompleteReadError, ConnectionError, asyncio.TimeoutError):
        pass
    w.close()
    return got


async def main():
    for u in UNITS.values():
        if not os.path.exists(u["program"]):
            sys.exit(f"build it first: {u['program']} (see the top of this file)")
    for n in ("garage", "box", "grill"):
        p = os.path.join(HERE, f"e2e-pair-{n}.log")
        if os.path.exists(p):
            os.remove(p)
    glog = open(os.path.join(HERE, "e2e-pair-grill.log"), "w")
    grill = subprocess.Popen([sys.executable, "-u", os.path.join(ROOT, "tools/fake_grill.py"), "--port", GRILL_PORT,
                              "--bind", "127.0.0.1"], stdout=glog, stderr=subprocess.STDOUT)
    garage, box = Unit("garage"), Unit("box")
    try:
        await asyncio.sleep(1)
        garage.start()
        check(await wait_log(garage, r"Active link: wifi", 20), "alone, the garage unit connects to the grill")
        box.start()
        print("Finding each other")
        check(await wait_log(garage, r"Found Screen box on the network", 20), "the garage unit finds the box")
        check(await wait_log(box, r"Found Garage controller on the network", 20), "the box finds the garage unit")

        await garage.action("set_food_name", name="Garage food")
        await box.action("set_food_name", name="Box food")

        print("Pairing refused (Pair on the box, Refuse on the garage unit)")
        box.since_now()
        garage.since_now()
        await ask_to_pair(box)
        check(await wait_log(garage, r"Pairing request from Screen box · code \d{6}", 10),
              "the garage unit shows the request with a code")
        check(await wait_log(box, r"Pairing with Garage controller · code \d{6}", 10), "the box shows a code too")
        await asyncio.sleep(1)
        check("Paired with" not in garage.text() + box.text(), "nothing is paired before Allow")
        await garage.action("answer_first", allow=False)
        check(await wait_log(box, r"Couldn't pair with Garage controller: refused", 10), "the box hears it was refused")
        check("Paired with" not in garage.text() + box.text(), "a refused request pairs nothing")

        print("A second request in the box's name while the real one waits: both refused")
        await asyncio.sleep(3.5)  # one request every few seconds
        box.since_now()
        garage.since_now()
        await ask_to_pair(box)
        check(await wait_log(garage, r"Pairing request from Screen box · code \d{6}", 10), "the real request waits")
        await impostor_request(BOX_PEER_PORT, GARAGE_PEER_PORT)
        check(await wait_log(garage, r"Two pairing requests said they were Screen box: both refused", 10),
              "the garage unit refuses both requests in one name")
        check(await wait_log(box, r"Couldn't pair with Garage controller: two requests came", 10),
              "the box hears why")
        check("Paired with" not in garage.text() + box.text(), "neither is paired")
        box.since_now()
        check(await wait_log(box, r"Found Garage controller on the network", 30), "the box finds the garage unit again")

        print("Pairing (Pair on the box, Allow on the garage unit, same code on both)")
        await asyncio.sleep(3.5)  # one request every few seconds
        box.since_now()
        garage.since_now()
        await ask_to_pair(box)
        check(await wait_log(garage, r"Pairing request from Screen box · code \d{6}", 10), "the request comes again")
        await wait_log(box, r"Pairing with Garage controller · code \d{6}", 10)
        cg = re.search(r"Pairing request from Screen box · code (\d{6})", garage.text())
        cb = re.search(r"Pairing with Garage controller · code (\d{6})", box.text())
        check(cg is not None and cb is not None and cg.group(1) == cb.group(1), "both units show the same code")
        await garage.action("answer_first", allow=True)
        check(await wait_log(box, r"Paired with Garage controller", 10), "the box is paired")
        check(await wait_log(garage, r"Paired with Screen box", 10), "the garage unit is paired")
        check(await wait_log(box, r"Active link: paired unit", 10), "the box reads the grill through the garage unit")
        check(await wait_log(box, r"SYNCTEST food name \[Garage food\]", 10), "the box takes the garage unit's cook on pairing")
        check("SYNCTEST food name" not in garage.text(), "the garage unit keeps its own")

        print("A command from the box reaches the grill")
        await box.action("set_pit", target=255.0)
        await asyncio.sleep(3)
        check("set target id 0x00 = 255 F" in grill_log(), "the grill got the box's pit target")
        check(await wait_log(box, r"Grill accepted pit target 255", 10), "the box sees the grill take it")

        print("The cook is the same on both")
        garage.since_now()
        await box.action("set_food_name", name="Brisket")
        check(await wait_log(garage, r"SYNCTEST food name \[Brisket\]", 5), "a food named on the box shows on the garage unit")
        box.since_now()
        await garage.action("set_food_name", name="Pork butt")
        check(await wait_log(box, r"SYNCTEST food name \[Pork butt\]", 5), "and the other way")
        garage.since_now()
        box.since_now()
        await box.action("load_program", program="name: Pair test; pit 250 until after 10h")
        await box.action("start_program")
        check(await wait_log(box, r"SYNCTEST program state \[Running\]", 5), "the box runs the program")
        check(await wait_log(garage, r"SYNCTEST program state \[Running\]", 5), "so does the garage unit")
        await asyncio.sleep(3)
        check("set target id 0x00 = 250 F" in grill_log(), "the unit holding the grill set the program's pit")
        check("NOTIFY" not in box.text(), "the unit following sends no notifications")

        print("The garage unit goes away: the box takes the grill")
        box.since_now()
        garage.stop()
        check(await wait_log(box, r"This unit may connect to the grill", 15), "the box may connect")
        check(await wait_log(box, r"Active link: wifi", 20), "the box holds the grill itself")
        check("SYNCTEST program state" not in box.text(), "the program carries on on the box")
        box.since_now()
        await box.action("set_food_name", name="Ribs")

        print("The garage unit comes back: it follows, then gets the grill back")
        box.since_now()
        garage.start()
        check(await wait_log(garage, r"Connected to Screen box", 20), "the paired units reconnect (no new pairing)")
        check(await wait_log(garage, r"SYNCTEST food name \[Ribs\]", 20), "a change made while apart reaches it")
        check(await wait_log(garage, r"SYNCTEST program state \[Running\]", 20), "it is running the same program")
        check(await wait_log(garage, r"Active link: paired unit", 20), "the garage unit reads through the box at first")
        check(await wait_log(box, r"Handing the grill to Garage controller", 90), "the box hands the grill back")
        check(await wait_log(garage, r"Active link: wifi", 30), "the garage unit holds the grill again")

        print("Stopping on either stops both")
        box.since_now()
        await garage.action("stop_program")
        check(await wait_log(box, r"SYNCTEST program state \[Idle\]", 5), "the box stops too")

        print("Forgetting the pairing")
        box.since_now()
        garage.since_now()
        await box.action("forget")
        check(await wait_log(garage, r"Screen box forgot the pairing", 10), "the garage unit forgets it too")
        check(await wait_log(box, r"Pairing forgotten", 5), "the box forgot it")

        print("Nothing found on the network: the garage unit's address typed on the box")
        garage.stop()
        box.stop()
        await asyncio.sleep(1)
        garage.start(no_fixed=True)
        box.start(no_fixed=True)
        check(await wait_log(box, r"no fixed hosts", 10), "the box starts with nothing to look at")
        await asyncio.sleep(12)
        box.since_now()
        await box.action("log_status")
        check(await wait_log(box, r"status \[Not paired · no other unit found\. If it's on, type its address", 5),
              "the box says nothing was found and what to do")
        check("Found Garage controller" not in box.text(), "and finds nothing by itself")
        box.since_now()
        await box.action("typed_address", address="8.8.8.8")
        check(await wait_log(box, r"typed -> \[type the other unit's IPv4 address", 5),
              "an address outside the home network is refused")
        await box.action("typed_address", address="garage.example")
        check(await wait_log(box, r"typed -> \[type the other unit's IPv4", 5), "so is a name")
        box.since_now()
        await box.action("typed_address", address="127.0.0.1")
        check(await wait_log(box, r"typed -> \[\]", 5), "the garage unit's address is taken")
        check(await wait_log(box, r"Found Garage controller on the network", 15), "the box finds it there")
        check(await wait_log(garage, r"Found Screen box on the network", 15), "and the garage unit sees the box")
        await asyncio.sleep(3.5)
        box.since_now()
        garage.since_now()
        await ask_to_pair(box)
        check(await wait_log(garage, r"Pairing request from Screen box · code \d{6}", 10),
              "Pair works the same (code and Allow on the garage unit)")
        await garage.action("answer_first", allow=True)
        check(await wait_log(box, r"Paired with Garage controller", 10), "the box is paired by address")
        check(await wait_log(box, r"Garage controller is at 127\.0\.0\.1", 10), "and remembers where it was")

        print("The box restarts: it looks at the address it remembers")
        box.since_now()
        await box.action("typed_address", address="")
        check(await wait_log(box, r"No typed address", 5), "the typed address can be cleared")
        box.stop()
        await asyncio.sleep(1)
        box.start(no_fixed=True)
        check(await wait_log(box, r"Connected to Garage controller", 25), "the box reconnects with no discovery")
        box.since_now()
        await box.action("forget")
        check(await wait_log(box, r"Pairing forgotten", 5), "and forgets it again")
    finally:
        garage.stop()
        box.stop()
        grill.terminate()
    print(f"\n{'FAILED: ' + str(len(failures)) if failures else 'all paired-unit checks passed'}")
    sys.exit(1 if failures else 0)


asyncio.run(main())
