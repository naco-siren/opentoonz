#!/usr/bin/env python3
"""What tools/brix/run.sh has done on the other Mac, in the folder it sent
(Python 3.9, which Xcode 14 has):

    there.py [--out <folder>] start|cases|times|steps|qt|both|try...

One batch at a time runs here, nothing is started while the load is over the
limit, and times are taken in the full hours only (turn.py). Where
NT_IDLE_SECONDS is set and somebody is sitting here, the rest is left out and
the exit status is 3. So it is when no display is attached: what depends on the
size of a window is NOT RUN then (NT_NO_DISPLAY=1 runs it anyway); qt, whose
records are the same either way, steps and try go on.

The program is started by tools/sandbox/run_app.py only. At the end none of it
is left running, or this says so and fails.
"""

from __future__ import annotations

import argparse
import os
import platform
import shutil
import subprocess
import sys
import time
from pathlib import Path

import turn

ROOT = Path(__file__).resolve().parents[2]
NEED_A_DISPLAY = ("start", "cases", "times", "both")
SCENES = ("stage_showcase", "vector_styles", "toonz_raster_basic")


def done(command: list, env: dict, **more) -> int:
    """Its exit status, unless it stopped because somebody has come."""
    status = subprocess.run(command, env=env, **more).returncode
    if status == turn.OCCUPIED:
        raise SystemExit(status)
    return status


def native(app: Path, out: Path, *args) -> int:
    lib = ROOT / "native_driver.dylib"
    more = ["--driver", str(lib)] if lib.exists() else []
    env = dict(os.environ, **({"NT_DRIVE_NO_LLDB": "1", "NT_DRIVE_NO_REPO": "1"} if lib.exists() else {}))
    out.mkdir(parents=True, exist_ok=True)
    return done([sys.executable, str(ROOT / "tools/appdrive/native.py"), *more, *map(str, args)], env)


def start(app: Path, out: Path) -> int:
    """Whether it comes up at all: with nothing added to it, a picture of the screen each time."""
    bad = 0
    for scene in SCENES:
        turn.before_window()
        with open(out / f"{scene}.log", "w") as log:
            began = time.time()
            p = subprocess.Popen([sys.executable, str(ROOT / "tools/sandbox/run_app.py"), "--timeout", "20", "--",
                                  str(app / "Contents/MacOS/NextToonzNative"),
                                  str(ROOT / f"tests/fixtures/reference_project/scenes/{scene}.tnz")],
                                 stdout=log, stderr=subprocess.STDOUT)
            while time.time() - began < 17 and p.poll() is None:
                time.sleep(0.5)
            running = subprocess.run(["pgrep", "-x", "NextToonzNative"], capture_output=True).returncode == 0
            hidden = turn.locked()
            if not hidden:
                subprocess.run(["screencapture", "-x", str(out / f"{scene}.png")])
            # (it does not end by itself: run_app.py does it when the time is up, 124)
            ended = p.wait()
        ok = running and ended == 124
        bad += not ok or hidden
        print(f"start {scene}: {('up, NOT SEEN: the screen is locked' if hidden else 'up, and ended by us') if ok else f'NOT UP, exit status {ended}, see start/{scene}.log'}", flush=True)
    return bad


def leave_it(app: Path, out: Path) -> int:
    """For a person at that Mac: until it is quit."""
    turn.before_window()
    print("it is on that screen now; this goes on when it has been quit", flush=True)
    with open(out / "app.log", "w") as log:
        ended = done([sys.executable, str(ROOT / "tools/sandbox/run_app.py"), "--timeout", "7200", "--",
                      str(app / "Contents/MacOS/NextToonzNative"),
                      str(ROOT / "tests/fixtures/reference_project/scenes/vector_basic.tnz")],
                     dict(os.environ), stdout=log, stderr=subprocess.STDOUT)
    print(f"it has ended, exit status {ended}", flush=True)
    return ended != 0


def its_freetype(app: Path) -> None:
    """Homebrew's is made for macOS 26 and loads a library of that; Qt wants one for its fonts, but on the Mac draws
    text without it. MacPorts has one for this system."""
    ours, port = app / "Contents/Frameworks/libfreetype.6.dylib", Path("/opt/local/lib/libfreetype.6.dylib")
    if ours.exists() and int(platform.mac_ver()[0].split(".")[0]) < 26 and port.exists():
        shutil.copyfile(port, ours)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", type=Path, default=ROOT / "out")
    ap.add_argument("what", nargs="+", choices=("start", "cases", "times", "steps", "qt", "both", "try"))
    ap.add_argument("--steps", nargs="*", default=[], help="for steps: files of them, from the root")
    ap.add_argument("--window", default="1280x800", help="for steps: the window's size inside, in points")
    a = ap.parse_args()
    os.environ["NT_TURN"] = "1"
    # what takes times waits for the night by itself, after the rest
    light, heavy = [w for w in a.what if w != "times"], [w for w in a.what if w == "times"]
    try:
        bad = 0
        missing: list[str] = []
        for heavy_ones, a.what in ((False, light), (True, heavy)):
            if a.what:
                with turn.Turn(heavy_ones, "-".join(a.what)):
                    # (by day: no more of our threads than are allowed)
                    if turn.budget() < (os.cpu_count() or 1):
                        os.environ["NEXTTOONZ_THREADS"] = str(turn.budget())
                    else:
                        os.environ.pop("NEXTTOONZ_THREADS", None)
                    began = time.strftime("%Y-%m-%d %H:%M")
                    bad += run(a, missing)
                    print(turn.load_since(began), flush=True)
        if missing:
            print("NOT RUN, no display is attached to this Mac: " + " ".join(missing), flush=True)
        return 1 if bad else 3 if missing else 0
    finally:
        # (appdrive works in one fixed folder, whose path is in its logs)
        for work in ("/private/tmp/nt_appdrive_native", "/private/tmp/nt_appdrive"):
            shutil.rmtree(work, ignore_errors=True)


def run(a: argparse.Namespace, missing: list[str]) -> int:
    app = (ROOT / "NextToonzNative.app").resolve()
    bad = 0
    a.out = a.out.resolve()
    qt = ROOT / "NextToonz.app"
    if qt.exists():
        its_freetype(qt)
        os.environ.update(NT_DRIVER=str(ROOT / "driver.dylib"))
    if turn.locked():
        print("THE SCREEN IS LOCKED: no window is active, pictures of windows look so; no times are taken", flush=True)
    anyway = bool(os.environ.get("NT_NO_DISPLAY"))
    print(f"display: {turn.display() or 'NONE'}", flush=True)
    for what in a.what:
        if what in NEED_A_DISPLAY and not anyway and not turn.display():
            missing.append(what)
            continue
        before = bad
        out = a.out / what
        out.mkdir(parents=True, exist_ok=True)
        if what == "start":
            bad += start(app, out)
        elif what == "try":
            bad += leave_it(app, out)
        elif what == "cases":
            bad += native(app, out / "check", "--check", app, out / "check") != 0
            cases = sorted((ROOT / "tools/appdrive/cases_native").glob("*.txt"))
            bad += native(app, out / "steps", "--alone", "--ratio", 1, "--window", "1280x800", app, out / "steps", *cases) != 0
        elif what == "qt":
            only = os.environ.get("NT_ONLY")
            cases = sorted((ROOT / "tools/appdrive/cases").glob(f"*{only}*.txt")) if only else []
            if only and not cases:
                raise SystemExit(f"qt: no case has {only} in its name")
            bad += done([sys.executable, str(ROOT / "tools/appdrive/drive.py"), "--check", str(qt), str(out), *map(str, cases)],
                        dict(os.environ, NT_DRIVE_NO_LLDB="1")) != 0
        elif what == "both":
            # (some of them: NT_ONLY, a part of their names)
            only = os.environ.get("NT_ONLY")
            cases = sorted((ROOT / "tools/appdrive/cases_native").glob(f"*{only}*.txt")) if only else []
            if only and not cases:
                raise SystemExit(f"both: no case has {only} in its name")
            bad += native(app, out, "--ratio", 1, qt, app, out, *cases) != 0
        elif what == "steps":
            bad += native(app, out, "--alone", "--ratio", 1, "--window", a.window, app, out,
                          *(ROOT / s for s in a.steps)) != 0
        elif turn.locked():
            print("times: NOT RUN, the screen is locked", flush=True)
            bad += 1
        else:
            bad += native(app, out, "--alone", "--ratio", 1, "--window", "1640x780", app, out,
                          ROOT / "tools/appdrive/cases_shell/times.steps") != 0
        if what in NEED_A_DISPLAY and not anyway and not turn.display():
            print(f"{what}: the display went meanwhile, what differs says nothing", flush=True)
            missing.append(what)
            bad = before
    left = subprocess.run(["pgrep", "-lx", "NextToonz(Native)?"], capture_output=True, text=True).stdout
    if left:
        print("STILL RUNNING: " + left)
        bad += 1
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
