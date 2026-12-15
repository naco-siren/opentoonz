#!/usr/bin/env python3
"""The OpenGL fallback for vector levels with several render threads.

Known issue 26: with NEXTTOONZ_VECTOR_RASTERIZER=gl and -nthreads 8,
tcomposer's frames were not the same from one run to the next (18 of the
reference project's 277 frames), and vector_cmapped_fx crashed now and
then: the render threads shared a column fx's OpenGL context. Each scene
given is rendered over that path with one thread and with eight, and the
frames must be the same, pixel for pixel. The renders are the driver's, so
nothing is compared with the goldens.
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
        cmd = ["xvfb-run", "-a", "-s", "-screen 0 1280x1024x24", *cmd]
    proc = subprocess.run(cmd, env=env, cwd=out, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                          text=True, timeout=args.timeout)
    if proc.returncode != 0:
        print(proc.stdout)
        raise SystemExit(f"run_gl_threads: tcomposer exited with {proc.returncode} on {scene}, {threads} thread(s)")
    return sorted(out.glob(f"{scene}.*.png"))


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
        one = render(args, stuff, project, scene, 1, work / scene / "1")
        eight = render(args, stuff, project, scene, 8, work / scene / "8")
        if not one or [f.name for f in one] != [f.name for f in eight]:
            print(f"{scene}: frames {[f.name for f in one]} with 1 thread, {[f.name for f in eight]} with 8")
            failures += 1
            continue
        differ = [a.name for a, b in zip(one, eight)
                  if compare_images.pixel_hash(compare_images.load_rgba(a))
                  != compare_images.pixel_hash(compare_images.load_rgba(b))]
        print(f"{scene}: {len(one)} frames, {len(differ)} differ with 8 threads {differ}")
        failures += bool(differ)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
