#!/usr/bin/env python3
"""Does the official release read the .tlv files our build writes? (macOS)

    official_reads_tlv.py [--official /Applications/OpenToonz.app] [--build build/dev]

The test LzoSamples (tests/unit/toonzlib/test_lzo_samples.cpp) writes every
.tlv of the repository again with our build. The official tcomposer then
renders scenes three times: with the files as they are committed, with ours in
their place (the images have to be the same, pixel for pixel), and without
them (the images have to be others, or the scene would prove nothing). Every
program runs through tools/sandbox/run_app.py. Needs Pillow (the venv of
local/cache). Part of the gate for another LZO (doc/nexttoonz_macos_min.md, 5).
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image

REPO = Path(__file__).resolve().parents[2]
RUN = [sys.executable, str(REPO / "tools/sandbox/run_app.py")]
PROJECT = "tests/fixtures/reference_project"
RECT = f"{PROJECT}/drawings/tz_rect.tlv"
# (project, scene, frames, the level the scene shows, the sample put there)
CASES = [
    (PROJECT, "toonz_raster_basic", 8, "tz_rect.tlv", RECT),
    (PROJECT, "animated_palette_tlv", 8, "animated_palette_tlv.tlv", f"{PROJECT}/drawings/animated_palette_tlv.tlv"),
    (PROJECT, "animated_palette_tlv_aa", 8, "animated_palette_tlv_aa.tlv", f"{PROJECT}/drawings/animated_palette_tlv_aa.tlv"),
    (PROJECT, "texture_sequence_tlv", 8, "texture_sequence_tlv.tlv", f"{PROJECT}/drawings/texture_sequence_tlv.tlv"),
    # noise, which LZO cannot make smaller, a nearly empty frame, save boxes
    (PROJECT, "toonz_raster_basic", 4, "tz_rect.tlv", "tests/unit/toonzlib/data/lzo_before/level.tlv"),
    (PROJECT, "toonz_raster_basic", 3, "tz_rect.tlv", "tools/sidebyside/project/drawings/t.tlv"),
    (PROJECT, "toonz_raster_basic", 1, "tz_rect.tlv", f"{PROJECT}/drawings/card_tz.tlv"),
]


def render(tcomposer: Path, work: Path, case, level: Path | None) -> list:
    project, scene, frames, shown, _ = case
    if work.exists():
        shutil.rmtree(work)
    shutil.copytree(REPO / project, work)
    if level:
        shutil.copy(level, work / "drawings" / shown)
    else:
        (work / "drawings" / shown).unlink()
    out = work / "out..png"
    done = subprocess.run([*RUN, "--timeout", "120", "--", str(tcomposer), str(work / f"scenes/{scene}.tnz"),
                           "-o", str(out), "-range", "1", str(frames),
                           # (with more, its frames of animated palettes differ from run to run)
                           "-nthreads", "1"], capture_output=True, text=True)
    images = []
    for i in range(1, frames + 1):
        f = work / f"out.{i:04}.png"
        images.append(Image.open(f).convert("RGBA").tobytes() if f.exists() else None)
    if level and None in images:
        sys.exit(f"official_reads_tlv.py: {scene} was not rendered:\n{done.stdout[-600:]}{done.stderr[-600:]}")
    return images


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--official", type=Path, default=Path("/Applications/OpenToonz.app"))
    ap.add_argument("--build", type=Path, default=REPO / "build/dev")
    args = ap.parse_args()
    tcomposer = args.official / "Contents/MacOS/tcomposer"
    test = args.build.resolve() / "toonz/sources/tests/unit/toonzlib/nexttoonz_toonzlib_tests"
    for need in (tcomposer, test):
        if not need.exists():
            sys.exit(f"official_reads_tlv.py: no {need}")
    bad = 0
    with tempfile.TemporaryDirectory(prefix="nt-official-reads-") as t:
        work = Path(t).resolve()
        subprocess.run([*RUN, "--guard-only", "--", str(test), "--gtest_filter=LzoSamples.WrittenAgain*"],
                       env=dict(os.environ, NEXTTOONZ_LZO_SAMPLES_REWRITE=str(work / "ours")),
                       check=True, capture_output=True)
        for case in CASES:
            sample = case[4]
            theirs = render(tcomposer, work / "p", case, REPO / sample)
            ours = render(tcomposer, work / "p", case, work / "ours" / sample)
            none = render(tcomposer, work / "p", case, None)
            same = sum(a == b for a, b in zip(theirs, ours))
            seen = sum(a != b for a, b in zip(theirs, none))
            ok = same == case[2] and seen == case[2]
            bad += not ok
            print(f"{'ok ' if ok else 'BAD'} {sample}: {same} of {case[2]} frames the same with our file, "
                  f"{seen} others without it", flush=True)
    print(f"{len(CASES)} levels, {bad} with a problem")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
