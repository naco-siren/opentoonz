#!/usr/bin/env python3
"""Drive a sandboxed NextToonz (or OpenToonz) through a script of editing steps (macOS).

    drive.py <NextToonz.app> <out> <case>...
    drive.py --compare <out a> <out b>
    drive.py --check <NextToonz.app> <out> [<case.txt>...]
    drive.py --only-driver <folder>

A case is a file of steps (cases/*.txt, or any path), or fuzz:<scene>:<seed>:
<steps> for steps made at random from the seed. For each case <out> gets
<name>.txt: every step and what it changed, and the folder files/ the sheets
as a saved file has them, by the digest in the log. Two builds behave the same
when their logs are the same. --check runs every case of cases/ and passes
when no log has a CACHE line and each is byte for byte its record in records/.
Its windows open on the screen and take the focus: tools/brix has it done on a
Mac nobody works at. There is no build there: --only-driver compiles the driver
that goes with build/dev (or NT_BUILD) into a folder, NT_DRIVER says where it is.
See README.md.
"""

from __future__ import annotations

import difflib
import os
import plistlib
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
sys.path.insert(0, str(REPO / "tools/brix"))
import turn  # noqa: E402
SOURCES = REPO / "toonz/sources"
PROJECT = REPO / "tests/fixtures/reference_project"
# (one fixed path, so that what is written down does not depend on it)
WORK = Path("/private/tmp/nt_appdrive")
KEEP_HOME = False  # (native.py) the home folder is there again when the program is started again
BUILD = Path(os.environ.get("NT_BUILD", REPO / "build/dev"))


def driver(work: Path) -> Path:
    """The driver, compiled as the application's own files are."""
    if os.environ.get("NT_DRIVER"):
        return Path(os.environ["NT_DRIVER"]).resolve()
    lib = work / "driver.dylib"
    # The popup's fields are private. Only its own header is changed, in a
    # copy; the layout and the names of the symbols do not depend on this.
    header = (SOURCES / "toonz/levelcreatepopup.h").read_text()
    body = header.index("class LevelCreatePopup final")
    header = (header[:body] + header[body:].replace("Q_OBJECT\n", "Q_OBJECT\npublic:\n", 1)
              .replace("protected:", "public:"))
    (work / "levelcreatepopup_private.h").write_text(header)
    # the object's path in the build: configured from the root (build/<preset>)
    # or, as before layout step 6, from toonz/sources; the target is NextToonz
    # since the rename
    words = compile_line(f"{d}/CMakeFiles/{t}.dir/rendercommand.cpp.o"
                         for t in ("NextToonz", "OpenToonz") for d in ("toonz/sources/toonz", "toonz"))
    subprocess.run([*words, "-I", str(work), "-I", str(SOURCES / "toonz"), "-I", str(SOURCES), "-I", str(REPO), "-I", str(SOURCES / "include"),
                    "-dynamiclib", "-undefined", "dynamic_lookup", "-framework", "AppKit", "-framework", "Carbon",
                    "-o", str(lib), str(HERE / "driver.mm")], cwd=BUILD, check=True)
    return lib


def compile_line(targets) -> list[str]:
    """How the build compiles the first of these files that it has, without the file."""
    for target in targets:
        found = subprocess.run(["ninja", "-t", "commands", target], cwd=BUILD, capture_output=True, text=True)
        if found.returncode == 0:
            break
    found.check_returncode()
    line = found.stdout.strip().splitlines()[-1]
    words = shlex.split(line)
    words = words[next(i for i, w in enumerate(words) if "c++" in Path(w).name or "clang" in Path(w).name):]
    return words[:next(i for i, w in enumerate(words) if w in ("-MD", "-o"))]


def executable(app: Path) -> Path:
    """The bundle's program: NextToonz since the rename, OpenToonz before."""
    with open(app / "Contents/Info.plist", "rb") as f:
        return app / "Contents/MacOS" / plistlib.load(f)["CFBundleExecutable"]


def run(app: Path, out: Path, name: str, steps: str, lib: Path, more: dict | None = None, again: bool = False) -> bool:
    turn.before_window()  # nothing opens a window where somebody works
    scene = re.search(r"^scene (\S+)$", steps, re.M)[1]
    steps = re.sub(r"^scene \S+$", "", steps, count=1, flags=re.M)
    work = WORK
    stuff = work / "stuff"
    if not again:  # (else with what the last run left)
        shutil.rmtree(work, ignore_errors=True)
        work.mkdir()
        shutil.copytree(PROJECT, work / "reference_project")
        shutil.copytree(REPO / "stuff", stuff, symlinks=True)
        for layouts in ("layouts/personal", f"layouts/settings.{os.environ['USER']}", "env"):
            shutil.rmtree(stuff / "profiles" / layouts, ignore_errors=True)  # of whoever uses this checkout
        ini = stuff / f"profiles/layouts/settings.{os.environ['USER']}/preferences.ini"
        ini.parent.mkdir(parents=True, exist_ok=True)
        ini.write_text("[General]\nlatestVersionCheckEnabled=false\nstartupPopupEnabled=false\n")
    (work / "steps.txt").write_text(steps)
    log = out / f"{name}.txt"
    log.unlink(missing_ok=True)
    files = out / "files"
    files.mkdir(parents=True, exist_ok=True)
    count = len([l for l in steps.splitlines() if l.strip()])
    limit = 60 + count  # for the steps; the launch has 300 s of its own (driver.mm)
    env = {"DYLD_INSERT_LIBRARIES": lib, "DRIVE_LOG": log, "DRIVE_SCENE": scene, "DRIVE_STEPS": work / "steps.txt",
           "DRIVE_WORK": work, "DRIVE_FILES": files, "DRIVE_LIMIT": limit, **(more or {})}
    # through lldb, because the system takes DYLD_INSERT_LIBRARIES away on the
    # way through sandbox-exec, and for its backtrace of a crash; where nobody
    # may debug (tools/brix) the sandbox sets them for the program itself
    settings = ["--lldb", "settings set target.env-vars " + " ".join(f"'{k}={v}'" for k, v in env.items()), "--lldb", "run"]
    if os.environ.get("NT_DRIVE_NO_LLDB"):
        settings = [f"--env={k}={v}" for k, v in env.items()]
    with open(out / f"{name}.app.log", "w") as o:
        subprocess.run([sys.executable, str(REPO / "tools/sandbox/run_app.py"), "--stuff", str(stuff),
                        *(["--home", str(work / "home")] if KEEP_HOME else []), "--timeout", str(300 + limit + 60),
                        *settings, "--", str(executable(app)),
                        str(work / f"reference_project/scenes/{scene}.tnz")], stdout=o, stderr=subprocess.STDOUT)
    text = log.read_text() if log.exists() else ""
    done = text.endswith("DONE\n")
    print(f"{name}: {count} steps, {'done' if done else 'NOT DONE, see ' + str(out / (name + '.app.log'))}", flush=True)
    return done


def compare(a: Path, b: Path) -> int:
    bad = 0
    names = sorted({p.name for d in (a, b) for p in d.glob("*.txt")})
    for n in names:
        x, y = ((d / n).read_text().splitlines() if (d / n).exists() else [] for d in (a, b))
        if x == y and x:
            continue
        bad += 1
        print(f"--- {n}")
        print("\n".join(list(difflib.unified_diff(x, y, str(a), str(b), lineterm="", n=2))[:40]))
    print(f"{len(names)} cases, {bad} different")
    return 1 if bad or not names else 0


def check(out: Path, names: list = ()) -> int:
    """Every case done, no CACHE line, each log byte for byte its record; or only these cases."""
    bad = 0
    records = [HERE / "records" / f"{n}.txt" for n in names] or sorted((HERE / "records").glob("*.txt"))
    for record in records:
        log = out / record.name
        if not log.exists():
            print(f"{record.stem}: no log")
            bad += 1
            continue
        if not record.exists():
            print(f"{record.stem}: no record")
            bad += 1
            continue
        data = log.read_bytes()
        cache = [l for l in data.decode(errors="replace").splitlines() if l.lstrip().startswith("CACHE ")]
        for line in cache:
            print(f"{record.stem}: {line.strip()}")
        if data != record.read_bytes():
            print(f"{record.stem}: differs from its record (drive.py --compare {HERE / 'records'} {out})")
        bad += bool(cache) or data != record.read_bytes()
    print(f"{len(records)} records, {bad} with a problem")
    return 1 if bad or not records else 0


def main() -> None:
    if sys.argv[1] == "--compare":
        sys.exit(compare(Path(sys.argv[2]), Path(sys.argv[3])))
    if sys.argv[1] == "--only-driver":
        return print(driver(Path(sys.argv[2]).resolve()))
    checking = sys.argv[1] == "--check"
    args = sys.argv[2:] if checking else sys.argv[1:]
    app, out = Path(args[0]).resolve(), Path(args[1]).resolve()
    cases = args[2:] or ([str(c) for c in sorted((HERE / "cases").glob("*.txt"))] if checking else [])
    out.mkdir(parents=True, exist_ok=True)
    ok = True
    with tempfile.TemporaryDirectory() as t:
        lib = driver(Path(t))
        for case in cases:
            if case.startswith("fuzz:"):
                import fuzz
                _, scene, seed, count = case.split(":")
                name, steps = f"fuzz_{scene}_{seed}", fuzz.steps(scene, int(seed), int(count))
            else:
                name, steps = Path(case).stem, Path(case).read_text()
            ok = run(app, out, name, steps, lib) and ok
    if checking:
        ok = check(out, [Path(c).stem for c in args[2:]]) == 0 and ok
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
