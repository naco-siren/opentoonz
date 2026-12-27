#!/usr/bin/env python3
"""Keep a build of the app in local/snapshots, to compare with or to try by hand (macOS).

    tools/snapshot.py <name> [--build build/dev]

Makes local/snapshots/<date>_<commit>_<name>/ in the machine-local root that
every worktree shares: the bundle, and stuff/config/loc with the interface's
translations, compiled from this checkout (the dev preset compiles none), where
tools/sandbox/run_app.py looks for them. Prints the command that starts it, in
its sandbox: it is the only way to start one (never by double click). Refuses
when the folder is there already.
"""

import argparse
import datetime
import os
import re
import shlex
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO / "tools/sidebyside"))
from apps import LRELEASE  # noqa: E402


def git(*args: str) -> str:
    return subprocess.run(["git", "-C", str(REPO), *args], check=True, capture_output=True, text=True).stdout.strip()


def languages() -> dict[str, str]:
    """The translations' folders and the interface's names for them, from the build's own two lists."""
    text = (REPO / "toonz/sources/CMakeLists.txt").read_text(encoding="utf-8")
    codes = re.search(r"set\(LANG_CODES\s+([^)]*?)\s*\)", text)[1].split()
    names = re.findall(r'"([^"]+)"', re.search(r"set\(LANG_DISPLAY_NAMES\s+([^)]*?)\s*\)", text)[1])
    assert len(codes) == len(names)
    return dict(zip(codes, names))


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("name")
    ap.add_argument("--build", type=Path, default=REPO / "build/dev")
    args = ap.parse_args()
    app = args.build.resolve() / "toonz/sources/toonz/NextToonz.app"
    if not (app / "Contents/MacOS/NextToonz").exists():
        sys.exit(f"snapshot.py: no {app}: build it first")
    if not LRELEASE:
        sys.exit("snapshot.py: no lrelease (Homebrew's qt@5)")
    local = os.environ.get("NEXTTOONZ_LOCAL") or Path(git("rev-parse", "--path-format=absolute", "--git-common-dir")).parent / "local"
    to = Path(local) / "snapshots" / f"{datetime.date.today()}_{git('rev-parse', '--short', 'HEAD')}_{args.name}"
    if to.exists():
        sys.exit(f"snapshot.py: {to} is there already")
    if git("status", "--porcelain", "--untracked-files=no"):
        print("snapshot.py: this checkout has changes that are not committed", file=sys.stderr)
    to.mkdir(parents=True)
    subprocess.run(["cp", "-Rc", str(app), str(to)], check=True)
    for code, name in languages().items():
        folder = to / "stuff/config/loc" / name
        folder.mkdir(parents=True)
        for ts in sorted((REPO / "toonz/sources/translations" / code).glob("*.ts")):
            subprocess.run([LRELEASE, "-silent", str(ts), "-qm", str(folder / f"{ts.stem}.qm")], check=True)
    print(f"{to}\nto start it, from any checkout of the repository:")
    print("  " + shlex.join(["tools/sandbox/run_app.py", "--timeout", "0", "--", str(to / app.name / "Contents/MacOS/NextToonz")]))


if __name__ == "__main__":
    main()
