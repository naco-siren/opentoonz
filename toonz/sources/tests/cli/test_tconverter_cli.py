#!/usr/bin/env python3
"""tconverter's command line, before step 11.1 of doc/nexttoonz_core_noqt.md.

Step 11.1a: characterization tests, written against tconverter as it is, so
that steps 11.1b and 11.1c (tconverter as a shell over the engine API) keep
its exit codes, the lines it prints and the files it writes. What the
written frames hold is compared old against new by the A/B tool of the
same step; here the tests look at the files and the picture sizes.

Each test runs tconverter on scratch copies of the stuff directory and the
reference project (never the source tree), with a timeout (see setUpClass
for how it finds the copy of stuff).

    test_tconverter_cli.py --tconverter <path> --stuff <stuff dir>
        --project <reference project> --work <scratch dir> [--xvfb]
        [unittest arguments]

Pinned as they are (the tests say so where they do): known issue 60, on
macOS (and Windows) tconverter makes no Qt application object, so it
cannot find the lzo helpers next to it, and every frame of a conversion
from or to tlv fails, with exit code 0 (and now and then a crash at the
end); on Linux it makes one and those conversions work. Known issue 61, a
width for a vector level crashes. And a level with one of toonzlib's
styles cannot be read: tconverter does not register them.
"""

from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys
import unittest
from pathlib import Path

from PIL import Image

ARGS: argparse.Namespace | None = None
TIMEOUT = 120
LINUX = sys.platform.startswith("linux")


class Run:
    def __init__(self, rc: int, out: str, err: str, out_dir: Path):
        self.rc = rc
        self.out_lines = [l.rstrip() for l in out.splitlines() if l.strip() and not l.startswith("varName:")]
        self.err = err + out  # xvfb-run merges stderr into stdout
        self.out_dir = out_dir

    def files(self) -> list[str]:
        return sorted(p.name for p in self.out_dir.iterdir()) if self.out_dir.is_dir() else []


class TconverterCli(unittest.TestCase):
    work: Path

    @classmethod
    def setUpClass(cls):
        assert ARGS is not None
        cls.work = ARGS.work.resolve()
        if cls.work.exists():
            shutil.rmtree(cls.work)
        cls.work.mkdir(parents=True)
        shutil.copytree(ARGS.stuff, cls.work / "stuff", symlinks=True)
        shutil.copytree(ARGS.project, cls.work / "project", symlinks=True)
        # tconverter has no -TOONZROOT: TEnv reads the stuff folder from
        # SystemVar.ini, on Linux in ~/.config/OpenToonz, so the tests give it
        # a home of its own with one pointing at the copy of stuff (in a
        # build with assertions, the Preferences need it). On macOS the ini
        # is the app bundle's (the installed stuff, if any); nothing
        # tconverter writes depends on stuff (it sets no library folder).
        stuff = cls.work / "stuff"
        cls.home = cls.work / "home"
        ini = cls.home / ".config" / "OpenToonz" / "SystemVar.ini"
        ini.parent.mkdir(parents=True)
        folders = {"TOONZROOT": "", "OPENTOONZROOT": "", "TOONZCACHEROOT": "/cache",
                   "TOONZCONFIG": "/config", "TOONZFXPRESETS": "/fxs", "TOONZLIBRARY": "/library",
                   "TOONZPROFILES": "/profiles", "OpenToonzPROFILES": "/profiles",
                   "TOONZPROJECTS": "/projects", "TOONZSTUDIOPALETTE": "/studiopalette"}
        ini.write_text("[General]\n" + "".join(f'{k}="{stuff}{v}"\n' for k, v in folders.items()))

    @property
    def drawings(self) -> Path:
        return self.work / "project" / "drawings"

    def tconverter(self, name: str, *args: str) -> Run:
        out_dir = self.work / "out" / name
        out_dir.mkdir(parents=True, exist_ok=True)
        cmd = [str(ARGS.tconverter.resolve()),
               *[a.replace("@OUT", str(out_dir)).replace("@D", str(self.drawings))
                  .replace("@PROJECT", str(self.work / "project")) for a in args]]
        env = dict(os.environ, QT_MAC_DISABLE_FOREGROUND_APPLICATION_TRANSFORM="1")
        if LINUX:
            env["HOME"] = str(self.home)
            env.setdefault("QT_QPA_PLATFORM", "offscreen")
        if ARGS.xvfb:
            env["QT_QPA_PLATFORM"] = "xcb"
            env["LIBGL_ALWAYS_SOFTWARE"] = "1"
            cmd = ["xvfb-run", "-a", "-s", "-screen 0 1280x1024x24", *cmd]
        try:
            p = subprocess.run(cmd, env=env, cwd=self.work, capture_output=True, text=True, timeout=TIMEOUT)
        except subprocess.TimeoutExpired:
            self.fail(f"tconverter did not finish in {TIMEOUT} s: {' '.join(cmd)}")
        return Run(p.returncode, p.stdout, p.stderr, out_dir)

    def expect_converted(self, r: Run, source: str):
        self.assertEqual(r.rc, 0, r.err)
        self.assertEqual(r.out_lines, [f"Loading {source}", "Level loaded",
                                       "Conversion in progress: wait please...", "Conversion terminated!"])

    def size(self, path: Path) -> tuple[int, int]:
        with Image.open(path) as im:
            return im.size

    # --- the four conversions -----------------------------------------------

    def test_full_raster_to_full_raster(self):
        r = self.tconverter("png_to_tif", "@D/bg_gradient..png", "@OUT/x..tif")
        self.expect_converted(r, "bg_gradient..png")
        self.assertEqual(r.files(), [f"x.{f:04d}.tif" for f in range(1, 9)])
        self.assertEqual(self.size(r.out_dir / "x.0001.tif"),
                         self.size(self.drawings / "bg_gradient.0001.png"))

    def test_vectors_to_full_raster(self):
        r = self.tconverter("pli_to_png", "@D/vec_circle.pli", "@OUT/x..png")
        self.expect_converted(r, "vec_circle.pli")
        self.assertEqual(r.files(), [f"x.{f:04d}.png" for f in range(1, 9)])

    def test_full_raster_to_toonz_raster(self):
        r = self.tconverter("png_to_tlv", "@D/bg_gradient..png", "@OUT/x.tlv")
        failed = [l for l in r.out_lines if l.endswith(": conversion failed!")]
        if LINUX and ARGS.assertions:
            # known issue 60 again: a smart object (the palette, likely)
            # is destroyed while still referenced, and the assertion stops
            # tconverter at the end
            self.assertIn(r.rc, (134, -6), r.err)
            self.assertIn("m_refCount == 0", r.err)
            return
        if LINUX:
            self.assertEqual(r.rc, 0, r.err)
            self.assertEqual(failed, [])
        else:
            # known issue 60: every frame fails, the exit code is 0, and now
            # and then the level writer crashes saving the palette at the
            # end (SIGSEGV in TLevelWriterTzl's destructor)
            self.assertIn(r.rc, (0, -11), r.err)
            self.assertEqual(failed, [f"Frame {f:04d}: conversion failed!" for f in range(1, 9)])
            if r.rc != 0:
                return
        self.assertEqual(r.files(), ["x.tlv", "x.tpl"])
        self.assertEqual(r.out_lines[-1], "Conversion terminated!")

    def test_toonz_raster_to_full_raster(self):
        r = self.tconverter("tlv_to_png", "@D/card_tz.tlv", "@OUT/x..png")
        self.assertEqual(r.rc, 0, r.err)
        if LINUX:
            self.expect_converted(r, "card_tz.tlv")
            self.assertEqual(r.files(), ["x.0001.png"])
        else:  # known issue 60
            self.assertIn("Frame 1: conversion failed!", r.out_lines)
            self.assertEqual(r.files(), [])

    # --- options --------------------------------------------------------------

    def test_width_scales_the_frames(self):
        r = self.tconverter("width", "@D/bg_gradient..png", "@OUT/x..png", "-w", "100")
        self.expect_converted(r, "bg_gradient..png")
        self.assertEqual(self.size(self.drawings / "bg_gradient.0001.png"), (320, 180))
        # as it is: the resampled frame is a pixel wider and taller than
        # the asked width and its proportional height (100 x 56)
        self.assertEqual(self.size(r.out_dir / "x.0001.png"), (101, 57))

    def test_range_picks_the_frames(self):
        r = self.tconverter("range", "@D/bg_gradient..png", "@OUT/x..png", "-range", "2", "4")
        self.expect_converted(r, "bg_gradient..png")
        self.assertEqual(r.files(), ["x.0002.png", "x.0003.png", "x.0004.png"])

    def test_a_scene_gives_the_format_settings(self):
        r = self.tconverter("scene", "@D/bg_gradient..png", "@OUT/x..tif", "-s",
                            "@PROJECT/scenes/raster_png_basic.tnz")
        self.expect_converted(r, "bg_gradient..png")
        self.assertEqual(len(r.files()), 8)

    def test_an_extension_alone_writes_next_to_the_source(self):
        r = self.tconverter("ext_only", "@D/card_main..png", "tif")
        self.expect_converted(r, "card_main..png")
        self.assertTrue((self.drawings / "card_main.0001.tif").is_file())
        self.assertEqual(r.files(), [])

    # --- as it is, and wrong ----------------------------------------------------

    def test_a_width_for_vectors_crashes(self):
        # known issue 61: convert() asks a pli level for its image size,
        # which vectors have not (a null pointer)
        r = self.tconverter("pli_width", "@D/vec_circle.pli", "@OUT/x..png", "-w", "200")
        # SIGSEGV (-11); in the sanitizer build AddressSanitizer reports it
        # and exits with 1
        self.assertNotEqual(r.rc, 0)
        self.assertNotIn("Conversion terminated!", r.out_lines)
        self.assertEqual(r.files(), [])

    def test_the_toonzlib_styles_are_unknown(self):
        # tconverter registers no style of toonzlib (texture, MyPaint, the
        # image styles): a level with one cannot be read
        r = self.tconverter("vec_styles", "@D/vec_styles.pli", "@OUT/x..png")
        # (with the sanitizers, LeakSanitizer exits with 1: that path leaks)
        self.assertEqual(r.rc, 1 if ARGS.sanitizers else 255)
        # (the leak report follows under the sanitizers)
        self.assertEqual(r.out_lines[:2],
                         ["Loading vec_styles.pli", "Untrapped exception: Unknown color style id; id = 103"])

    # --- errors -----------------------------------------------------------------

    def test_usage_errors_exit_1(self):
        r = self.tconverter("no_arguments")
        self.assertEqual(r.rc, 1)
        self.assertIn("Usage error: missing argument", r.err)

    def test_a_missing_source_exits_1(self):
        r = self.tconverter("missing_source", "@D/nope..png", "@OUT/x..png")
        self.assertEqual(r.rc, 1)
        self.assertEqual(r.out_lines, ["nope..png level doesn't exist."])
        self.assertEqual(r.files(), [])

    def test_pli_and_3gp_targets_exit_1(self):
        for ext in ("pli", "3gp"):
            with self.subTest(ext=ext):
                r = self.tconverter(f"to_{ext}", "@D/bg_gradient..png", f"@OUT/x.{ext}")
                self.assertEqual(r.rc, 1)
                self.assertEqual(r.out_lines, ["Loading bg_gradient..png", f"Cannot convert to .{ext} format."])
                self.assertEqual(r.files(), [])

    def test_a_bad_scene_exits_1_and_a_missing_one_255(self):
        r = self.tconverter("bad_scene", "@D/bg_gradient..png", "@OUT/x..png", "-s", "@PROJECT/scenes/x.txt")
        self.assertEqual(r.rc, 1)
        self.assertEqual(r.out_lines, ["Loading bg_gradient..png", "Invalid scene file: conversion terminated!"])
        r = self.tconverter("missing_scene", "@D/bg_gradient..png", "@OUT/x..png", "-s",
                            "@PROJECT/scenes/nope.tnz")
        self.assertEqual(r.rc, 255)  # main() returns -1, and prints nothing more
        self.assertEqual(r.out_lines, ["Loading bg_gradient..png"])
        self.assertEqual(r.files(), [])


def main(argv: list[str]) -> int:
    global ARGS
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--tconverter", required=True, type=Path)
    parser.add_argument("--stuff", required=True, type=Path)
    parser.add_argument("--project", required=True, type=Path)
    parser.add_argument("--work", required=True, type=Path)
    parser.add_argument("--xvfb", action="store_true")
    parser.add_argument("--assertions", action="store_true",
                        help="tconverter was built with its assertions (no NDEBUG)")
    parser.add_argument("--sanitizers", action="store_true",
                        help="tconverter was built with the sanitizers")
    ARGS, rest = parser.parse_known_args(argv)
    program = unittest.main(argv=[sys.argv[0], *rest], exit=False, verbosity=2)
    return 0 if program.result.wasSuccessful() else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
