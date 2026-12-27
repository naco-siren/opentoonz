#!/usr/bin/env python3
"""Start a program of the app (NextToonz or OpenToonz, tcomposer, tcleanup,
tconverter),
or anything that starts one, without touching the stuff folder in use (macOS).

    run_app.py [options] -- <program> [arguments]
    run_app.py --timeout 0 --guard-only -- ctest ...  # only the write protection

The bundle of a build names the real stuff folder (/Applications/NextToonz/
NextToonz_stuff; /Applications/OpenToonz/OpenToonz_stuff before the rename and
for the official release) in its SystemVar.ini, and the app rewrites the
settings in it at startup. So this is the only way to start one by hand, under lldb, for
sample, ... (doc/nexttoonz_core_noqt.md, section 11.1). It

1. makes a stuff folder of its own (a copy of the repository's stuff/, or
   --stuff) and points the program at it: -TOONZROOT for OpenToonz and
   tcomposer, a SystemVar.ini under the current folder for the others;
2. refuses when that folder is, holds or is inside a protected one: the
   default ones of both names, every folder the bundle's own SystemVar.ini
   names, the app's folders in ~/Library and the projects folders in
   ~/Documents and ~/Desktop, of both names;
3. gives it a home of its own for what macOS keeps per user (CFFIXED_USER_HOME:
   ~/Library/Caches, where the app makes folders for untitled scenes and the
   image cache, Application Support with its crash reports, Documents and
   Desktop, with empty OpenToonz projects folders in them), also with
   --guard-only;
4. runs it under sandbox-exec with writing to the protected folders denied by
   the system, for the program and everything it starts (the program under
   lldb as well), and to the app's own folders in the real ~/Library, and
   first checks that the denial works; the same for the user's preferences,
   where Qt's own file dialog keeps the folder it was in last, for every Qt
   program (com.qtproject.plist): macOS has a service write them, which the
   program does not get to talk to;
5. ends what is left of it when it is done or the time is up: lldb's program
   does not end with lldb.
"""

from __future__ import annotations

import argparse
import atexit
import configparser
import os
import shutil
import signal
import subprocess
import sys
import tempfile
import time
import uuid
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
# Both names: the renamed app (NextToonz) and the official release with the
# owner's settings (OpenToonz). The real ones are never to be touched.
NAMES = ("NextToonz", "OpenToonz")
REAL_STUFF = [Path("/Applications") / n for n in NAMES]
REAL_LIBRARY = [Path.home() / "Library" / f / n for f in ("Caches", "Application Support") for n in NAMES]
# the default projects folders (toonzlib's toonzfolders.cpp): the app sees the
# sandbox's empty Documents and Desktop
REAL_PROJECTS = [Path.home() / f / n for f in ("Documents", "Desktop") for n in NAMES]
REAL_PREFERENCES = Path.home() / "Library/Preferences"
TAKES_TOONZROOT = (*NAMES, "tcomposer")
TAKES_INI = ("tcleanup", "tconverter")
FOLDERS = {"TOONZROOT": "", "OPENTOONZROOT": "", "TOONZCACHEROOT": "/cache",
           "TOONZCONFIG": "/config", "TOONZFXPRESETS": "/fxs", "TOONZLIBRARY": "/library",
           "TOONZPROFILES": "/profiles", "OpenToonzPROFILES": "/profiles",
           "TOONZPROJECTS": "/projects", "TOONZSTUDIOPALETTE": "/studiopalette"}


def refuse(why: str) -> None:
    sys.exit(f"run_app.py: refused: {why}")


def overlap(a: Path, b: Path) -> bool:
    return a == b or a in b.parents or b in a.parents


def ini_folders(program: Path) -> list[Path]:
    """The folders the SystemVar.ini of the program's bundle names."""
    ini = program.parent.parent / "Resources" / "SystemVar.ini"
    if not ini.is_file():
        return []
    parser = configparser.ConfigParser(interpolation=None, strict=False)
    parser.read(ini)
    return [Path(v.strip().strip('"')).resolve() for s in parser.sections()
            for v in parser[s].values() if v.strip().strip('"').startswith("/")]


def profile(protected: list[Path], no_read: bool = False) -> str:
    quoted = " ".join('(subpath "%s")' % str(p).replace("\\", "\\\\").replace('"', '\\"') for p in protected)
    # Without the service CoreFoundation writes the file itself, to the real
    # home whatever CFFIXED_USER_HOME says; so both.
    preferences = ('(deny mach-lookup (global-name "com.apple.cfprefsd.agent") (global-name "com.apple.cfprefsd.daemon"))'
                   f'(deny file-write* (subpath "{REAL_PREFERENCES}"))')
    return f"(version 1)(allow default)(deny file-write* {quoted}){preferences}" + (f"(deny file-read-data {quoted})" if no_read else "")


def check_denied(sandbox: list[str], protected: list[Path], no_read: bool = False) -> None:
    """Opens an existing file of each folder for writing, in the sandbox,
    without writing (or makes one in it when it holds none): it has to be
    refused; with no_read, opening it for reading as well."""
    for folder in protected:
        if not folder.is_dir():
            continue
        found = next((Path(d) / f for d, _, files in os.walk(folder) for f in files
                      if os.access(Path(d) / f, os.W_OK)), None)
        made = None
        if found is None:
            found = made = folder / f"nt-sandbox-{uuid.uuid4().hex}"
        code = ("import os,sys\ntry: os.close(os.open(sys.argv[1], os.O_WRONLY | int(sys.argv[2])))\n"
                "except PermissionError: sys.exit(7)\n")
        rc = subprocess.run([*sandbox, sys.executable, "-c", code, str(found),
                             str(os.O_CREAT if made else 0)]).returncode
        if rc == 7 and no_read and not made:
            rc = subprocess.run([*sandbox, sys.executable, "-c", code.replace("os.O_WRONLY", "os.O_RDONLY"),
                                 str(found), "0"]).returncode
        if made:
            made.unlink(missing_ok=True)
        if rc != 7:
            refuse(f"the sandbox does not protect {folder}")


def check_preferences_denied(sandbox: list[str]) -> None:
    """Sets a preference of a name of its own, in the sandbox: it must not
    arrive."""
    name = f"local.nexttoonz.sandbox.{uuid.uuid4().hex}"
    subprocess.run([*sandbox, "/usr/bin/defaults", "write", name, "a", "1"], capture_output=True)
    there = subprocess.run(["/usr/bin/defaults", "read", name], capture_output=True).returncode == 0
    if there or (REAL_PREFERENCES / f"{name}.plist").exists():
        subprocess.run(["/usr/bin/defaults", "delete", name], capture_output=True)
        (REAL_PREFERENCES / f"{name}.plist").unlink(missing_ok=True)
        refuse("the sandbox does not protect the user's preferences")


def left_over(mark: str) -> list[int]:
    out = subprocess.run(["ps", "-axEww", "-o", "pid=,command="], capture_output=True, text=True,
                         errors="replace").stdout
    return [int(l.split()[0]) for l in out.splitlines() if f"NEXTTOONZ_SANDBOX={mark}" in l]


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--stuff", type=Path, help="a stuff folder to use (default: a fresh copy of the repository's)")
    ap.add_argument("--timeout", type=float,
                    help="seconds, 0: none (default 600; none with --guard-only: ctest has limits of its own, "
                         "and a suite killed half-way looks like one that ran out of memory)")
    ap.add_argument("--lldb", action="append", metavar="COMMAND",
                    help="run it under lldb -b with these commands (repeatable)")
    ap.add_argument("--guard-only", action="store_true",
                    help="only deny the writes; for test suites, which make their own stuff folders")
    ap.add_argument("--no-read", action="store_true", help="deny reading the protected folders too")
    ap.add_argument("--protect", type=Path, action="append", default=[], help="another folder to protect")
    ap.add_argument("command", nargs=argparse.REMAINDER)
    args = ap.parse_args()
    command = args.command[1:] if args.command[:1] == ["--"] else args.command
    if not command:
        ap.error("no program given")
    if sys.platform != "darwin" or not shutil.which("sandbox-exec"):
        refuse("it needs sandbox-exec (macOS); elsewhere give the program a HOME of its own")
    found = shutil.which(command[0])
    if not found:
        refuse(f"no program {command[0]}")
    program = Path(found).resolve()

    protected = {p.resolve() for p in REAL_STUFF + REAL_LIBRARY + REAL_PROJECTS + args.protect}
    work = Path(tempfile.mkdtemp(prefix="nt-sandbox-")).resolve()
    atexit.register(shutil.rmtree, work, ignore_errors=True)
    home = work / "home"
    for folder in ("Library/Caches", "Library/Application Support", "Library/Preferences", "Documents", "Desktop"):
        (home / folder).mkdir(parents=True)
    # made-up projects folders of the official release, which NextToonz lists
    # when they are there (toonzfolders.cpp); the real ones are protected
    for folder in ("Documents", "Desktop"):
        (home / folder / "OpenToonz").mkdir()
    env = dict(os.environ, NEXTTOONZ_SANDBOX=uuid.uuid4().hex, CFFIXED_USER_HOME=str(home))
    cwd = None
    if args.guard_only:
        run = [str(found), *command[1:]]
    else:
        if program.name not in TAKES_TOONZROOT + TAKES_INI:
            refuse(f"{program.name} is not a program of the app (--guard-only runs anything)")
        if any(a.upper().startswith("-TOONZ") for a in command[1:]):
            refuse("the stuff folder is this script's to give (--stuff)")
        protected |= {p for p in ini_folders(program)}
        stuff = (args.stuff or work / "stuff").resolve()
        for p in protected:
            if overlap(stuff, p):
                refuse(f"{stuff} overlaps the protected {p}")
        if args.stuff is None:
            shutil.copytree(REPO / "stuff", stuff, symlinks=True)
            # with the translations its build compiled, which are in the build
            # directory, laid out as stuff/ is (doc/nexttoonz_layout.md, step 4b);
            # a snapshot of a build (local/snapshots) has them next to the bundle
            bundle = next((d for d in program.parents if d.suffix == ".app"), None)
            built = next((d / "stuff" for d in program.parents
                          if (d / "CMakeCache.txt").exists() or (bundle and d == bundle.parent and (d / "stuff").is_dir())), None)
            if built and built.is_dir():
                shutil.copytree(built, stuff, symlinks=True, dirs_exist_ok=True)
        elif not stuff.is_dir():
            refuse(f"{stuff} is not a folder")
        (stuff / "projects").mkdir(exist_ok=True)
        cwd = work / "run"
        # <name>.app/Contents/Resources/SystemVar.ini under the current folder,
        # for the bundle name the core looks for (tenv.cpp), both names
        for name in NAMES:
            ini = cwd / f"{name}.app" / "Contents" / "Resources" / "SystemVar.ini"
            ini.parent.mkdir(parents=True)
            ini.write_text("[General]\n" + "".join(f'{k}="{stuff}{v}"\n' for k, v in FOLDERS.items()))
        run = [str(program), *(["-TOONZROOT", str(stuff)] if program.name in TAKES_TOONZROOT else []), *command[1:]]
        print(f"run_app.py: profiles {stuff / 'profiles'}", file=sys.stderr)

    # A folder inside another protected one adds nothing.
    folders = sorted(p for p in protected if not any(q in p.parents for q in protected))
    sandbox = ["sandbox-exec", "-p", profile(folders, args.no_read)]
    check_denied(sandbox, folders, args.no_read)
    check_preferences_denied(sandbox)
    print(f"run_app.py: no {'reading or ' if args.no_read else ''}writing to " + ", ".join(map(str, folders)), file=sys.stderr)
    if args.lldb:
        # in batch mode a crash skips what is left of the -o commands for the -k ones
        run = ["lldb", "-b", *(x for c in args.lldb for x in ("-o", c)), "-k", "bt 40", "--", *run]

    if args.timeout is None:
        args.timeout = 0 if args.guard_only else 600
    child = subprocess.Popen([*sandbox, *run], env=env, cwd=cwd)
    try:
        rc = child.wait(args.timeout or None)
    except (subprocess.TimeoutExpired, KeyboardInterrupt):
        print(f"run_app.py: stopped, killing everything it started (time is up: --timeout {args.timeout:g})", file=sys.stderr)
        rc = 124
        child.kill()  # (ps shows no environment of the system's own programs)
        child.wait()
    for pid in left_over(env["NEXTTOONZ_SANDBOX"]):
        if pid != os.getpid():
            print(f"run_app.py: ending process {pid}", file=sys.stderr)
            try:
                os.kill(pid, signal.SIGKILL)  # no saving of settings on the way out
            except ProcessLookupError:
                pass
    time.sleep(0.2)
    return rc


if __name__ == "__main__":
    sys.exit(main())
