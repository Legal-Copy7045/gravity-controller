"""The simulated Gravity 980 stock controller: the model shared by tools/fake_grill.py and the test grill.

Plain Python (no Home Assistant imports), so tools/fake_grill.py loads this file directly and the integration's
test grill (test_grill.py) runs the same model: one copy of the frames, the commands and the heat model.

* Status frame: 16 bytes, big-endian: pit, pit target, 0x10, 0, food 1, food 1 target, food 2, food 2 target, fan
  byte (bit 4 = on), flag byte (bit 0 = lid open, bit 4 = turbo). An unplugged probe reads 1000, no target 4096.
* Command: 4 bytes `FF <id> <hi> <lo>`: id 0 pit target, 2 food 1 target, 3 food 2 target, 4 the grill's flags (four
  hex digits, F = leave alone, one flag at a time: power, turbo). Ids 1 and 5 are known to crash the real grill's
  Wi-Fi: logged as dangerous, never acted on.
* The pit follows its target with some lag (plus a steady bias and a slow wobble); food warms with a two-node
  (surface, core) heat model with an evaporative stall (same model as tests/test_core.cpp).
* For tests: an idle grill (drops target writes), a pit held at a value, a lid, the charcoal running out and the
  fire going out (the pit falls towards the air temperature), and scheduled changes (`events`, in simulated hours)
  for the scenarios.
"""

from __future__ import annotations

import math
import struct
import threading

ABSENT = 1000
NO_TARGET = 4096
FRAME_LEN = 16
AIR_F = 70.0  # the air around the grill
# How fast the pit falls towards the air (per simulated hour, as in the pit's approach to its target).
FALL_FUEL_OUT = 0.8   # the hopper ran dry: the last coals burn down
FALL_FIRE_OUT = 2.5   # the fire went out: the pit cools quickly
FALL_LID_OPEN = 6.0   # lid open: heat pours out (towards the air) while it's up


def f2c(f: float) -> float:
    return (f - 32) * 5 / 9


def c2f(c: float) -> float:
    return c * 9 / 5 + 32


def _food(f: float | None = 40.0, rate: float = 1.0, moist: float = 1.0) -> dict:
    """A probe's food: its temperature (°F, None = unplugged), how fast it heats (a smaller piece > 1) and its
    moisture (the stall: 1 = a big fatty cut, lower = little stall)."""
    if f is None:
        return dict(core=0.0, surf=0.0, moist=0.0, present=False, rate=rate)
    return dict(core=f2c(f), surf=f2c(f), moist=moist, present=True, rate=rate)


class Grill:
    """One simulated Gravity 980. Thread-safe (the tool runs it from threads; the integration from its event loop)."""

    def __init__(self, pit_bias: float = 0.0, idle: bool = False, log=print):
        self.pit_bias = pit_bias  # steady pit offset in C (negative = a cold day)
        self.idle = idle          # drop target writes, like an idle grill
        self.log = log
        self.lock = threading.Lock()
        self.reset()

    def reset(self) -> None:
        with self.lock:
            self.pit_f = AIR_F
            self.pit_c = f2c(AIR_F)
            self.targets = {0: 225, 2: 203, 3: NO_TARGET}
            self.food = [_food(40.0), _food(None)]
            self.door = False
            self.on = True       # byte 14 bit 4 (cleared by power off, FF 04 0F FF)
            self.turbo = False   # byte 15 bit 4 (FF 04 FF 1F / FF 04 FF 0F)
            self.sim_h = 0.0
            self.silent = False  # connected, but no frames
            self.drop = False    # close the connection once
            self.pit_override = None  # hold the pit at this °F (a runaway, a dip)
            self.fuel_out = False
            self.fire_out = False
            self.events: list[tuple[float, dict]] = []  # (simulated hour, changes) for the scenarios

    # ---- the heat model
    def step(self, dt_h: float) -> None:
        due = []
        with self.lock:
            sp = self.targets[0] if self.targets[0] != NO_TARGET else 70
            sp_c = f2c(sp) + self.pit_bias
            fall = (FALL_LID_OPEN if self.door else 0) or (FALL_FIRE_OUT if self.fire_out else 0) or \
                (FALL_FUEL_OUT if self.fuel_out else 0)
            if fall:
                # No fire (or the heat escaping): the pit falls towards the air, whatever its target.
                self.pit_c += (f2c(AIR_F) - self.pit_c) * min(1.0, dt_h * fall)
            else:
                # Pit: first-order approach to setpoint (+ steady bias); the displayed value adds a slow wobble.
                self.pit_c += (sp_c - self.pit_c) * min(1.0, dt_h * 2.0)
            self.pit_f = c2f(self.pit_c) + 3 * math.sin(self.sim_h * 3)
            if self.pit_override is not None:
                self.pit_f = float(self.pit_override)
                self.pit_c = f2c(self.pit_f)
            pit_c = self.pit_c
            for f in self.food:
                if not f["present"]:
                    continue
                k = dt_h * f.get("rate", 1.0)  # a smaller piece (rate > 1) heats faster
                e = 0
                if f["moist"] > 0 and f["surf"] > 63:
                    act = min(1, (f["surf"] - 63) / 8)
                    e = 100 * act * math.sqrt(f["moist"])
                    f["moist"] = max(0, f["moist"] - 0.18 * act * k)
                ds = 1.2 * (pit_c - f["surf"]) - e - 0.48 * (f["surf"] - f["core"])
                dc = 0.64 * (f["surf"] - f["core"])
                f["surf"] += ds * k
                f["core"] += dc * k
            self.sim_h += dt_h
            while self.events and self.events[0][0] <= self.sim_h:
                due.append(self.events.pop(0)[1])
        for changes in due:
            self.apply(changes)

    # ---- the wire
    def frame(self) -> bytes:
        with self.lock:
            f1 = int(round(c2f(self.food[0]["core"]))) if self.food[0]["present"] else ABSENT
            f2 = int(round(c2f(self.food[1]["core"]))) if self.food[1]["present"] else ABSENT
            fan = 0x10 if self.on else 0
            flags = (0x01 if self.door else 0) | (0x10 if self.turbo else 0)
            pit = max(0, int(round(self.pit_f)))
            return struct.pack(">HHBBHHHHBB", pit, self.targets[0], 0x10, 0, f1, self.targets[2], f2,
                               self.targets[3], fan, flags)

    def command(self, data: bytes) -> str:
        """One 4-byte command from the controller. Returns what was done (for the log and the test grill's list)."""
        if len(data) != 4 or data[0] != 0xFF:
            return self._said(f"ignoring unknown command {bytes(data).hex(' ')}")
        cid, val = data[1], (data[2] << 8) | data[3]
        if cid == 0x04:
            # The grill's flags (the Char-Griller app): four hex digits, F = leave alone; one flag at a time.
            digits = [(val >> s) & 0xF for s in (12, 8, 4, 0)]
            if sum(d != 0xF for d in digits) != 1 or any(d not in (0, 1, 0xF) for d in digits):
                return self._said(f"!!! DANGEROUS command id 0x04 value {val:#06x} (more than one flag) - the real grill may crash")
            with self.lock:
                if digits[0] != 0xF:
                    self.on = bool(digits[0])
                    return self._said(f"power {'on' if self.on else 'off'}")
                if digits[2] != 0xF:
                    self.turbo = bool(digits[2])
                    return self._said(f"turbo {'on' if self.turbo else 'off'}")
            return self._said(f"flag command {val:#06x}")
        if cid in (0x01, 0x05):
            return self._said(f"!!! DANGEROUS command id {cid:#04x} received - the real grill may crash its Wi-Fi")
        if self.idle:
            return self._said(f"idle: dropping command {bytes(data).hex(' ')}")
        if cid in self.targets:
            with self.lock:
                self.targets[cid] = val
            return self._said(f"set target id {cid:#04x} = {val} F")
        return self._said(f"unknown command id {cid:#04x} value {val}")

    def _said(self, msg: str) -> str:
        if self.log:
            self.log(f"  {msg}")
        return msg

    # ---- changes (the tool's control socket, the test grill's controls, the scenarios' events)
    def apply(self, cmd: dict) -> None:
        with self.lock:
            if "idle" in cmd:
                self.idle = bool(cmd["idle"])
            if "silent" in cmd:
                self.silent = bool(cmd["silent"])
            if cmd.get("drop"):
                self.drop = True
            for i in (1, 2):
                k = f"food{i}_f"
                if k in cmd:
                    f = self.food[i - 1]
                    if cmd[k] is None:
                        f["present"] = False
                    else:
                        f["core"] = f["surf"] = f2c(float(cmd[k]))
                        if not f["present"]:
                            f["moist"] = 1.0
                        f["present"] = True
            if "on" in cmd:
                self.on = bool(cmd["on"])  # its own power button (targets kept)
            if "door" in cmd:
                self.door = bool(cmd["door"])
            if "pit_f" in cmd:
                self.pit_override = None if cmd["pit_f"] is None else float(cmd["pit_f"])
            if "fuel_out" in cmd:
                self.fuel_out = bool(cmd["fuel_out"])
            if "fire_out" in cmd:
                self.fire_out = bool(cmd["fire_out"])
            if "targets" in cmd:
                for k, v in cmd["targets"].items():
                    if int(k) in self.targets:
                        self.targets[int(k)] = int(v)

    def snapshot(self) -> dict:
        """What the grill reads now (°F, rounded), for the test grill's card."""
        with self.lock:
            def food(f):
                return round(c2f(f["core"]), 1) if f["present"] else None

            def tgt(v):
                return None if v == NO_TARGET else v

            return {"pit_f": round(self.pit_f, 1), "pit_target_f": tgt(self.targets[0]),
                    "food1_f": food(self.food[0]), "food1_target_f": tgt(self.targets[2]),
                    "food2_f": food(self.food[1]), "food2_target_f": tgt(self.targets[3]),
                    "on": self.on, "turbo": self.turbo, "lid_open": self.door, "silent": self.silent,
                    "idle": self.idle, "pit_held": self.pit_override is not None, "fuel_out": self.fuel_out,
                    "fire_out": self.fire_out, "sim_minutes": round(self.sim_h * 60, 1),
                    "food1_stalling": bool(self.food[0]["present"] and self.food[0]["moist"] > 0
                                           and self.food[0]["surf"] > 63)}


# One-click scenarios: a starting state, the speed they're best watched at, and changes at simulated times.
SCENARIOS = {
    "brisket": {
        "title": "Brisket with a stall",
        "speed": 60,
        "pit_f": 225, "targets": {0: 225, 2: 203, 3: NO_TARGET},
        "food": [(38.0, 0.8), None],  # a big piece: stalls for hours around 145-160 °F, done after ~15 h
        "events": [],
    },
    "hot_and_fast": {
        "title": "Hot and fast (chicken)",
        "speed": 30,
        "pit_f": 70, "targets": {0: 325, 2: 165, 3: 165},
        "food": [(40.0, 2.2, 0.3), (40.0, 2.6, 0.3)],  # two small pieces, hardly a stall: done in about 1.5 h
        "events": [],
    },
    "fire_out": {
        "title": "Fire goes out mid-cook",
        "speed": 30,
        "pit_f": 250, "targets": {0: 250, 2: 195, 3: NO_TARGET},
        "food": [(150.0, 1.0), None],
        "events": [(0.25, {"fire_out": True})],  # 15 simulated minutes in
    },
}


def load_scenario(g: Grill, name: str) -> dict:
    """Reset the grill to the scenario's start. Returns the scenario (its speed is the caller's business)."""
    sc = SCENARIOS[name]
    g.reset()
    with g.lock:
        g.targets = dict(sc["targets"])
        g.pit_c = f2c(sc["pit_f"])
        g.pit_f = float(sc["pit_f"])
        g.food = [(_food(*f) if f else _food(None)) for f in sc["food"]]
        g.events = [(h, dict(c)) for h, c in sc["events"]]
    return sc
