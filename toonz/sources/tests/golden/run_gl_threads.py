#!/usr/bin/env python3
"""The OpenGL fallback for vector levels with several render threads.

Known issue 26: with NEXTTOONZ_VECTOR_RASTERIZER=gl and -nthreads 8,
tcomposer's frames were not the same from one run to the next (18 of the
reference project's 277 frames), and vector_cmapped_fx crashed now and
then: the render threads shared a column fx's OpenGL context.

Each scene given is rendered over that path ONE_THREAD_RENDERS times with
one thread and once with eight. The renders are the driver's, so nothing is
compared with the goldens. A driver need not repeat itself exactly: Apple's
software renderer on the arm64 runners draws the same OpenGL calls for a
14x14 ball one level apart in one pixel now and then, with one thread too
(CI run 50432187976, 2026-12-18). So a frame passes when

- every pixel is within the values the renders with one thread gave it,
  give or take TOLERANCE levels, and
- at most MAX_PIXELS of its pixels differ from the first render's.

The renders with one thread are held to the same, against the first, so a
driver that does not repeat itself more than that fails rather than widening
what passes. The threads' faults that known issue 26 had were whole regions
or many levels apart; they still fail.
"""

from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import compare_images  # noqa: E402

import numpy as np  # noqa: E402

ONE_THREAD_RENDERS = 4
TOLERANCE = 1
MAX_PIXELS = 4


def render(args, stuff: Path, project: Path, scene: str, threads: int, out: Path) -> list[Path]:
    out.mkdir(parents=True)
    cmd = [str(args.tcomposer.resolve()), str(project / "scenes" / f"{scene}.tnz"),
           "-o", str(out / f"{scene}.png"), "-nthreads", str(threads), "-TOONZROOT", str(stuff)]
    env = dict(os.environ, NEXTTOONZ_VECTOR_RASTERIZER="gl")
    if sys.platform.startswith("linux"):
        env.setdefault("QT_QPA_PLATFORM", "offscreen")
    if args.xvfb:
        env["QT_QPA_PLATFORM"] = "xcb"
        env["LIBGL_ALWAYS_SOFTWARE"] = "1"
        env.setdefault("GALLIUM_DRIVER", "llvmpipe")
        cmd = ["xvfb-run", "-a", "-s", "-screen 0 1280x1024x24 -noreset", *cmd]
    proc = subprocess.run(cmd, env=env, cwd=out, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                          text=True, timeout=args.timeout)
    if proc.returncode != 0:
        print(proc.stdout)
        raise SystemExit(f"run_gl_threads: tcomposer exited with {proc.returncode} on {scene}, {threads} thread(s)")
    return sorted(out.glob(f"{scene}.*.png"))


def load(frames: list[Path]) -> list[np.ndarray]:
    return [compare_images.load_rgba(f).astype(int) for f in frames]


def check(first: list[np.ndarray], low: list[np.ndarray], high: list[np.ndarray],
          names: list[str], other: list[np.ndarray]) -> list[str]:
    """What is wrong with the frames of other, if anything: the pixels out of
    low..high give or take TOLERANCE, and too many unlike the first render's."""
    found = []
    for name, f, lo, hi, o in zip(names, first, low, high, other):
        if o.shape != f.shape:
            found.append(f"{name}: size {o.shape[1]}x{o.shape[0]}, not {f.shape[1]}x{f.shape[0]}")
            continue
        out = np.maximum(lo - TOLERANCE - o, o - hi - TOLERANCE).max(axis=2)
        unlike = abs(o - f).max(axis=2)
        if (out > 0).any() or (unlike > 0).sum() > MAX_PIXELS:
            ys, xs = unlike.nonzero()
            found.append(f"{name}: {len(ys)} pixel(s) unlike the first render, peak {unlike.max()}, "
                         f"{int((out > 0).sum())} out of the range by up to {int(out.max())}, in "
                         f"x {xs.min()}-{xs.max()}, y {ys.min()}-{ys.max()}")
        elif unlike.any():
            ys, xs = unlike.nonzero()
            print(f"  {name}: {len(ys)} pixel(s) unlike the first render, peak {unlike.max()}, "
                  f"at {list(zip(xs.tolist(), ys.tolist()))}: passes")
    return found


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--tcomposer", required=True, type=Path)
    parser.add_argument("--stuff", required=True, type=Path)
    parser.add_argument("--project", required=True, type=Path)
    parser.add_argument("--work", required=True, type=Path)
    parser.add_argument("--xvfb", action="store_true")
    parser.add_argument("--timeout", type=int, default=600)
    parser.add_argument("scenes", nargs="+")
    args = parser.parse_args(argv)

    work = args.work.resolve()
    if work.exists():
        shutil.rmtree(work)
    work.mkdir(parents=True)
    stuff, project = work / "stuff", work / "project"
    shutil.copytree(args.stuff, stuff, symlinks=True)
    shutil.copytree(args.project, project, symlinks=True)
    (stuff / "projects").mkdir(exist_ok=True)

    failures = 0
    for scene in args.scenes:
        ones = [render(args, stuff, project, scene, 1, work / scene / f"1_{i}")
                for i in range(ONE_THREAD_RENDERS)]
        eight = render(args, stuff, project, scene, 8, work / scene / "8")
        names = [f.name for f in ones[0]]
        mismatched = [(what, [f.name for f in r]) for what, r in
                      [*((f"with 1 thread, render {i + 1}", r) for i, r in enumerate(ones[1:])),
                       ("with 8 threads", eight)] if [f.name for f in r] != names]
        if not names or mismatched:
            print(f"{scene}: frames {names} with 1 thread, {mismatched}")
            failures += 1
            continue
        first = load(ones[0])
        renders = [load(r) for r in ones]
        low = [np.minimum.reduce(frame) for frame in zip(*renders)]
        high = [np.maximum.reduce(frame) for frame in zip(*renders)]
        for i, r in enumerate(renders[1:], start=2):
            wrong = check(first, first, first, names, r)
            print(f"{scene}: {len(names)} frames, {len(wrong)} wrong with 1 thread, render {i} {wrong}")
            failures += bool(wrong)
        wrong = check(first, low, high, names, load(eight))
        print(f"{scene}: {len(names)} frames, {len(wrong)} wrong with 8 threads {wrong}")
        failures += bool(wrong)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
