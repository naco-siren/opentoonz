#!/usr/bin/env python3
"""The same steps in several versions of the application, side by side (macOS).

    sidebyside.py run [--out DIR] [--app LABEL=BUNDLE,STUFF ...] [--load N] [--patience MINUTES] <case>...
    sidebyside.py report <DIR>      # compare again, without running

STUFF is a folder, or git:<commit> for the stuff/ of that commit. The first
--app is what is compared with (the official release), the last one is what is
being examined; one in between only tells whose a difference is. See README.md.

Before every case it waits while the machine is busy (its load average over a
minute above --load, twice its cores), for --patience minutes at most; then the
case does not run. A case that fails runs once more, in DIR/again: what failed
one time only is unstable, not a failure.

Needs numpy and Pillow: run it with local/cache/venv/bin/python.
"""

from __future__ import annotations

import argparse
import datetime
import filecmp
import json
import os
import shutil
import sys
import tempfile
import threading
import time
import traceback
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent / "nt")]
import build  # noqa: E402
from apps import App, Crashed, NotStarted, Session, Stopped, project_files  # noqa: E402
from ntpy.paths import default_run_dir, git_head  # noqa: E402
from steps import Hand, parse  # noqa: E402


def keep_files(project: Path, to: Path) -> None:
    """What the case made or changed in the project."""
    given = project_files()
    for p in project.rglob("*"):
        rel = p.relative_to(project)
        if p.is_file() and not (rel in given and filecmp.cmp(p, given[rel], shallow=False)):
            (to / rel).parent.mkdir(parents=True, exist_ok=True)
            shutil.copy(p, to / rel)


def run_one(app: App, library: Path, case: dict, folder: Path) -> None:
    session = Session(app, library, case, folder, limit=240 + 30 * len(case["steps"]))
    hand = Hand(session, case, keep_files)
    stopped = crashed = None
    try:
        session.start()
        hand.run()
    except Crashed:
        crashed = {"after": hand.records[-1]["step"] if hand.records else "the start", "n": len(hand.records) - 1, "log": session.crash}
    except (NotStarted, Stopped) as e:
        stopped = f"{type(e).__name__}: {e}"
    except Exception:
        stopped = traceback.format_exc()
    finally:
        session.stop()
        if session.crash and not crashed:
            crashed = {"after": "the end", "n": len(hand.records) - 1, "log": session.crash}
    (folder / "files").mkdir(parents=True, exist_ok=True)
    if not crashed and not any(l.split()[0] in ("save", "keep", "menus") for l in case["steps"]) and (not stopped or "NotStarted" not in stopped):
        keep_files(app.home / "project/reference_project", folder / "files")
    text = json.dumps({"records": hand.records, "checks": session.checks, "stopped": stopped, "crashed": crashed,
                       "active": getattr(session, "active", None)}, indent=1, ensure_ascii=False)
    (folder / "run.json").write_text(text.replace(str(app.home), "<sandbox>"))


def quiet_enough(limit: float, patience: float, load=lambda: os.getloadavg()[0], sleep=time.sleep,
                 clock=time.monotonic) -> tuple[bool, float]:
    """Waits while the load average is above limit, patience seconds at most:
    whether it came down, and the last load seen. (The pictures and the drags
    of a busy machine come late: strokes lose points, a menu misses its
    selection, 2026-12-23 at a load of 114 on 16 cores.)"""
    end = clock() + patience
    while True:
        now = load()
        if now <= limit:
            return True, now
        if clock() >= end:
            return False, now
        sleep(max(0.0, min(15.0, end - clock())))


def run_cases(out: Path, apps: list, library: Path | None, cases: list[dict], waiting) -> None:
    """The cases in all versions at once, one case after the other, into out.
    waiting() says whether the machine is quiet enough to start one, and why
    not; a case that does not start is in run.json as skipped."""
    out.mkdir(parents=True)
    infos = [{"name": c["name"], "about": " ".join(c["about"]), "scene": c["scene"], "expected": c["expected"]} for c in cases]

    def write():
        (out / "run.json").write_text(json.dumps({
            "when": datetime.datetime.now().isoformat(timespec="minutes"), "tool": git_head(),
            "apps": [{"label": a.label, "bundle": str(a.bundle), "stuff": a.stuff} for a in apps],
            "cases": infos}, indent=1, ensure_ascii=False))
    write()
    for case, info in zip(cases, infos):
        print(case["name"], flush=True)
        ok, why = waiting()
        if not ok:
            info["skipped"] = why
            print(f"  因负载未跑：{why}", flush=True)
            write()
            continue
        folders = [out / case["name"] / a.label for a in apps]
        threads = [threading.Thread(target=run_one, args=(a, library, json.loads(json.dumps(case)), f)) for a, f in zip(apps, folders)]
        [x.start() for x in threads]
        [x.join() for x in threads]


def run(args) -> Path:
    import report
    out = (args.out or default_run_dir("sidebyside", datetime.datetime.now().strftime("%H%M") + "_" + (git_head() or "x"))).resolve()
    cases = [parse(Path(c)) for c in args.case]
    limit = args.load if args.load is not None else 2 * (os.cpu_count() or 1)

    def waiting() -> tuple[bool, str]:
        ok, load = quiet_enough(limit, 60 * args.patience)
        return ok, f"负载 {load:.1f}，等了 {args.patience:g} 分钟还在 {limit:g} 以上"
    with tempfile.TemporaryDirectory(prefix="nt_sbs_", dir="/private/tmp") as t:
        try:
            library = build.build(Path(t) / "lib")
        except build.Refused as e:
            sys.exit(f"nothing was started: {e}")
        apps = [App.parse(a) for a in args.app]
        for a in apps:
            a.prepare(Path(t) / a.label)
        run_cases(out, apps, library, cases, waiting)
        # once more, the cases that failed: on its own, what failed only once is unstable
        failed = {n for n, c in report.analyse(out)["cases"].items() if report.problems(c)}
        if failed:
            print(f"重跑一次：{' '.join(sorted(failed))}", flush=True)
            run_cases(out / "again", apps, library, [c for c in cases if c["name"] in failed], waiting)
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="what", required=True)
    r = sub.add_parser("run")
    r.add_argument("--out", type=Path)
    r.add_argument("--app", action="append", required=True, metavar="LABEL=BUNDLE,STUFF")
    r.add_argument("--load", type=float, help="the load average to wait under (twice the cores)")
    r.add_argument("--patience", type=float, default=15, help="how many minutes to wait for it, at most")
    r.add_argument("case", nargs="+")
    sub.add_parser("report").add_argument("folder", type=Path)
    args = ap.parse_args()
    out = run(args) if args.what == "run" else args.folder.resolve()
    import report
    return report.write(out)


if __name__ == "__main__":
    sys.exit(main())
