#!/usr/bin/env python3
"""The tests of build/ run on the Mac nobody works at (README.md); this one
only compiles. Nothing is compiled or installed there.

    tests.py [--light] [--only <regex>] [--keep] noqt|tsan|qt|drags...
    tests.py collect <name>      waits for one that was left, and fetches it

What the presets noqt, noqt-tsan and dev have built is taken, with the
libraries it needs that are not of macOS, and tests/, stuff/ and tools/ as they
are in this checkout, less what git does not know.

A test has the folders of this checkout compiled in. It is sent to a folder
whose path is as long to the letter, and in every file sent this one's is
written over with that one: nothing in a program moves.

All of a suite is a heavy batch, which waits there for 01:00 (turn.py); a part
of it (--only) may be sent as a light one, which has half the Mac. It goes on
there by itself when this ends; what it says is shown here until then.

Results: <local>/runs/brix/<time>_<commit>_tests/. The exit status is 0 when
all passed, 3 when the Mac does not answer, or some could not be run there:
they are not run here instead.
    NT_BRIX_HOST, NT_FREE_GB, NT_LIMIT_GB   as in run.sh
"""

from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import stat
import subprocess
import sys
import tempfile
import time
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
HOST = os.environ.get("NT_BRIX_HOST", "brix")
# (drags: not tests but tools/bench/viewer_drags.sh, how long a picture takes)
PRESET = {"noqt": "noqt", "tsan": "noqt-tsan", "qt": "dev", "drags": "dev"}
# Not programs of ours but checks of the source tree, which need git and all of
# it: tools/full_run.sh has them done here, after the build
OF_SOURCES = re.compile(r"^(hooks|layout)\.|\.sources_are_self_contained$")
PYTHON = "/opt/local/bin/python3.14"  # there
LEFT_OUT = {"CMakeFiles", "_deps", "Testing", "temp", "vcpkg_installed", "appkit"}
NOT_SENT = (".o", ".a", ".d", ".ninja", ".ninja_deps", ".ninja_log", ".cmake", ".txt.user", ".cpp", ".h", ".pcm", ".tcl")


def local_root() -> Path:
    if os.environ.get("NEXTTOONZ_LOCAL"):
        return Path(os.environ["NEXTTOONZ_LOCAL"])
    common = subprocess.run(["git", "-C", str(REPO), "rev-parse", "--path-format=absolute", "--git-common-dir"],
                            check=True, capture_output=True, text=True).stdout.strip()
    return Path(common).parent / "local"


SSH = ["ssh", "-o", "BatchMode=yes", "-o", "ConnectTimeout=10", "-o", "ServerAliveInterval=30", "-o", "LogLevel=ERROR", HOST]


def there(command: str, **more) -> subprocess.CompletedProcess:
    return subprocess.run([*SSH, command], **{"text": True, "capture_output": True, **more})


def home() -> str:
    """Its home; ends this when it does not answer, or its disk is too full."""
    free, limit = os.environ.get("NT_FREE_GB", "25"), os.environ.get("NT_LIMIT_GB", "20")
    p = there(f"""mkdir -p ~/nexttoonz/t; free=$(df -g ~ | awk 'END {{ print $4 }}'); used=$(du -sg ~/nexttoonz | cut -f1)
        [ $free -ge {free} ] && [ $used -le {limit} ] || {{ echo "$free GB free, ~/nexttoonz takes $used GB" >&2; exit 1; }}
        echo ~""")
    if p.returncode == 255:
        print(f"{HOST} does not answer: the tests have NOT BEEN RUN", file=sys.stderr)
        sys.exit(3)
    if p.returncode:
        sys.exit(f"{HOST}: {p.stderr.strip()}: not started")
    return p.stdout.strip()


def is_macho(data: bytes) -> bool:
    return data[:4] in (b"\xcf\xfa\xed\xfe", b"\xca\xfe\xba\xbe")


def tests_of(suite: str, only: str | None) -> tuple[list[dict], list[str]]:
    """The tests to be sent, slowest first, and what of the suite is left out here."""
    build = REPO / "build" / PRESET[suite]
    if suite == "drags":
        bench = build / "toonz/sources/tests/unit/tnztools_gl/nexttoonz_drag_bench"
        if not bench.exists():
            sys.exit(f"drags: ninja -C {build} {bench.name}")
        cases = subprocess.run([REPO / "tools/bench/viewer_drags.sh", "--list"], capture_output=True, text=True, check=True).stdout.split()
        return [dict(name=c, command=[str(bench), f"--gtest_filter=*/{c}"], properties=[dict(name="WORKING_DIRECTORY", value=str(bench.parent))])
                for c in cases if not only or re.search(only, c)], []
    said = subprocess.run(["ctest", "--test-dir", str(build), "--show-only=json-v1"], capture_output=True, text=True, check=True).stdout
    tests = [t for t in json.loads(said)["tests"] if not OF_SOURCES.search(t["name"])]
    if not tests or any("command" not in t for t in tests):
        sys.exit(f"{suite}: not built")
    if only:
        tests = [t for t in tests if re.search(only, t["name"])]
    seconds = {}
    try:
        seconds = json.loads((local_root() / "cache/brix-test-times.json").read_text())[suite]
    except (FileNotFoundError, KeyError):
        pass
    tests.sort(key=lambda t: -seconds.get(t["name"], 0))
    for t in tests:
        if suite == "tsan":
            t["properties"].append({"name": "TIMEOUT", "value": 1800.0})
        if Path(t["command"][0]).name.startswith("python"):
            t["command"][0] = PYTHON
    return tests, []


def libraries(files: list[Path], deps: Path) -> None:
    """What of Homebrew's they need, and that in turn, under names that dyld falls back to."""
    seen, todo = set(), files
    (deps / "lib").mkdir(parents=True)
    while todo:
        said = subprocess.run(["otool", "-L", *map(str, todo)], capture_output=True, text=True).stdout
        todo = []
        rpaths = [f"/Applications/Xcode.app/Contents/Developer/Toolchains/XcodeDefault.xctoolchain/usr/lib/clang/21/lib/darwin"]
        for wanted in set(re.findall(r"^\t(\S+) \(comp", said, re.M)) - seen:
            seen.add(wanted)
            if wanted.startswith(("/usr/lib/", "/System/", "@executable_path", "@loader_path")):
                if not wanted.startswith("@loader_path"):
                    continue
            path = Path(wanted)
            if wanted.startswith("@rpath/"):
                path = next((Path(r) / wanted[7:] for r in rpaths if (Path(r) / wanted[7:]).exists()), None)
            elif wanted.startswith("@loader_path"):  # beside one of those that ask for it
                path = next((p for s in list(seen) if s.startswith("/usr/local") and (p := Path(s).resolve().parent / Path(wanted).name).exists()), None)
            if not path or not path.exists():
                if str(REPO) not in wanted and not wanted.startswith("@rpath/lib"):
                    print(f"  not found: {wanted}")
                continue
            framework = re.search(r"([^/]+\.framework)/(.+)$", wanted)
            if framework:
                to = deps / "frameworks" / framework[1] / framework[2]
            else:
                to = deps / "lib" / path.name
            if not to.exists():
                to.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(path, to)  # (follows the link)
                todo.append(path.resolve())


def stage(suites: list[str], tests: dict, to: Path, root: str) -> None:
    """What is sent, in this folder, with the root of the checkout written over."""
    old, new = str(REPO).encode(), root.encode()
    assert len(old) == len(new)
    machos = []

    def put(file: Path) -> None:
        at = to / file.relative_to(REPO)
        at.parent.mkdir(parents=True, exist_ok=True)
        if file.is_symlink():
            at.symlink_to(os.readlink(file).replace(str(REPO), root))
            return
        data = file.read_bytes()
        if is_macho(data):
            machos.append(file)
        at.write_bytes(data.replace(old, new))
        at.chmod(stat.S_IMODE(file.stat().st_mode) | 0o200)

    git = ["git", "-C", str(REPO), "ls-files", "-z"]
    names = subprocess.run([*git, "stuff"], check=True, capture_output=True, text=True).stdout
    names += subprocess.run([*git, "-co", "--exclude-standard", "tests", "tools"], check=True, capture_output=True, text=True).stdout
    for name in set(names.split("\0")):
        if name and os.path.lexists(REPO / name):
            put(REPO / name)
    for suite in suites:
        for folder, folders, files in os.walk(REPO / "build" / PRESET[suite]):
            folders[:] = [f for f in folders if f not in LEFT_OUT and not f.endswith("_autogen")]
            for d in [f for f in folders if (Path(folder) / f).is_symlink()]:
                put(Path(folder) / d)
            for f in files:
                if not f.endswith(NOT_SENT):
                    put(Path(folder) / f)
        for t in tests[suite]:  # (where it is run)
            for p in t["properties"]:
                if p["name"] == "WORKING_DIRECTORY":
                    (to / Path(p["value"]).relative_to(REPO)).mkdir(parents=True, exist_ok=True)
        (to / f"{suite}.tests.json").write_text(json.dumps(tests[suite]).replace(str(REPO), root))
    deps = to / "deps"
    if {"qt", "drags"} & set(suites):
        plugins = Path("/usr/local/opt/qt@5/plugins")
        shutil.copytree(plugins, deps / "plugins")
        machos += plugins.rglob("*.dylib")
    libraries(machos, deps)
    packages = local_root() / "cache/brix-python"  # numpy and Pillow for macOS 12
    if "qt" in suites and packages.exists():
        shutil.copytree(packages, deps / "python")


def send(a: argparse.Namespace) -> str:
    at = home() + "/nexttoonz/t/"
    room = len(str(REPO)) - len(at)
    commit = subprocess.run(["git", "-C", str(REPO), "rev-parse", "--short=9", "HEAD"], check=True, capture_output=True, text=True).stdout.strip()
    name = (time.strftime("%m%d-%H%M%S_") + commit if room >= 21 else commit)[:room].ljust(room, "_")
    if room < 7:
        sys.exit(f"the path of this checkout is too short to be written over with one of {HOST}'s")
    root = at + name
    tests = {s: tests_of(s, a.only)[0] for s in a.suites}
    gone = []
    if "qt" in tests and not (local_root() / "cache/brix-python").exists():
        gone = [t["name"] for t in tests["qt"] if t["command"][0] == PYTHON]
        tests["qt"] = [t for t in tests["qt"] if t["command"][0] != PYTHON]
        print(f"qt: {len(gone)} tests in Python NOT RUN, {HOST} has no numpy for them")
    pack = Path(tempfile.mkdtemp(prefix="brix-", dir=local_root() / "cache"))
    try:
        stage(a.suites, tests, pack, root)
        if a.light:
            (pack / "light").touch()
        dirty = subprocess.run(["git", "-C", str(REPO), "status", "--porcelain", "-uno"], capture_output=True, text=True).stdout
        (pack / "sent.json").write_text(json.dumps(dict(commit=commit, suites=a.suites, only=a.only, dirty=bool(dirty), keep=a.keep, gone=gone)))
        sending = subprocess.Popen(["tar", "-C", str(pack), "-cf", "-", "."], stdout=subprocess.PIPE, env=dict(os.environ, COPYFILE_DISABLE="1"))
        p = there(f"mkdir '{root}' && tar -C '{root}' -xf -", stdin=sending.stdout)
        if p.returncode or sending.wait():
            there(f"rm -rf '{root}'")
            sys.exit(f"could not be sent: {p.stderr}")
    finally:
        shutil.rmtree(pack)
    start = (f"cd '{root}' && mkdir out && nohup {PYTHON} tools/sandbox/run_app.py --timeout 0 --guard-only -- "
             f"{PYTHON} tools/brix/run_tests.py '{root}' '{root}/out' {' '.join(a.suites)} > print.log 2>&1 < /dev/null & echo $! > '{root}/pid'")
    there(start, check=True)
    print(f"{commit} on {HOST}: {' '.join(a.suites)}, {sum(map(len, tests.values()))} tests; its name is {name}", flush=True)
    return name


def collect(name: str) -> int:
    root = f"nexttoonz/t/{name}"
    shown, silent = 0, 0
    while True:
        # (asked before its words are read: the last ones are not to be missed)
        p = there(f"cd '{root}' || exit 9; kill -0 $(cat pid) 2>/dev/null && echo on || echo off; tail -c +{shown + 1} print.log", text=False)
        if p.returncode == 9:
            sys.exit(f"{HOST} has no {name}")
        if p.returncode:
            silent += 1
            if silent > 20:
                print(f"{HOST} does not answer any more; later: tools/brix/tests.py collect {name}", file=sys.stderr)
                return 3
        else:
            silent = 0
            state, _, said = p.stdout.partition(b"\n")
            shown += len(said)
            sys.stdout.write(said.decode("utf-8", "replace"))
            sys.stdout.flush()
            if state == b"off":
                break
        time.sleep(30)
    sent = json.loads(there(f"cat '{root}/sent.json'", check=True).stdout)
    out = local_root() / f"runs/brix/{time.strftime('%Y-%m-%d_%H%M%S')}_{sent['commit']}_tests"
    out.mkdir(parents=True)
    fetching = subprocess.Popen([*SSH, f"tar -C '{root}' -cf - out print.log sent.json"], stdout=subprocess.PIPE)
    subprocess.run(["tar", "-C", str(out), "-xf", "-"], stdin=fetching.stdout, check=True)
    if fetching.wait():
        sys.exit("the results could not be fetched")
    rc = re.findall(r"^rc (\d+)$", (out / "print.log").read_text(errors="replace"), re.M)
    rc = int(rc[-1]) if rc else 1
    times = local_root() / "cache/brix-test-times.json"
    known = json.loads(times.read_text()) if times.exists() else {}
    for s in sent["suites"]:
        if (out / f"out/{s}.jsonl").exists():
            known.setdefault(s, {}).update((r["name"], r["seconds"]) for r in map(json.loads, (out / f"out/{s}.jsonl").read_text().splitlines()))
    times.write_text(json.dumps(known))
    # (tools/full_run.sh reads it)
    part = " (a part)" if sent["only"] else ""
    (out / "result.txt").write_text("".join(f"tests-{s}{part}\n" for s in sent["suites"]) + f"rc {rc}\n"
                                    + ("with changes that are not committed\n" if sent["dirty"] else ""))
    if sent["gone"]:
        print(f"NOT RUN, for want of numpy there: {len(sent['gone'])} tests")
        rc = rc or 3
    if not sent["keep"]:
        there(f"rm -rf '{root}'")
    print(f"results in {out}")
    return rc


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--light", action="store_true", help="by day, with half the Mac; only with --only")
    ap.add_argument("--only", help="the tests whose name has this in it")
    ap.add_argument("--keep", action="store_true", help="leaves there what was sent")
    ap.add_argument("suites", nargs="+")
    a = ap.parse_args()
    if a.suites[0] == "collect":
        return collect(a.suites[1])
    if set(a.suites) - set(PRESET):
        ap.error(f"which of {', '.join(PRESET)}?")
    if a.light and not a.only:
        ap.error("all of a suite is a heavy batch: --light goes with --only")
    return collect(send(a))


if __name__ == "__main__":
    sys.exit(main())
