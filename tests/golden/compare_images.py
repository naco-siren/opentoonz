#!/usr/bin/env python3
"""Compare a rendered image against a golden image with a tolerance.

Exact per-pixel equality is not a useful criterion for OpenToonz renders:
vector levels are rasterised through OpenGL today, so antialiasing differs
between platforms and drivers, and the planned Skia CPU rasteriser will
change it again. Instead a frame passes when the fraction of pixels whose
largest channel difference exceeds ``--max-channel-diff`` is at most
``--max-diff-fraction``. Colours are compared premultiplied by alpha (see
load_rgba()).

The defaults (2 levels, 0.5% of the pixels) come from the goldens being
rendered with Mesa's llvmpipe on Linux: Apple's OpenGL rasteriser differs
from it on up to about 0.4% of the pixels of a stroke-heavy 320x180 frame,
while a real regression (a missing or displaced stroke, a wrong colour, a
blank frame) changes far more than that.

On failure the summary also says how many non-blank pixels each image has,
so a frame that came out empty is recognisable from the log alone.

Usage:
    compare_images.py EXPECTED ACTUAL [--diff OUT.png]
                      [--max-channel-diff N] [--max-diff-fraction F]

Exit status is 0 on pass, 1 on fail, 2 on usage or I/O error.
"""

from __future__ import annotations

import argparse
import hashlib
import sys
from pathlib import Path

import numpy as np
from PIL import Image

DEFAULT_MAX_CHANNEL_DIFF = 2
DEFAULT_MAX_DIFF_FRACTION = 0.005


def load_rgba(path: Path) -> np.ndarray:
    """The pixels premultiplied by their alpha, rounded, as int16.

    PNG frames are written unpremultiplied: tcomposer divides each colour by
    its alpha. Along antialiased edges, where alpha is a few levels, that
    turns a difference of one or two levels in the rendered (premultiplied)
    colour into tens or even 255, so the comparison would be about
    rounding, not about what is drawn. Multiplying back first compares what
    the renderer produced.
    """
    with Image.open(path) as im:
        rgba = np.asarray(im.convert("RGBA"), dtype=np.float64)
    alpha = rgba[..., 3:4]
    premultiplied = np.concatenate([rgba[..., :3] * alpha / 255.0, alpha], axis=2)
    return np.rint(premultiplied).astype(np.int16)


def pixel_hash(pixels: np.ndarray) -> str:
    """Identity of what was rendered, independent of the PNG encoding.

    sha256 over the ASCII header ``RGBA8p <width> <height>\n`` followed by
    the premultiplied pixels of load_rgba() as 8-bit RGBA, row by row. Two
    files with the same pixels and different PNG bytes (compression level,
    chunks) get the same hash. doc/nexttoonz_cli.md defines it; every tool
    that writes a "pixels" field computes it here.
    """
    height, width = pixels.shape[:2]
    digest = hashlib.sha256(f"RGBA8p {width} {height}\n".encode("ascii"))
    digest.update(np.ascontiguousarray(pixels, dtype=np.uint8).tobytes())
    return "sha256:" + digest.hexdigest()


def rendered(actual: Path, max_fraction: float, metrics: dict) -> tuple[bool, str]:
    """Whether `actual` was rendered at all: (passed, why).

    For scenes whose pixels are the OpenGL driver's (run_golden.py
    --rendered-only). `metrics` is what compare() made of it and its golden.
    The frame has the golden's size; as many pixels are drawn on, within
    `max_fraction` of the frame, which is the geometry's doing and not the
    shaders'; and it is not of one colour, as the fxs with inputs came out
    when they were given nothing to work on (known issue 15).
    """
    if not metrics["same_size"]:
        return False, "not the golden's size"
    pixels = load_rgba(actual)
    if bool((pixels == pixels[0, 0]).all()):
        return False, f"one flat colour, {tuple(int(c) for c in pixels[0, 0])}"
    drawn, expected = metrics["nonblank"], metrics["nonblank_expected"]
    if abs(drawn - expected) > max_fraction * pixels.shape[0] * pixels.shape[1]:
        return False, f"{drawn} pixels drawn on, expected {expected}"
    return True, f"rendered, {drawn} pixels drawn on"


def compare(
    expected: Path,
    actual: Path,
    max_channel_diff: int = DEFAULT_MAX_CHANNEL_DIFF,
    max_diff_fraction: float = DEFAULT_MAX_DIFF_FRACTION,
    diff_out: Path | None = None,
    metrics: dict | None = None,
) -> tuple[bool, str]:
    """Return (passed, human readable summary).

    When `metrics` is a dict it receives the numbers behind the summary:
    the pixel hashes of both frames, the fraction of pixels over the
    tolerance, the peak channel difference and the non-blank pixel counts
    (run_golden.py writes them to its JSON result).
    """
    e = load_rgba(expected)
    a = load_rgba(actual)
    if metrics is not None:
        metrics["expected_pixels"] = pixel_hash(e)
        metrics["pixels"] = pixel_hash(a)
        metrics["identical"] = metrics["expected_pixels"] == metrics["pixels"]
    if e.shape != a.shape:
        if metrics is not None:
            metrics["same_size"] = False
        return False, f"size mismatch: expected {e.shape[1]}x{e.shape[0]}, actual {a.shape[1]}x{a.shape[0]}"

    per_pixel = np.abs(e - a).max(axis=2)
    over = per_pixel > max_channel_diff
    fraction = float(over.mean()) if over.size else 0.0
    peak = int(per_pixel.max()) if per_pixel.size else 0
    passed = fraction <= max_diff_fraction

    if diff_out is not None and not passed:
        diff_out.parent.mkdir(parents=True, exist_ok=True)
        # Amplify small differences so they are visible; mark pixels over the
        # tolerance in red.
        vis = np.zeros(e.shape[:2] + (3,), dtype=np.uint8)
        amplified = np.clip(per_pixel * 8, 0, 255).astype(np.uint8)
        vis[..., 0] = amplified
        vis[..., 1] = amplified
        vis[..., 2] = amplified
        vis[over, 0] = 255
        vis[over, 1] = 0
        vis[over, 2] = 0
        Image.fromarray(vis).save(diff_out)

    summary = (
        f"peak channel diff {peak}, {fraction * 100:.4f}% of pixels over "
        f"tolerance {max_channel_diff} (limit {max_diff_fraction * 100:.4f}%)"
    )
    # A pixel is blank when every channel is (near) zero: transparent black.
    blank_e = int((e.max(axis=2) <= max_channel_diff).sum())
    blank_a = int((a.max(axis=2) <= max_channel_diff).sum())
    total = e.shape[0] * e.shape[1]
    if metrics is not None:
        metrics.update({
            "same_size": True,
            "pixels_differing": int((per_pixel > 0).sum()),
            "pixels_over_tolerance": int(over.sum()),
            "fraction_over_tolerance": round(fraction, 6),
            "peak": peak,
            "nonblank_expected": total - blank_e,
            "nonblank": total - blank_a,
        })
    if not passed:
        summary += f"; non-blank pixels expected {total - blank_e}, actual {total - blank_a}"
        if blank_a == total:
            summary += " (actual frame is entirely blank)"
    return passed, summary


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("expected", type=Path)
    parser.add_argument("actual", type=Path)
    parser.add_argument("--diff", type=Path, default=None, help="write a diff visualisation here on failure")
    parser.add_argument("--max-channel-diff", type=int, default=DEFAULT_MAX_CHANNEL_DIFF)
    parser.add_argument("--max-diff-fraction", type=float, default=DEFAULT_MAX_DIFF_FRACTION)
    args = parser.parse_args(argv)

    for p in (args.expected, args.actual):
        if not p.is_file():
            print(f"compare_images: missing file {p}", file=sys.stderr)
            return 2

    passed, summary = compare(args.expected, args.actual, args.max_channel_diff, args.max_diff_fraction, args.diff)
    print(f"{'PASS' if passed else 'FAIL'} {args.actual.name}: {summary}")
    return 0 if passed else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
