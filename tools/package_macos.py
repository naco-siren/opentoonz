#!/usr/bin/env python3
"""A bundle that runs without Homebrew, to carry to another Mac (macOS).

    tools/package_macos.py make [--build build/dev]
    tools/package_macos.py native <folder> [--build build/noqt]
    tools/package_macos.py qt <folder> [--build build/dev]
    tools/package_macos.py check <NextToonz.app>

INTERNAL: for our own machines and the test Mac, not to be given to anybody
(doc/nexttoonz_macos_min.md: the licences, no signature, no notarisation).

make: a copy of the build's bundle in <local>/snapshots/<date>_<commit>_package_INTERNAL/,
with, as the packaging steps of .github/workflows/workflow_macos.yml do it:
    portablestuff/        stuff/ as it is committed, and the translations
    Contents/Frameworks   Qt (macdeployqt) and every Homebrew library that
                          something in the bundle loads, with their paths
    Contents/PlugIns      Qt's plugins
and the licences of those libraries in portablestuff/doc/LICENSE/homebrew. Then
the check, and NextToonz_INTERNAL_<commit>.zip next to it. Nothing is
downloaded or compiled, and Homebrew's files are only read.

native: NextToonzNative.app with the Homebrew libraries it loads, into a folder;
for tools/brix, without stuff/ and the licences. qt: the same with NextToonz.app
and Qt.

check: every program and library in the bundle, whatever loads it.
    An error, exit status 1: a path that leads out of the bundle (but for the
    system's own), something it loads that is not there.
    A list, no error: files made for a newer macOS than the one we say we run
    on (macos_min of tools/setup/versions.env).
"""

import argparse
import datetime
import os
import plistlib
import re
import shutil
import subprocess
import sys
import tarfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO / "tools"))
from snapshot import git, languages, LRELEASE  # noqa: E402

BREW = Path("/usr/local") if Path("/usr/local/Cellar").is_dir() else Path("/opt/homebrew")
QT = BREW / "opt/qt@5"
TOOLS = ("tcleanup", "tcomposer", "tconverter", "tfarmcontroller", "tfarmserver")
SYSTEM = ("/usr/lib/", "/System/Library/")
MAGIC = {bytes.fromhex(m) for m in ("cffaedfe", "cefaedfe", "cafebabe", "feedfacf")}


def run(*args, **more) -> str:
    return subprocess.run([str(a) for a in args], check=True, capture_output=True, text=True, **more).stdout


def oldest() -> str:
    return re.search(r"^macos_min=(\S+)", (REPO / "tools/setup/versions.env").read_text(), re.M)[1]


def machos(app: Path) -> list[Path]:
    """The programs and libraries, each file once."""
    out = []
    for f in sorted(app.rglob("*")):
        if f.is_file() and not f.is_symlink() and f.stat().st_size > 4096:
            with open(f, "rb") as o:
                if o.read(4) in MAGIC:
                    out.append(f)
    return out


class Macho:
    """What a file loads, where it looks, which macOS it was made for."""

    def __init__(self, file: Path):
        self.file, self.id, self.loads, self.rpaths, self.min = file, None, [], [], "0"
        for c in re.split(r"^Load command \d+$", run("otool", "-l", file), flags=re.M)[1:]:
            kind = re.search(r"cmd (\S+)", c)[1]
            if kind == "LC_ID_DYLIB":
                self.id = re.search(r"^ +name (.*) \(offset", c, re.M)[1]
            elif kind in ("LC_LOAD_DYLIB", "LC_LOAD_WEAK_DYLIB", "LC_REEXPORT_DYLIB", "LC_LAZY_LOAD_DYLIB"):
                self.loads.append(re.search(r"^ +name (.*) \(offset", c, re.M)[1])
            elif kind == "LC_RPATH":
                self.rpaths.append(re.search(r"^ +path (.*) \(offset", c, re.M)[1])
            elif kind == "LC_BUILD_VERSION":
                self.min = re.search(r"minos (\S+)", c)[1]
            elif kind == "LC_VERSION_MIN_MACOSX":
                self.min = re.search(r"version (\S+)", c)[1]


def inside(path: str, m: Macho, app: Path) -> list[Path]:
    """Where a path of a load command leads for a program of the bundle."""
    macos = app / "Contents/MacOS"

    def plain(p: str) -> Path:
        return Path(os.path.normpath(p.replace("@executable_path", str(macos)).replace("@loader_path", str(m.file.parent))))

    if path.startswith("@rpath/"):
        # a library's own and those of the program that loaded it
        with open(app / "Contents/Info.plist", "rb") as f:
            rpaths = m.rpaths + Macho(macos / plistlib.load(f)["CFBundleExecutable"]).rpaths
        return [plain(r + path[len("@rpath"):]) for r in rpaths]
    return [plain(path)]


def version(v: str) -> tuple:
    return tuple(int(n) for n in v.split("."))


def check(app: Path) -> int:
    app = app.resolve()
    bad, newer, files = [], {}, machos(app)
    for f in files:
        m, name = Macho(f), f.relative_to(app)
        for path in m.loads + ([m.id] if m.id else []):
            if path.startswith(SYSTEM) or (path == m.id and path.startswith("@")):
                continue
            to = inside(path, m, app)
            if not any(app in t.parents and t.exists() for t in to):
                bad.append(f"{name}: {'is called' if path == m.id else 'loads'} {path}")
        for r in m.rpaths:
            if app not in [inside(r + "/x", m, app)[0], *inside(r + "/x", m, app)[0].parents]:
                bad.append(f"{name}: looks in {r}")
        if version(m.min) > version(oldest()):
            newer.setdefault(m.min, []).append(f.name)
    print(f"{len(files)} programs and libraries, {len(bad)} paths out of the bundle")
    for b in bad:
        print("  " + b)
    print(f"made for a newer macOS than {oldest()}: {sum(map(len, newer.values()))}")
    for v in sorted(newer, key=version):
        print(f"  {v}: {' '.join(sorted(newer[v]))}")
    return 1 if bad else 0


def change(f: Path, *args) -> None:
    subprocess.run(["install_name_tool", *map(str, args), str(f)], check=True, stderr=subprocess.DEVNULL)


def bring(app: Path) -> set[Path]:
    """Copies in what is still loaded from Homebrew, until nothing is; gives back the packages."""
    frameworks, packages = app / "Contents/Frameworks", set()
    frameworks.mkdir(exist_ok=True)
    done: set[Path] = set()
    while todo := [f for f in machos(app) if f not in done]:
        for f in todo:
            done.add(f)
            m = Macho(f)
            for path in m.loads:
                if path.startswith(SYSTEM):
                    continue
                if any(app in t.parents and t.exists() for t in inside(path, m, app)):
                    continue
                name = Path(path).name
                to = frameworks / name
                if not to.exists():
                    # by its path, or where its loader or Homebrew has it
                    places = [t for t in inside(path, m, app)] + sorted(BREW.glob(f"opt/*/lib/{name}"))
                    source = next((p for p in places if p.exists()), None)
                    if not source:
                        sys.exit(f"package_macos.py: {f.name} loads {path}, which is nowhere")
                    shutil.copy(source.resolve(), to)
                    to.chmod(0o755)
                    change(to, "-id", f"@executable_path/../Frameworks/{name}")
                    packages.add(source.resolve())
                change(f, "-change", path, f"@executable_path/../Frameworks/{name}")
            # (nothing outside is looked for any more)
            for r in m.rpaths:
                if app not in inside(r + "/x", m, app)[0].parents:
                    change(f, "-delete_rpath", r)
            if m.id and not m.id.startswith("@"):
                change(f, "-id", f"@executable_path/{os.path.relpath(f, app / 'Contents/MacOS')}")
    return packages


def licences(files: set[Path], to: Path) -> list[str]:
    """The texts Homebrew has with the packages these files are of; those without."""
    without = []
    for keg in sorted({Path(*f.parts[:f.parts.index("Cellar") + 3]) for f in files if "Cellar" in f.parts}):
        texts = [t for t in keg.iterdir() if re.match(r"(?i)(licen[sc]e|copying|copyright|notice|l?gpl.*\.txt$)", t.name)]
        texts += [t for t in keg.glob("share/doc/**/*") if t.is_file() and re.match(r"(?i)(licen[sc]e|copying)", t.name)]
        for t in texts:
            if t.is_file():
                (to / keg.parent.name).mkdir(parents=True, exist_ok=True)
                shutil.copy(t, to / keg.parent.name / t.name)
        if not texts:
            without.append(keg.parent.name)
    return without


def native(build: Path, to: Path) -> int:
    source, app = build.resolve() / "toonz/sources/appkit/NextToonzNative.app", to.resolve() / "NextToonzNative.app"
    if not source.is_dir() or app.exists():
        sys.exit(f"package_macos.py: no {source}, or {app} is there already")
    subprocess.run(["cp", "-Rc", str(source), str(app)], check=True)
    bring(app)
    for f in machos(app):
        if f.name != app.stem:  # (as make does it)
            subprocess.run(["codesign", "--force", "--sign", "-", str(f)], check=True, stderr=subprocess.DEVNULL)
    return check(app)


def with_qt(build: Path, to: Path) -> tuple[Path, set[Path]]:
    """A copy of the build's NextToonz.app in that folder, with all it loads; and where that is from."""
    source, app = build.resolve() / "toonz/sources/toonz/NextToonz.app", to.resolve() / "NextToonz.app"
    deploy = QT / "bin/macdeployqt"
    for need in (source / "Contents/MacOS/NextToonz", deploy):
        if not need.exists():
            sys.exit(f"package_macos.py: no {need}")
    if app.exists():
        sys.exit(f"package_macos.py: {app} is there already")
    subprocess.run(["cp", "-Rc", str(source), str(app)], check=True)
    before = {f.name for f in machos(app)}
    subprocess.run([str(deploy), str(app), "-verbose=0", "-always-overwrite",
                    *(f"-executable={app}/Contents/MacOS/{t}" for t in TOOLS)], check=True)
    brought = bring(app)
    # those macdeployqt took, by their names
    for f in machos(app):
        if f.name not in before and "PlugIns" not in f.parts:
            brought |= {p.resolve() for p in BREW.glob(f"opt/*/lib/{f.name}")}
    brought.add((QT / "lib/QtCore.framework/QtCore").resolve())
    # A changed file has no valid signature any more, which Apple's processors
    # want of each. (The bundle as a whole cannot have one: portablestuff is
    # not under Contents.)
    for f in machos(app):
        if f != app / "Contents/MacOS/NextToonz":
            subprocess.run(["codesign", "--force", "--sign", "-", str(f)], check=True, stderr=subprocess.DEVNULL)
    return app, brought


def make(build: Path) -> int:
    if git("status", "--porcelain", "--untracked-files=no"):
        print("package_macos.py: this checkout has changes that are not committed", file=sys.stderr)
    commit = git("rev-parse", "--short", "HEAD")
    local = Path(os.environ.get("NEXTTOONZ_LOCAL") or Path(git("rev-parse", "--path-format=absolute", "--git-common-dir")).parent / "local")
    to = local / "snapshots" / f"{datetime.date.today()}_{commit}_package_INTERNAL"
    if to.exists():
        sys.exit(f"package_macos.py: {to} is there already")
    to.mkdir(parents=True)
    app, brought = with_qt(build, to)

    # what is committed, not what lies about in this checkout
    archive = subprocess.Popen(["git", "-C", str(REPO), "archive", "HEAD", "stuff"], stdout=subprocess.PIPE)
    with tarfile.open(fileobj=archive.stdout, mode="r|") as tar:
        tar.extractall(to, filter="data")
    if archive.wait():
        sys.exit("package_macos.py: git archive failed")
    stuff = app / "portablestuff"
    (to / "stuff").rename(stuff)
    for code, name in languages().items():
        folder = stuff / "config/loc" / name
        folder.mkdir(parents=True, exist_ok=True)
        for ts in sorted((REPO / "toonz/sources/translations" / code).glob("*.ts")):
            subprocess.run([LRELEASE, "-silent", str(ts), "-qm", str(folder / f"{ts.stem}.qm")], check=True)

    without = licences(brought, stuff / "doc/LICENSE/homebrew")
    if without:
        print("no licence text in Homebrew's folder of: " + " ".join(without))

    status = check(app)
    if status == 0:
        packed = to / f"NextToonz_INTERNAL_{commit}.zip"
        subprocess.run(["ditto", "-c", "-k", "--keepParent", str(app), str(packed)], check=True)
        print(f"{packed}: {packed.stat().st_size // 10**6} MB")
    print(app)
    return status


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="what", required=True)
    sub.add_parser("make").add_argument("--build", type=Path, default=REPO / "build/dev")
    sub.add_parser("check").add_argument("app", type=Path)
    for what, where in (("native", "build/noqt"), ("qt", "build/dev")):
        n = sub.add_parser(what)
        n.add_argument("--build", type=Path, default=REPO / where)
        n.add_argument("to", type=Path)
    args = ap.parse_args()
    if args.what == "native":
        return native(args.build, args.to)
    if args.what == "qt":
        return check(with_qt(args.build, args.to)[0])
    return make(args.build) if args.what == "make" else check(args.app)


if __name__ == "__main__":
    sys.exit(main())
