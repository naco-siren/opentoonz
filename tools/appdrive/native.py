#!/usr/bin/env python3
"""The same steps in the application on AppKit (NextToonzNative) and in the Qt
one, side by side (macOS; doc/nexttoonz_native_shell_tools.md, 7.7).

    native.py [--ratio 1] <NextToonz.app> <NextToonzNative.app> <out> [<case>...]
    native.py --check <NextToonzNative.app> <out>
    native.py --alone [--window WxH] <NextToonzNative.app> <out> <case>...
    native.py --only-driver <folder> <NextToonzNative.app>

A case is a file of steps as drive.py's, of the steps both drivers have
(native_driver.mm); by default all of cases_native/ and those of cases/ that
they can both do (SHARED). Both programs write down
the drawings, the xsheet and what the file would say after each step, and
these have to be the same, word for word, after every one of them. The Qt
application is given Qt's events, the other one NSEvents, at the same places.

--ratio has both draw so many pixels to a point: they go to a screen that is
so, and for 1 they run from copies of their bundles that say they cannot do
better, on whatever screen. The log says what it was. --check runs the native
one through cases_shell/, what only it has (its menus, what it asks, the
keys), and compares with records_shell/; and it compares the canvas after the same
zoom with each of the ways to show it meanwhile (cases_shell/settled.steps): when
two are not the same, both stay in <local>/runs/native-settled/. --alone runs only the native one: for pictures and for times.

The flags of the compiler are taken from the builds that the programs are in.
On a Mac without the build (tools/brix): --driver.
"""

from __future__ import annotations

import argparse
import datetime
import difflib
import hashlib
import os
import plistlib
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import drive

HERE = Path(__file__).resolve().parent
drive.WORK = Path("/private/tmp/nt_appdrive_native")  # beside a run of drive.py's
drive.KEEP_HOME = True
# the lines that say the same in both; the Qt driver also writes down what
# only the Qt application has (selections, signals, the clipboard...)
SAME = re.compile(r"^  (level .*?:|top:|current:|history:|scene:|file |palette |onion: |range: |played |- (level |onion|range)|returned (true|false|nothing)$)")
# in cases of the timeline, which cells or layers are selected as well
SELECTED = re.compile(r"^  selection: (cells .*|columns .*|none)$")
CELLS = re.compile(r"^(cells|columns|move|extend|point|grab) ", re.M)
SHARED = ("drag_extend", "drag_move")
# a step that the driver without Qt does not know: the case is no comparison
UNKNOWN = re.compile(r"^  returned ((?:no such|unknown step|the timeline does not).*)$", re.M)


def driver(work: Path) -> Path:
    lib = work / "native_driver.dylib"
    words = drive.compile_line(["toonz/sources/appkit/CMakeFiles/NextToonzNative.dir/ntappdelegate.mm.o"])
    subprocess.run([*words, "-I", str(drive.SOURCES / "appkit"), "-I", str(drive.REPO), "-dynamiclib",
                    "-undefined", "dynamic_lookup", "-o", str(lib), str(HERE / "native_driver.mm")],
                   cwd=drive.BUILD, check=True)
    return lib


def coarse(app: Path, work: Path) -> Path:
    """A copy of the bundle that gets a pixel to a point."""
    copy = work / app.name
    subprocess.run(["cp", "-Rc", str(app), str(copy)], check=True)
    info = copy / "Contents/Info.plist"
    with open(info, "rb") as f:
        about = plistlib.load(f)
    about["NSHighResolutionCapable"] = False
    with open(info, "wb") as f:
        plistlib.dump(about, f)
    return copy


def written(work: Path) -> dict[str, str]:
    """What the program wrote into the project: each new or changed file by its
    digest, without the time that scenes, .pli and .hst files have in them."""
    found = {}
    for f in sorted((work / "reference_project").rglob("*")):
        name = f.relative_to(work / "reference_project")
        old = drive.PROJECT / name
        if not f.is_file() or (old.exists() and old.read_bytes() == f.read_bytes()):
            continue
        data = f.read_bytes()
        if f.suffix in (".tnz", ".pli", ".hst"):  # (as tools/brix/compare.py)
            data = re.sub(rb"([ \d]\d [A-Z][a-z][a-z] \d\d   )?[ \d]\d:\d\d(:\d\d)?", b"--:--", data)
        found[str(name)] = hashlib.md5(data).hexdigest()[:8]
    return found


def common(log: Path, steps: str) -> list[str]:
    """What both have to say, from START on, and the steps."""
    lines = log.read_text().splitlines() if log.exists() else []
    lines = lines[lines.index("START"):] if "START" in lines else ["no START"]
    cells = CELLS.search(steps)
    return [l.rstrip() for l in lines if not l.startswith("  ") or SAME.match(l) or cells and SELECTED.match(l)]


def seen(qt: Path, native: Path, out: Path) -> None:
    """cases_shell/seen.steps in the Qt application, its window as large as the screen, then in the native one with
    a canvas of that size."""
    steps, window = (HERE / "cases_shell/seen.steps").read_text(), {}
    with tempfile.TemporaryDirectory() as t:
        work = Path(t).resolve()
        for which, app in (("qt", qt), ("native", native)):
            drive.BUILD = app.parents[3]
            lib = (drive if which == "qt" else sys.modules[__name__]).driver(work)
            (out / which).mkdir(parents=True, exist_ok=True)
            drive.run(app, out / which, "seen", steps, lib, {"DRIVE_EXACT": 1, "DRIVE_RATIO": 2, "DRIVE_LIMIT": 250, **window})
            said = [l for l in (out / which / "seen.app.log").read_text(errors="replace").splitlines() if l.startswith("driver: ")]
            print(which + "\n" + "\n".join(l for l in said if "seen," in l), flush=True)
            if which == "qt":
                size = re.search(r"seen, \w+, (\d+) x (\d+)", "\n".join(said))
                window = {"DRIVE_WINDOW": f"{int(size[1]) // 2},{int(size[2]) // 2}"}


def settled(native: Path, out: Path, lib: Path) -> bool:
    """Whether the canvas is the same after a zoom, however it was shown meanwhile."""
    done = drive.run(native, out / "native", "settled", (HERE / "cases_shell/settled.steps").read_text(), lib,
                     {"DRIVE_EXACT": 1, "DRIVE_RATIO": 1, "DRIVE_WINDOW": "1280,800"})
    first, *others = pictures = [out / "native/files" / f"{n}.png" for n in ("tile_by_tile", "all_at_once", "last_picture")]
    if not done or not all(f.is_file() for f in pictures):
        print("settled: no pictures")
        return False
    different = [f for f in others if f.read_bytes() != first.read_bytes()]
    if different and os.environ.get("NT_DRIVE_NO_REPO"):
        print(f"settled: {', '.join(f.stem for f in different)} differs from {first.stem}")
    elif different:
        git = lambda *a: subprocess.run(["git", "-C", str(HERE), "rev-parse", *a], check=True, capture_output=True, text=True).stdout.strip()
        local = Path(os.environ.get("NEXTTOONZ_LOCAL") or Path(git("--path-format=absolute", "--git-common-dir")).parent / "local")
        kept = local / "runs/native-settled" / f"{datetime.datetime.now():%Y-%m-%d_%H%M%S}_{git('--short', 'HEAD')}"
        kept.mkdir(parents=True)
        for f in [*pictures, out / "native/settled.app.log"]:
            shutil.copy(f, kept)
        print(f"settled: {', '.join(f.stem for f in different)} differs from {first.stem}, all are in {kept}")
    else:
        print("settled: the same three times")
    return not different


def main() -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--ratio", type=int, choices=(1, 2), help="pixels to a point (default: the screen's)")
    p.add_argument("--alone", action="store_true")
    p.add_argument("--check", action="store_true")
    p.add_argument("--seen", action="store_true", help="how long until an event is on screen, in both")
    p.add_argument("--driver", type=Path, help="the native driver, compiled already (--only-driver)")
    p.add_argument("--only-driver", type=Path, metavar="FOLDER", help="compile the native driver into it, and no more")
    p.add_argument("--window", help="the native window's size inside, in points, WxH")
    p.add_argument("args", nargs="+")
    a = p.parse_args()
    if a.check:
        a.alone, a.ratio, a.window = True, 1, "1280x800"
    if a.only_driver:
        drive.BUILD = Path(a.args[0]).resolve().parents[3]
        return print(driver(a.only_driver.resolve()))
    if a.seen:
        return seen(*(Path(x).resolve() for x in a.args))
    qt = None if a.alone else Path(a.args.pop(0)).resolve()
    native, out = Path(a.args[0]).resolve(), Path(a.args[1]).resolve()
    cases = [Path(c) for c in a.args[2:]] or sorted((HERE / ("cases_shell" if a.check else "cases_native")).glob("*.txt"))
    if not a.args[2:] and not a.check:
        cases += [HERE / "cases" / f"{n}.txt" for n in SHARED]
    bad = 0
    with tempfile.TemporaryDirectory() as t:
        work = Path(t).resolve()
        drive.BUILD = native.parents[3]
        libs = {"native": a.driver.resolve() if a.driver else driver(work)}
        if qt:
            drive.BUILD = qt.parents[3]
            libs["qt"] = drive.driver(work)
        apps = {"native": native, "qt": qt}
        if a.ratio == 1:
            apps = {k: coarse(v, work) if v else None for k, v in apps.items()}
        more = {"DRIVE_EXACT": 1, **({"DRIVE_RATIO": a.ratio} if a.ratio else {})}
        window = {"DRIVE_WINDOW": a.window.replace("x", ",")} if a.window else {}
        for case in cases:
            steps, name = case.read_text(), case.stem
            logs = {}
            for which in libs:
                (out / which).mkdir(parents=True, exist_ok=True)
                log = out / which / f"{name}.txt"
                for i, part in enumerate(re.split(r"^again\n", steps, flags=re.M)):
                    first = log.read_text() if i else ""
                    if not drive.run(apps[which], out / which, name, part, libs[which],
                                     {**more, **(window if which == "native" and not i else {})}, again=i > 0):
                        bad += 1
                    if i:  # the window as it was left
                        log.write_text(first + "again\n" + (log.read_text() if log.exists() else ""))
                logs[which] = common(out / which / f"{name}.txt", steps) + [
                    f"wrote {f} {digest}" for f, digest in written(drive.WORK).items()]
                shutil.rmtree(out / which / "wrote" / name, ignore_errors=True)
                shutil.copytree(drive.WORK / "reference_project", out / which / "wrote" / name)
                said = (out / which / f"{name}.app.log").read_text(errors="replace")
                print("\n".join(l for l in said.splitlines() if l.startswith("driver: ")), flush=True)
            if a.check:
                text = (out / "native" / f"{name}.txt").read_text()
                record = HERE / "records_shell" / f"{name}.txt"
                if not record.exists():
                    bad += 1
                    print(f"{name}: there is no records_shell/{name}.txt")
                elif text != record.read_text():
                    bad += 1
                    print(f"{name}: differs from records_shell/{name}.txt")
            for what in UNKNOWN.findall((out / "native" / f"{name}.txt").read_text()) if qt else []:
                bad += 1
                print(f"{name}: NOT DONE in the application without Qt: {what}")
            if qt and (logs["qt"] != logs["native"] or len(logs["qt"]) < 5):
                bad += 1
                print(f"--- {name}: DIFFERENT")
                print("\n".join(list(difflib.unified_diff(logs["qt"], logs["native"], "Qt", "AppKit", lineterm="", n=2))[:60]))
            elif qt:
                print(f"{name}: the same, {sum(l.startswith('  level') for l in logs['qt'])} times a level changed", flush=True)
        if a.check and not settled(apps["native"], out, libs["native"]):
            bad += 1
    print(f"{len(cases) + a.check} cases, {bad} with a problem")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
