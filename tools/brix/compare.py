#!/usr/bin/env python3
"""What tools/brix/there.py's cases gave in two runs: compare.py <a> <b>

The logs (every drawing after every step, to the last bit) and the files
written, byte by byte but for the time of day in scenes and .pli files; the
pictures of the window, pixel by pixel. Where the windows are not of one size
(the title bar is 28 points in macOS 12, 32 in 26, and there may be more or fewer
panels) only the canvas is compared, without its uppermost row, over which macOS
12 draws a line. Exit status 1 when anything is different."""

from __future__ import annotations

import collections
import re
import sys
from pathlib import Path

import numpy as np
from PIL import Image


def said(f: Path) -> bytes:
    data = f.read_bytes()
    return re.sub(rb"[ \d]\d:\d\d(:\d\d)?", b"--:--", data) if f.suffix in (".tnz", ".pli", ".hst") else data


STATUS = 24  # the height of the status bar below the canvas (one pixel to a point)


def canvas(picture: np.ndarray, view: tuple[int, int]) -> np.ndarray:
    bottom = picture.shape[0] - STATUS
    left = picture.shape[1] - view[0]  # the panels are left of it and above
    return picture[bottom - view[1] + 1:bottom, left:]


def view_of(picture: Path) -> tuple[int, int] | None:
    """The size of the canvas, from what the driver said of any case beside it."""
    for log in picture.parents[1].glob("*.app.log"):
        found = re.search(r"driver: view (\d+) x (\d+), ratio 1\b", log.read_text(errors="replace"))
        if found:
            return int(found[1]), int(found[2])
    return None


def main() -> int:
    a, b = Path(sys.argv[1]), Path(sys.argv[2])
    names = sorted({f.relative_to(d) for d in (a, b) for f in d.rglob("*") if f.is_file() and not f.name.endswith(".app.log")})
    same = {"pictures": 0, "logs": 0, "files": 0}
    bad = 0
    new = collections.Counter()
    for n in names:
        x, y = a / n, b / n
        if not x.exists():  # (of a case that is new)
            new[n.parts[-1] if len(n.parts) < 4 else "/".join(n.parts[:4])] += 1
            continue
        if not y.exists():
            bad += 1
            print(f"{n}: only in the first")
            continue
        if n.suffix == ".png" and "wrote" not in n.parts:
            p, q = (np.asarray(Image.open(f).convert("RGBA")).astype(int) for f in (x, y))
            view = view_of(x)
            if p.shape != q.shape and view and view == view_of(y):
                p, q = canvas(p, view), canvas(q, view)
                print(f"{n}: the canvas, {view[0]} x {view[1]}")
            if p.shape != q.shape:
                bad += 1
                print(f"{n}: {p.shape[1]} x {p.shape[0]} and {q.shape[1]} x {q.shape[0]}")
                continue
            by = np.abs(p - q).max(axis=2)
            if by.any():
                bad += 1
                rows, columns = np.nonzero(by)
                print(f"{n}: {np.count_nonzero(by)} of {by.size} pixels, by {by.max()} at most, "
                      f"in {columns.min()},{rows.min()} to {columns.max()},{rows.max()}")
            else:
                same["pictures"] += 1
        elif said(x) != said(y):
            bad += 1
            print(f"{n}: different")
        else:
            same["logs" if n.suffix == ".txt" else "files"] += 1
    if new:
        print("only in the second: " + ", ".join(f"{k} ({v})" if v > 1 else k for k, v in new.items()))
    print("the same: " + ", ".join(f"{v} {k}" for k, v in same.items()) + f"; {bad} different")
    return 1 if bad or not same["logs"] else 0


if __name__ == "__main__":
    sys.exit(main())
