#!/usr/bin/env python3
"""What tools/brix/run.sh has done on the other Mac, in the folder it sent
(Python 3.9, which Xcode 14 has):

    there.py [--here <NextToonzNative.app>] [--out <folder>] start|cases|times...

--here: for "cases" on the Mac it was built on, to compare with. The program
is started by tools/sandbox/run_app.py only. At the end none of it is left
running, or this says so and fails.
"""

from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SCENES = ("stage_showcase", "vector_styles", "toonz_raster_basic")


def native(app: Path, out: Path, *args) -> int:
    lib = ROOT / "native_driver.dylib"
    more = ["--driver", str(lib)] if lib.exists() else []
    env = dict(os.environ, **({"NT_DRIVE_NO_LLDB": "1", "NT_DRIVE_NO_REPO": "1"} if lib.exists() else {}))
    out.mkdir(parents=True, exist_ok=True)
    return subprocess.run([sys.executable, str(ROOT / "tools/appdrive/native.py"), *more, *map(str, args)], env=env).returncode


def start(app: Path, out: Path) -> int:
    """Whether it comes up at all: with nothing added to it, a picture of the screen each time."""
    bad = 0
    for scene in SCENES:
        with open(out / f"{scene}.log", "w") as log:
            began = time.time()
            p = subprocess.Popen([sys.executable, str(ROOT / "tools/sandbox/run_app.py"), "--timeout", "20", "--",
                                  str(app / "Contents/MacOS/NextToonzNative"),
                                  str(ROOT / f"tests/fixtures/reference_project/scenes/{scene}.tnz")],
                                 stdout=log, stderr=subprocess.STDOUT)
            while time.time() - began < 17 and p.poll() is None:
                time.sleep(0.5)
            running = subprocess.run(["pgrep", "-x", "NextToonzNative"], capture_output=True).returncode == 0
            subprocess.run(["screencapture", "-x", str(out / f"{scene}.png")])
            # (it does not end by itself: run_app.py does it when the time is up, 124)
            ended = p.wait()
        ok = running and ended == 124
        bad += not ok
        print(f"start {scene}: {'up, and ended by us' if ok else f'NOT UP, exit status {ended}, see start/{scene}.log'}", flush=True)
    return bad


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--here", type=Path)
    ap.add_argument("--out", type=Path, default=ROOT / "out")
    ap.add_argument("what", nargs="+", choices=("start", "cases", "times"))
    a = ap.parse_args()
    app = (a.here or ROOT / "NextToonzNative.app").resolve()
    bad = 0
    a.out = a.out.resolve()
    for what in a.what:
        out = a.out / what
        out.mkdir(parents=True, exist_ok=True)
        if what == "start":
            bad += start(app, out)
        elif what == "cases":
            bad += native(app, out / "check", "--check", app, out / "check") != 0
            cases = sorted((ROOT / "tools/appdrive/cases_native").glob("*.txt"))
            bad += native(app, out / "steps", "--alone", "--ratio", 1, "--window", "1280x800", app, out / "steps", *cases) != 0
        else:
            bad += native(app, out, "--alone", "--ratio", 1, "--window", "2560x1000", app, out,
                          ROOT / "tools/appdrive/cases_shell/times.steps") != 0
    if not a.here:
        # (appdrive works in one fixed folder, whose path is in its logs)
        shutil.rmtree("/private/tmp/nt_appdrive_native", ignore_errors=True)
        left = subprocess.run(["pgrep", "-lx", "NextToonzNative"], capture_output=True, text=True).stdout
        if left:
            print("STILL RUNNING: " + left)
            bad += 1
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
