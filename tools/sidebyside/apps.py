"""An application to compare, in a sandbox, at the other end of two pipes.

Every start goes through start(): what has to hold before it is checked then,
what has to hold after it in stop(), and both are written down for the report.
A check that fails before means that nothing is started.
"""

from __future__ import annotations

import ctypes
import getpass
import io
import json
import os
import select
import shutil
import subprocess
import sys
import tarfile
import time
from dataclasses import dataclass, field
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
RUN_APP = REPO / "tools/sandbox/run_app.py"
PROJECT = REPO / "toonz/sources/tests/fixtures/reference_project"
sys.path.insert(0, str(RUN_APP.parent))
import run_app  # noqa: E402

PROTECTED = [run_app.REAL_STUFF, *run_app.REAL_LIBRARY]
USER = getpass.getuser()
# of whoever uses the stuff folder that is copied
PERSONAL = shutil.ignore_patterns("env", "personal", "settings.*", "sandbox", "cache", "*_history.txt", ".DS_Store", "*.log")
PREFERENCES = "[General]\nlatestVersionCheckEnabled=false\nstartupPopupEnabled=false\n"


class NotStarted(Exception):
    """A check before the start failed."""


class Stopped(Exception):
    """The application is gone, or does not answer."""


def system_clipboard() -> int:
    """How often the system's clipboard has changed."""
    ctypes.CDLL("/System/Library/Frameworks/AppKit.framework/AppKit")
    objc = ctypes.CDLL("/usr/lib/libobjc.A.dylib")
    objc.objc_getClass.restype = objc.sel_registerName.restype = ctypes.c_void_p
    objc.objc_getClass.argtypes = objc.sel_registerName.argtypes = [ctypes.c_char_p]
    send = ctypes.CFUNCTYPE(ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p)(("objc_msgSend", objc))
    board = send(objc.objc_getClass(b"NSPasteboard"), objc.sel_registerName(b"generalPasteboard"))
    return send(board, objc.sel_registerName(b"changeCount")) or 0


def listing() -> dict[str, tuple[int, int]]:
    """Every file and folder of the protected folders, with size and time."""
    found = {}
    for top in PROTECTED:
        for folder, _, files in os.walk(top):
            for p in (folder, *(os.path.join(folder, f) for f in files)):
                s = os.lstat(p)
                found[p] = (s.st_size, s.st_mtime_ns)
    return found


def crash_reports() -> set[str]:
    folder = Path.home() / "Library/Logs/DiagnosticReports"
    return {p.name for p in folder.glob("OpenToonz*")} if folder.is_dir() else set()


@dataclass
class App:
    """One of the sides: a bundle and the stuff folder that goes with it.

    stuff: a folder, or git:<commit> for the one of the repository then.
    """

    label: str
    bundle: Path
    stuff: str
    home: Path = field(default=None)     # of this run: the copy of the bundle, the pristine stuff

    @staticmethod
    def parse(text: str) -> "App":
        label, rest = text.split("=", 1)
        bundle, stuff = rest.rsplit(",", 1)
        return App(label, Path(bundle).resolve(), stuff)

    @property
    def program(self) -> Path:
        return self.home / "OpenToonz.app/Contents/MacOS/OpenToonz"

    @property
    def stuff_folder(self) -> Path:
        return self.home / "stuff"

    def prepare(self, home: Path) -> None:
        """Copies of the bundle and of the stuff, which name nothing outside."""
        self.home = home
        home.mkdir(parents=True)
        subprocess.run(["cp", "-Rc", str(self.bundle), str(home / "OpenToonz.app")], check=True)
        pristine = home / "stuff.pristine"
        if self.stuff.startswith("git:"):
            tar = subprocess.run(["git", "-C", str(REPO), "archive", self.stuff[4:], "stuff"], capture_output=True, check=True).stdout
            with tarfile.open(fileobj=io.BytesIO(tar)) as t:
                t.extractall(home, filter="data")
            (home / "stuff").rename(pristine)
        else:
            shutil.copytree(self.stuff, pristine, ignore=PERSONAL, symlinks=True)
            shutil.rmtree(pristine / "projects", ignore_errors=True)  # the person's
        (pristine / "projects").mkdir(exist_ok=True)
        layouts = pristine / "profiles/layouts"
        for folder in (layouts / f"settings.{USER}", layouts / f"personal/Default.{USER}"):
            folder.mkdir(parents=True)
        (layouts / f"settings.{USER}/preferences.ini").write_text(PREFERENCES)
        # the same room for all: the drawing tools, the viewer, the xsheet
        (layouts / f"personal/Default.{USER}/layouts.txt").write_text("room1.ini \n")
        shutil.copy(HERE / "room.ini", layouts / f"personal/Default.{USER}/room1.ini")
        # (the cache folder can be given by this file only)
        ini = home / "OpenToonz.app/Contents/Resources/SystemVar.ini"
        ini.write_text("[General]\n" + "".join(f'{k}="{self.stuff_folder}{v}"\n' for k, v in run_app.FOLDERS.items()))
        core = self.program.parent / "libtnzcore.dylib"
        subprocess.run(["clang++", "-std=c++17", "-arch", "x86_64" if "x86_64" in subprocess.run(
            ["lipo", "-archs", str(core)], capture_output=True, text=True).stdout else "arm64",
            str(HERE / "paths.cpp"), str(core), "-o", str(self.program.parent / "nt_paths")], check=True, capture_output=True)


class Session:
    """The application running one case."""

    def __init__(self, app: App, hands: Path, scene: str, results: Path, limit: int):
        self.app, self.hands, self.scene, self.results, self.limit = app, hands, scene, results, limit
        self.checks: list[dict] = []
        self.child = self.to = self.back = None
        self.buffer = b""

    def check(self, when: str, what: str, ok: bool, detail: str = "") -> bool:
        self.checks.append({"when": when, "what": what, "ok": bool(ok), "detail": detail})
        return ok

    # ---- before

    def checks_before(self) -> None:
        app, home = self.app, self.app.home.resolve()
        self.check("before", "the library for input and pictures is built and checked", self.hands.is_file(), str(self.hands))
        self.check("before", "the copies are not in a protected folder",
                   not any(run_app.overlap(home, p.resolve()) for p in PROTECTED), str(home))
        named = run_app.ini_folders(app.program)
        outside = [str(p) for p in named if home not in p.parents]
        self.check("before", "SystemVar.ini of the copied bundle names the sandbox only", named and not outside, "; ".join(outside))
        probe = subprocess.run([sys.executable, str(RUN_APP), "--guard-only", "--no-read", "--timeout", "30", "--",
                                str(app.program.parent / "nt_paths"), str(app.program), str(app.stuff_folder)],
                               capture_output=True, text=True, cwd=home)
        paths = dict(l.split("=", 1) for l in probe.stdout.splitlines() if "=" in l)
        # (Since Phase 2 the core reads SystemVar.ini by what the application
        # gives it for that, which the probe does not have: such a path is
        # empty here, and the file checked above decides.)
        by_file = [k for k, v in paths.items() if not v]
        outside = [f"{k}={v}" for k, v in paths.items() if v and home not in Path(v).resolve().parents]
        self.check("before", "the application's own core resolves every folder to the sandbox",
                   probe.returncode == 0 and len(paths) == 8 and not outside and set(by_file) <= {"CACHEROOT"},
                   "; ".join(outside) or probe.stderr[-300:] * (len(paths) != 8) or "".join(f"{k}: by SystemVar.ini" for k in by_file))
        bad = [c for c in self.checks if not c["ok"]]
        if bad:
            raise NotStarted("; ".join(f"{c['what']}: {c['detail']}" for c in bad))

    def start(self) -> None:
        app, home = self.app, self.app.home
        self.results.mkdir(parents=True, exist_ok=True)
        for name in ("stuff", "project"):
            shutil.rmtree(home / name, ignore_errors=True)
        subprocess.run(["cp", "-Rc", str(home / "stuff.pristine"), str(app.stuff_folder)], check=True)
        shutil.copytree(PROJECT, home / "project/reference_project")
        self.checks_before()

        self.reports, self.clipboard, self.real = crash_reports(), system_clipboard(), listing()
        pipes = [home / "to_hands", home / "from_hands"]
        for p in pipes:
            p.unlink(missing_ok=True)
            os.mkfifo(p)
        self.back = os.open(pipes[1], os.O_RDONLY | os.O_NONBLOCK)
        self.to = os.open(pipes[0], os.O_RDWR)
        # through Python: the system takes DYLD_INSERT_LIBRARIES away on the way through sandbox-exec
        start = ("import os,sys; os.environ.update(DYLD_INSERT_LIBRARIES=sys.argv[1],HANDS_IN=sys.argv[2],"
                 "HANDS_OUT=sys.argv[3]); os.execv(sys.argv[4],sys.argv[4:])")
        self.log = open(self.results / "app.log", "w")
        self.child = subprocess.Popen(
            [sys.executable, str(RUN_APP), "--guard-only", "--no-read", "--timeout", str(self.limit), "--", sys.executable, "-c", start,
             str(self.hands), *map(str, pipes), str(app.program), "-TOONZROOT", str(app.stuff_folder),
             str(home / f"project/reference_project/scenes/{self.scene}.tnz")], cwd=home, stdout=self.log, stderr=subprocess.STDOUT)
        self.read(60)
        self.pid = self.ask("windows")["pid"]

    # ---- talking

    def read(self, seconds: float) -> dict:
        end = time.time() + seconds
        while b"\n" not in self.buffer:
            if self.child.poll() is not None:
                raise Stopped(f"the application ended (see {self.results / 'app.log'})")
            if time.time() > end:
                raise Stopped("the application does not answer")
            if select.select([self.back], [], [], 0.2)[0]:
                got = os.read(self.back, 1 << 20)
                self.buffer += got
                if not got:
                    time.sleep(0.05)  # (nobody at the other end yet, or any more)
        line, self.buffer = self.buffer.split(b"\n", 1)
        return json.loads(line)

    def ask(self, *words) -> dict:
        os.write(self.to, ("\t".join(str(w) for w in words) + "\n").encode())
        reply = self.read(90)
        if "error" in reply:
            raise Stopped(f"{words[0]}: {reply['error']}")
        return reply

    # ---- after

    def stop(self) -> None:
        if self.child is None:
            return
        info = {}
        try:
            info = self.ask("windows")
            opened = subprocess.run(["lsof", "-p", str(self.pid), "-Fn"], capture_output=True, text=True).stdout.splitlines()
            outside = sorted({l[1:] for l in opened if any(l[1:].startswith(str(p) + "/") for p in PROTECTED)})
            self.check("after", "it has no file of the real folders open", not outside, "; ".join(outside))
            os.write(self.to, b"end\n")
        except (Stopped, OSError) as e:
            self.check("after", "it was still there at the end", False, str(e))
        try:
            self.child.wait(20)
        except subprocess.TimeoutExpired:
            self.child.terminate()
            self.child.wait()
        self.log.close()
        os.close(self.to)
        os.close(self.back)
        left = subprocess.run(["pgrep", "-f", str(self.app.home)], capture_output=True, text=True).stdout.split()
        self.check("after", "no process of it is left", not left, " ".join(left))
        new = listing()
        changed = sorted(p for p in new.keys() | self.real.keys() if new.get(p) != self.real.get(p))
        self.check("after", "nothing is new or changed in the real folders", not changed, "; ".join(changed[:5]))
        count = system_clipboard()
        self.check("after", "the system's clipboard was not touched", count == self.clipboard,
                   "" if count == self.clipboard else "it changed during the run; perhaps by the person at the machine")
        new_reports = sorted(crash_reports() - self.reports)
        self.check("after", "no crash report", not new_reports, "; ".join(new_reports))
        guard = (self.results / "app.log").read_text(errors="replace")
        self.check("after", "the system denied it the real folders, for reading and writing",
                   "no reading or writing to" in guard)
        self.active = info.get("activeSeconds")
