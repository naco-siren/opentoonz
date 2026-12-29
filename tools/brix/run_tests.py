#!/usr/bin/env python3
"""Runs on the other Mac the tests that tools/brix/tests.py has sent there:

    run_tests.py <root of what was sent> <results> <suite>...

What ctest would do, from what it says of the tests (tests.json, its
--show-only=json-v1), and what it does not: before each test it is asked
whether the load allows it (turn.py), no more run at once than the budget has
room for, and a heavy batch that is not done at 08:00 goes on the next night.
Each test's end is written down at once (<suite>.jsonl), so that one that was
killed goes on where it was when it is started again.
"""

from __future__ import annotations

import json
import os
import platform
import re
import shutil
import subprocess
import sys
import threading
import time
from pathlib import Path

import turn

KNOWN = {"DEF_SOURCE_LINE", "DISABLED", "ENVIRONMENT", "LABELS", "SKIP_REGULAR_EXPRESSION", "TIMEOUT", "WORKING_DIRECTORY"}
OF_SUITE = {"noqt": {}, "tsan": {"TSAN_OPTIONS": "halt_on_error=1"},
            "drags": {"QT_MAC_DISABLE_FOREGROUND_APPLICATION_TRANSFORM": "1"},
            "qt": {"QT_MAC_DISABLE_FOREGROUND_APPLICATION_TRANSFORM": "1"}}
THREADS = 2  # of ours in each test (NEXTTOONZ_THREADS)


def properties(test: dict) -> dict:
    found = {p["name"]: p["value"] for p in test["properties"]}
    if set(found) - KNOWN:
        sys.exit(f"{test['name']}: what {set(found) - KNOWN} means is not known here")
    return found


def environment(root: Path, suite: str, out: Path) -> dict:
    env = dict(os.environ, **OF_SUITE[suite], NEXTTOONZ_THREADS=str(THREADS if suite != "drags" else turn.budget()))
    # what the iPad's pictures are compared with (tools/ios/compare_camstand.sh, compare_fx.sh)
    for of, names in (("camstand", ("CAMSTAND", "VIEWER")), ("fx", ("FX",))):
        dump = out / "dump" / suite / of
        dump.mkdir(parents=True, exist_ok=True)
        env.update((f"NEXTTOONZ_{n}_DUMP", str(dump)) for n in names)
    if suite == "qt":  # what was drawn with OpenGL, of which the records have hashes only
        drawn = out / "dump" / suite / "gl"
        drawn.mkdir(parents=True, exist_ok=True)
        env["NEXTTOONZ_TOOL_PICTURES"] = str(drawn)
    deps = root / "deps"
    # Homebrew's libraries are asked for where they are on the Mac that built this; not there, so by name
    env["DYLD_FALLBACK_LIBRARY_PATH"] = f"{deps}/lib:/usr/lib"
    env["DYLD_FALLBACK_FRAMEWORK_PATH"] = f"{deps}/frameworks:/System/Library/Frameworks"
    if (deps / "plugins").exists():
        env["QT_PLUGIN_PATH"] = f"{deps}/plugins"
    env["PATH"] = "/opt/local/bin:" + os.environ.get("PATH", "/usr/bin:/bin")  # MacPorts' ffmpeg
    packages = sorted((Path.home() / "nexttoonz/python").glob("[0-9a-f]" * 12), key=os.path.getmtime)
    if packages:  # (python.sh; the newest)
        env["PYTHONPATH"] = str(packages[-1])
    if suite == "drags":
        env["NT_TIMES"] = "1"
    if os.uname().machine == "x86_64":
        env["NEXTTOONZ_MYPAINT_EXACT"] = "1"  # (test_mypaint_strokes.cpp)
    return env


def one(test: dict, env: dict, out: Path) -> dict:
    p = properties(test)
    env = dict(env, **dict(e.split("=", 1) for e in p.get("ENVIRONMENT", [])))
    limit = p.get("TIMEOUT", 900)
    log = out / "running" / f"{re.sub(r'[^A-Za-z0-9_.-]', '_', test['name'])}.log"
    log.parent.mkdir(exist_ok=True)
    began = time.time()
    with open(log, "wb") as f:
        run = subprocess.Popen(test["command"], cwd=p["WORKING_DIRECTORY"], env=env, stdin=subprocess.DEVNULL,
                               stdout=f, stderr=subprocess.STDOUT, start_new_session=True)
        ended = None
        # what it is at when its time is nearly up: the stacks, twice
        for wait, name in ((limit - 120, "sample"), (20, "sample-later"), (100, None)):
            try:
                ended = run.wait(wait)
                break
            except subprocess.TimeoutExpired:
                if name:
                    subprocess.run(["sample", str(run.pid), "5", "-file", str(log.with_suffix(f".{name}.txt"))], capture_output=True)
        if ended is None:
            os.killpg(run.pid, 9)
            run.wait()
    said = log.read_bytes().decode("utf-8", "replace")
    skip = any(re.search(e, said) for e in p.get("SKIP_REGULAR_EXPRESSION", []))
    result = "timeout" if ended is None else "skipped" if skip else "passed" if ended == 0 else "failed"
    if result != "failed" and result != "timeout":
        log.unlink()
        if not env.get("NT_TIMES"):
            said = ""
    return dict(name=test["name"], result=result, seconds=round(time.time() - began, 2), status=ended, said=said[-20000:])


def suite(root: Path, name: str, out: Path, mine: turn.Turn) -> bool:
    tests = json.loads((root / f"{name}.tests.json").read_text())
    done = out / f"{name}.jsonl"
    ended = {}
    if done.exists():
        ended = {r["name"]: r for r in map(json.loads, done.read_text().splitlines())}
    left = [t for t in tests if t["name"] not in ended and not properties(t).get("DISABLED")]
    env, lock, running = environment(root, name, out), threading.Lock(), []
    log = open(out / f"{name}.log", "a")
    count = len(ended) + len(left)
    worked = 0.0

    def work(test: dict) -> None:
        r = one(test, env, out)
        with lock:
            ended[r["name"]] = r
            with open(done, "a") as f:
                f.write(json.dumps(r) + "\n")
            print(f"{len(ended)}/{count} {r['name']} {r['result']} {r['seconds']} s", file=log, flush=True)
            if name == "drags":  # what it says are the times
                with open(out / "drags.txt", "a") as f:
                    f.write("".join(l + "\n" for l in r["said"].splitlines() if not re.match(r"varName|create context|Note:|\[", l)))
            if r["result"] in ("failed", "timeout"):
                print(r["said"], file=log, flush=True)
                print(f"{name}: {r['name']} {r['result']}", flush=True)

    began = time.time()
    while left or running:
        running = [t for t in running if t.is_alive()]
        if left and mine.over():
            for t in running:
                t.join()
            worked += time.time() - began
            print(f"{time.strftime('%H:%M:%S')} {name}: {len(left)} left for the next night", flush=True)
            mine.leave()
            mine.take()
            began, running = time.time(), []
        elif left and len(running) < (max(1, turn.budget() // THREADS) if name != "drags" else 1):
            turn.cool()
            t = threading.Thread(target=work, args=(left.pop(0),))
            t.start()
            running.append(t)
        else:
            time.sleep(0.05)
    worked += time.time() - began
    results = [r["result"] for r in ended.values()]
    bad = [r["name"] for r in ended.values() if r["result"] in ("failed", "timeout")]
    print(f"{name}: {results.count('passed')} passed, {len(bad)} failed, {results.count('skipped')} skipped, "
          f"{len(tests) - len(ended)} disabled; {worked / 60:.1f} min", flush=True)
    for b in bad:
        print(f"  failed: {b}", flush=True)
    return not bad and bool(results)


def main() -> int:
    root, out, suites = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve(), sys.argv[3:]
    out.mkdir(parents=True, exist_ok=True)
    # Homebrew's is made for macOS 26 and cannot be loaded; Qt wants one, and MacPorts has it (there.py does the same)
    ours, port = root / "deps/lib/libfreetype.6.dylib", Path("/opt/local/lib/libfreetype.6.dylib")
    if ours.exists() and int(platform.mac_ver()[0].split(".")[0]) < 26 and port.exists():
        shutil.copyfile(port, ours)
    with turn.Turn(not (root / "light").exists(), "tests") as mine:
        print(f"{time.strftime('%H:%M:%S')} begins, {turn.budget()} threads allowed", flush=True)
        began = time.strftime("%Y-%m-%d %H:%M")
        good = [suite(root, s, out, mine) for s in suites]
    print(turn.load_since(began), flush=True)
    return 0 if all(good) else 1


if __name__ == "__main__":
    rc = main()
    print(f"rc {rc}", flush=True)
    sys.exit(rc)
