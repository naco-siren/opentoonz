#!/usr/bin/env python3
"""How fast tcomposer renders an animated palette on several threads.

    palette_frames.py <tcomposer> [--scene NAME ...] [--frames 96]
                      [--res 1920x1080] [--threads 1 2 4 8] [--reps 3]
                      [--variant NAME[:KEY=VALUE,...]] ... [--out DIR]

The workload of step 11.3 (doc/nexttoonz_core_noqt.md, 9.4 and 8.52): the
reference project's animated palette scenes are too small to show what the
palette's lock costs (8 frames, 320x180), so each is enlarged in a scratch
copy of the project: the camera's resolution is set to --res (the camera's
size stays, so the levels are drawn larger), and the scene's cells are
repeated until it is --frames long, with the output range to match. The
palette's animation is untouched; past its last keyframe the colours hold,
but every frame still goes through the frame switch.

Each variant is a set of environment variables for tcomposer (none for
"default"), so two code paths of one build can be compared, e.g.
--variant lock --variant snapshot:NT_PALETTE_SNAPSHOT=1. Every scene,
variant and thread count is rendered --reps times; the result per run is
the wall time, the child's peak resident memory, and any line tcomposer
prints to its output that starts with "NT_" (a build's own counters). The
frames of the first repetition are hashed (decoded pixels): every variant
and thread count must give the same frames, or the timing compares
different work, and the summary says so.

Writes results.json and summary.txt to --out, by default
local/runs/bench-palette-frames/<date>_<label>/ (doc/nexttoonz_layout.md,
4.8). Not run by CI or ctest.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import statistics
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "nt"))
from ntpy import images, paths, tcomposer  # noqa: E402

DEFAULT_SCENES = ["animated_palette_pli", "animated_palette_tlv_aa"]

CELL = re.compile(r"(<cell>\s*)(-?\d+)( \d+ .*?\n\s*</cell>)", re.S)


def enlarge(scene: Path, frames: int, res: tuple[int, int]) -> int:
    """Rewrites the scene file in place; returns its original length."""
    text = scene.read_text(encoding="utf-8")
    m = re.match(r'<tnz framecount="(\d+)"', text)
    if not m:
        raise SystemExit(f"{scene}: no framecount")
    length = int(m.group(1))
    text = text.replace(m.group(0), f'<tnz framecount="{frames}"', 1)
    # the first camera (the scene's; the cleanup camera comes later)
    text = re.sub(r"(<cameraRes>\s*)\d+ \d+", rf"\g<1>{res[0]} {res[1]}", text, count=1)
    # the main output's range
    text = re.sub(r"(<range>\s*)0 \d+", rf"\g<1>0 {frames - 1}", text, count=1)

    # the top xsheet's cells, repeated every `length` rows (a sub-xsheet's,
    # inside <levels>, are left alone: only the first <xsheet> block)
    start = text.index("<xsheet>")
    end = text.index("<fx>", start) if "<fx>" in text[start:] else len(text)
    head, body, tail = text[:start], text[start:end], text[end:]

    def repeat(block: re.Match) -> str:
        cells = list(CELL.finditer(block.group(0)))
        out = []
        for k in range((frames + length - 1) // length):
            for c in cells:
                row = int(c.group(2)) + k * length
                if row < frames:
                    out.append(f"{c.group(1)}{row}{c.group(3)}")
        return "<cells>\n          " + "\n          ".join(out) + "\n          </cells>"

    body = re.sub(r"<cells>.*?</cells>", repeat, body, flags=re.S)
    scene.write_text(head + body + tail, encoding="utf-8")
    return length


def run_once(binary: Path, ws: tcomposer.Workspace, scene: str, out_dir: Path, threads: int,
             extra_env: dict, timeout: float) -> dict:
    out_dir.mkdir(parents=True, exist_ok=True)
    for old in out_dir.glob(f"{scene}.*.png"):
        old.unlink()
    env = tcomposer.environment("default", False)
    env.update(extra_env)
    cmd = [str(binary), str(ws.scene(scene)), "-o", str(out_dir / f"{scene}.png"),
           "-nthreads", str(threads), "-TOONZROOT", str(ws.stuff)]
    log = out_dir / "tcomposer.log"
    start = time.monotonic()
    with open(log, "w") as f:
        proc = subprocess.Popen(cmd, env=env, cwd=ws.root, stdout=f, stderr=subprocess.STDOUT)
        deadline = start + timeout
        while True:
            pid, status, usage = os.wait4(proc.pid, os.WNOHANG)
            if pid:
                break
            if time.monotonic() > deadline:
                proc.kill()
                pid, status, usage = os.wait4(proc.pid, 0)
                break
            time.sleep(0.02)
    seconds = time.monotonic() - start
    # ru_maxrss: bytes on macOS, kilobytes on Linux
    rss = usage.ru_maxrss if sys.platform == "darwin" else usage.ru_maxrss * 1024
    counters = [line.strip() for line in log.read_text(errors="replace").splitlines()
                if line.startswith("NT_")]
    frames = sorted(out_dir.glob(f"{scene}.*.png"))
    return {"rc": os.waitstatus_to_exitcode(status), "seconds": round(seconds, 3),
            "max_rss_mb": round(rss / 2**20, 1), "frames": len(frames), "counters": counters}


def parse_variant(text: str) -> tuple[str, dict]:
    name, _, rest = text.partition(":")
    env = dict(kv.split("=", 1) for kv in rest.split(",") if kv)
    return name, env


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("tcomposer", type=Path)
    ap.add_argument("--scene", nargs="+", default=DEFAULT_SCENES)
    ap.add_argument("--frames", type=int, default=96)
    ap.add_argument("--res", default="1920x1080")
    ap.add_argument("--threads", type=int, nargs="+", default=[1, 2, 4, 8])
    ap.add_argument("--reps", type=int, default=3)
    ap.add_argument("--variant", action="append", default=None)
    ap.add_argument("--timeout", type=float, default=900)
    ap.add_argument("--label", default="palette-frames")
    ap.add_argument("--out", type=Path)
    args = ap.parse_args()

    args.tcomposer = args.tcomposer.resolve()
    res = tuple(int(v) for v in args.res.split("x"))
    variants = [parse_variant(v) for v in (args.variant or ["default"])]
    out = args.out or paths.default_run_dir("bench-palette-frames", args.label)
    out.mkdir(parents=True, exist_ok=True)

    runs = []
    hashes: dict[str, dict] = {}
    with tcomposer.Workspace(paths.stuff_dir(), paths.fixture_project(), parent=out) as ws:
        for scene in args.scene:
            enlarge(ws.scene(scene), args.frames, res)
        # interleaved, so that a slow spell of the machine hits every variant
        for rep in range(args.reps):
            for scene in args.scene:
                for threads in args.threads:
                    for name, env in variants:
                        d = out / "frames" / scene / name / str(threads)
                        r = run_once(args.tcomposer, ws, scene, d, threads, env, args.timeout)
                        r.update(scene=scene, variant=name, threads=threads, rep=rep)
                        if rep == 0:
                            hashes.setdefault(scene, {})[f"{name}/{threads}"] = [
                                images.frame_record(p)["pixels"]
                                for p in sorted(d.glob(f"{scene}.*.png"))]
                        for p in d.glob(f"{scene}.*.png"):
                            p.unlink()
                        print(f"{scene} {name} {threads} threads rep {rep}: {r['seconds']} s, "
                              f"{r['max_rss_mb']} MB, rc {r['rc']}, frames {r['frames']} "
                              + " ".join(r["counters"]), flush=True)
                        runs.append(r)

    same = {scene: len({json.dumps(v) for v in h.values()}) == 1 for scene, h in hashes.items()}
    lines = [f"tcomposer {args.tcomposer}", f"{args.frames} frames at {args.res}, "
             f"{args.reps} repetitions, median wall time", ""]
    summary = []
    for scene in args.scene:
        lines.append(f"{scene}: frames identical across variants and threads: {same[scene]}")
        base = {}
        for name, _ in variants:
            for threads in args.threads:
                sel = [r for r in runs if r["scene"] == scene and r["variant"] == name
                       and r["threads"] == threads]
                med = statistics.median(r["seconds"] for r in sel)
                rss = max(r["max_rss_mb"] for r in sel)
                if threads == args.threads[0]:
                    base[name] = med
                row = {"scene": scene, "variant": name, "threads": threads, "median_s": round(med, 3),
                       "min_s": min(r["seconds"] for r in sel), "max_s": max(r["seconds"] for r in sel),
                       "speedup": round(base[name] / med, 2), "max_rss_mb": rss,
                       "ok": all(r["rc"] == 0 and r["frames"] == args.frames for r in sel)}
                summary.append(row)
                lines.append(f"  {name:10} {threads} threads: {med:8.2f} s (min {row['min_s']}, "
                             f"max {row['max_s']}), speedup {row['speedup']}, peak {rss} MB"
                             + ("" if row["ok"] else "  FAILED"))
        if len(variants) > 1:
            first = variants[0][0]
            for name, _ in variants[1:]:
                for threads in args.threads:
                    a = next(r for r in summary if r["scene"] == scene and r["variant"] == first
                             and r["threads"] == threads)
                    b = next(r for r in summary if r["scene"] == scene and r["variant"] == name
                             and r["threads"] == threads)
                    lines.append(f"  {name} against {first}, {threads} threads: "
                                 f"{(1 - b['median_s'] / a['median_s']) * 100:+.1f}% time saved")
        lines.append("")

    (out / "results.json").write_text(json.dumps(
        {"args": {k: str(v) for k, v in vars(args).items()}, "runs": runs, "summary": summary,
         "frames_identical": same, "hashes": hashes}, indent=1))
    (out / "summary.txt").write_text("\n".join(lines) + "\n")
    print("\n".join(lines))
    print(f"written to {out}")
    ok = all(same.values()) and all(r["ok"] for r in summary)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
