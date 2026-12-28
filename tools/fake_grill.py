#!/usr/bin/env python3
"""Simulated Char-Griller Gravity 980 stock controller (TCP :3333).

Streams 16-byte status frames once a second and accepts the 4-byte setpoint
commands `FF <id> <hi> <lo>`, like the real controller. Useful for testing the
bridge and Home Assistant setup without the grill.

    python3 tools/fake_grill.py                 # real time
    python3 tools/fake_grill.py --speed 60      # 1 s = 1 simulated minute
    python3 tools/fake_grill.py --idle          # ignore writes, like an idle grill
    python3 tools/fake_grill.py --control-port 13334   # tests change behaviour at runtime:
        echo '{"idle": true}' | nc 127.0.0.1 13334     # also "silent" (connected, no frames), "food1_f": 150, "drop": true

The pit follows its setpoint with some lag; food probes warm with a two-node
heat model with an evaporative stall (same model as tests/test_core.cpp).
"""

import argparse
import importlib.util
import os
import socket
import threading
import time

# The model (frames, commands, heat model) is the Smoker integration's own copy, so the test grill in Home Assistant
# and this tool behave the same: custom_components/smoker/grill_model.py (plain Python, loaded by its path).
_spec = importlib.util.spec_from_file_location(
    "grill_model", os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "custom_components", "smoker", "grill_model.py"))
grill_model = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(grill_model)
ABSENT, NO_TARGET = grill_model.ABSENT, grill_model.NO_TARGET


class Grill(grill_model.Grill):
    def __init__(self, args):
        self.args = args
        super().__init__(pit_bias=args.pit_bias, idle=args.idle)


def control(g, port):
    """Line-based JSON control socket for tests."""
    import json

    srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind(("127.0.0.1", port))
    srv.listen(4)
    while True:
        c, _ = srv.accept()
        with c:
            data = b""
            while not data.endswith(b"\n"):
                d = c.recv(1024)
                if not d:
                    break
                data += d
            try:
                cmd = json.loads(data.decode() or "{}")
            except ValueError:
                c.sendall(b"bad json\n")
                continue
            if "power_cut" in cmd:
                # The grill loses power for N seconds: silent and disconnected, then back with its targets reset,
                # off unless "back_on" (what a real 980 does after a cut isn't known yet: tests try both).
                secs, back_on = float(cmd["power_cut"]), bool(cmd.get("back_on", False))
                with g.lock:
                    g.silent = True
                    g.drop = True

                def restore(secs=secs, back_on=back_on):
                    time.sleep(secs)
                    with g.lock:
                        g.targets = {0: 225, 2: NO_TARGET, 3: NO_TARGET}
                        g.on = back_on
                        g.turbo = False
                        g.silent = False
                    print(f"  power back ({'on' if back_on else 'off'}, targets reset)")

                threading.Thread(target=restore, daemon=True).start()
            g.apply({k: v for k, v in cmd.items() if k != "power_cut"})
            print(f"  control: {cmd}")
            c.sendall(b"ok\n")


def serve(args):
    g = Grill(args)
    stop = threading.Event()
    if args.control_port:
        threading.Thread(target=control, args=(g, args.control_port), daemon=True).start()

    def sim():
        last = time.monotonic()
        while not stop.is_set():
            now = time.monotonic()
            g.step((now - last) * args.speed / 3600)
            last = now
            time.sleep(0.1)

    threading.Thread(target=sim, daemon=True).start()
    srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind((args.bind, args.port))
    srv.listen(1)
    print(f"Fake Gravity 980 on {args.bind}:{args.port} (speed x{args.speed}{', idle' if args.idle else ''})")
    try:
        while True:
            conn, addr = srv.accept()
            print(f"client {addr} connected")
            conn.settimeout(0.05)
            buf = b""
            next_frame = 0.0
            try:
                while True:
                    now = time.monotonic()
                    if g.drop:
                        g.drop = False
                        break
                    if now >= next_frame and not g.silent:
                        conn.sendall(g.frame())
                        next_frame = now + 1.0
                        if args.verbose:
                            print(f"  t={g.sim_h:5.2f}h pit={g.pit_f:5.1f}F food1={g.food[0]['core']*9/5+32:5.1f}F")
                    try:
                        d = conn.recv(64)
                        if not d:
                            break
                        buf += d
                        while len(buf) >= 4:
                            g.command(buf[:4])
                            buf = buf[4:]
                    except socket.timeout:
                        pass
            except (ConnectionResetError, BrokenPipeError):
                pass
            print("client disconnected")
            conn.close()
    except KeyboardInterrupt:
        stop.set()


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--bind", default="0.0.0.0")
    ap.add_argument("--port", type=int, default=3333)
    ap.add_argument("--speed", type=float, default=1.0, help="simulation speed multiplier")
    ap.add_argument("--idle", action="store_true", help="drop setpoint writes like an idle grill")
    ap.add_argument("--pit-bias", type=float, default=0.0, help="steady pit offset in C (negative = cold day)")
    ap.add_argument("--control-port", type=int, default=0, help="JSON control socket for tests")
    ap.add_argument("-v", "--verbose", action="store_true")
    serve(ap.parse_args())
