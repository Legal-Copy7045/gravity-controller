#!/usr/bin/env python3
"""Screenshots of every smoker display screen, from the desktop build (tests/display-host.yaml).

Usage: display_screens.py <out dir> [program]
  program: the compiled desktop build (default: tests/.esphome/build/smoker-display-host/.pioenvs/.../program).
Needs Xvfb and ImageMagick's `import`. Each screen runs the program in its own virtual X display for a few seconds.
Prints one "ok"/"FAIL" line per screen; a screen fails when the program exits early or the picture is blank.
"""

import os
from pathlib import Path
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[1]
PROGRAM = ROOT / "tests/.esphome/build/smoker-display-host/.pioenvs/smoker-display-host/program"
SCREENS = ["main", "nofood", "glance", "food", "pit", "pit3h", "alert", "idle", "power", "settings", "offline",
           "companion", "companion-idle", "companion-settings"]


def shoot(program: Path, demo: str, out: Path, display: int) -> str:
    env = dict(os.environ, DISPLAY=f":{display}", SMOKER_DEMO=demo)
    xvfb = subprocess.Popen(["Xvfb", f":{display}", "-screen", "0", "480x320x24", "-nolisten", "tcp"],
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    prog = None
    try:
        time.sleep(1)
        prog = subprocess.Popen([str(program)], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        # The offline screen appears 30 s after the start (the display waits before calling the connection lost).
        time.sleep(33 if demo == "offline" else 5)
        if prog.poll() is not None:
            return f"program exited ({prog.returncode})"
        subprocess.run(["import", "-display", f":{display}", "-window", "root", str(out)], check=True, env=env)
        colours = subprocess.run(["convert", str(out), "-format", "%k", "info:"], capture_output=True, text=True)
        if int(colours.stdout.strip() or 0) < 8:
            return "blank picture"
        return ""
    finally:
        if prog:
            prog.kill()
        xvfb.kill()


def main() -> int:
    out = Path(sys.argv[1])
    program = Path(sys.argv[2]) if len(sys.argv) > 2 else PROGRAM
    out.mkdir(parents=True, exist_ok=True)
    failed = 0
    for n, demo in enumerate(SCREENS):
        why = shoot(program, demo, out / f"{demo}.png", 90 + n)
        print(f"display screen {demo}: {'ok' if not why else 'FAIL ' + why}")
        failed += bool(why)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
