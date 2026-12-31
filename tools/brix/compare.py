#!/usr/bin/env python3
"""What tools/brix/there.py's cases gave in two runs: compare.py <a> <b>

The logs (every drawing after every step, to the last bit) and the files
written, byte by byte but for the day and the time in a level's history and in
the headers of a movie; the
pictures of the window, pixel by pixel. Where the windows are not of one size
(the title bar is 28 points in macOS 12, 32 in 26, and there may be more or fewer
panels) only the canvas is compared, without its uppermost row, over which macOS
12 draws a line.

A picture has the numbers that went to the screen. The canvas asks for no colour
matching, so its are those of the core on every screen; the system's controls
are matched to the profile of the screen, and that television is given another
one now and then. Between two profiles the canvas has to be the same to the last
bit as ever, and what is around it within AROUND. (To take both to sRGB first
does not help: 5 levels are left of 6, and the canvas is no longer the same.)
Exit status 1 when anything is different."""

from __future__ import annotations

import collections
import re
import sys
from pathlib import Path

import numpy as np
from PIL import Image


def timeless(data: bytes) -> bytes:
    """A movie without the times it was made and changed at, which stand in the
    headers of the movie, of each track and of its media (ISO 14496-12)."""
    out = bytearray(data)

    def boxes(at: int, end: int) -> None:
        while at + 8 <= end:
            size, kind = int.from_bytes(data[at:at + 4], "big"), data[at + 4:at + 8]
            head = 8
            if size == 1:
                size, head = int.from_bytes(data[at + 8:at + 16], "big"), 16
            elif size == 0:
                size = end - at
            if size < head or at + size > end:
                return
            if kind in (b"moov", b"trak", b"mdia"):
                boxes(at + head, at + size)
            elif kind in (b"mvhd", b"tkhd", b"mdhd"):
                times = at + head + 4  # after the version and the flags
                long = 16 if data[at + head] == 1 else 8
                out[times:times + long] = bytes(long)
            at += size

    boxes(0, len(data))
    return bytes(out)


def said(f: Path) -> bytes:
    data = f.read_bytes()
    if f.suffix in (".mp4", ".mov"):
        return timeless(data)
    return re.sub(rb"([ \d]\d [A-Z][a-z][a-z] \d\d   )?[ \d]\d:\d\d(:\d\d)?", b"--:--", data) if f.suffix in (".tnz", ".pli", ".hst") else data


AROUND = 8  # levels of 255
PALETTE = 231  # the width of the palette and its line, right of the canvas
STATUS = 24  # the height of the status bar below the canvas (one pixel to a point)
MOVING = {"import_copying.png": 6}  # taken while a bar grows, and how high that is
TIMELINE = 182  # the height of the timeline between them, since section 9.11


def canvas(picture: np.ndarray, view: tuple[int, int]) -> np.ndarray:
    bottom = picture.shape[0] - STATUS
    bottom -= TIMELINE if bottom - view[1] > TIMELINE else 0
    left = picture.shape[1] - view[0]  # the panels are left of it and above,
    left -= PALETTE if left > PALETTE else 0  # and since step 3b right of it
    return picture[bottom - view[1] + 1:bottom, left:left + view[0]]


def profile(picture: Path) -> bytes:
    return Image.open(picture).info.get("icc_profile", b"")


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
            p, q = (np.array(Image.open(f).convert("RGBA")).astype(int) for f in (x, y))
            view = view_of(x)
            if p.shape != q.shape and view and view == view_of(y):
                p, q = canvas(p, view), canvas(q, view)
                print(f"{n}: the canvas, {view[0]} x {view[1]}")
            if p.shape != q.shape:
                bad += 1
                print(f"{n}: {p.shape[1]} x {p.shape[0]} and {q.shape[1]} x {q.shape[0]}")
                continue
            by = np.abs(p - q).max(axis=2)
            if view and profile(x) != profile(y):
                print(f"{n}: taken with two profiles of the screen, "
                      f"{by.max()} levels at most between them")
                inside = canvas(by, view) if p.shape[1] > view[0] else by
                exact = inside.copy()
                by[by <= AROUND] = 0
                inside[:] = exact
            rows, columns = np.nonzero(by)
            if rows.size and np.ptp(rows) < MOVING.get(n.name, 0):
                print(f"{n}: taken at another moment, only the bar differs")
                same["pictures"] += 1
            elif rows.size:
                bad += 1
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
