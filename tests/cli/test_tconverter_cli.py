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

Step 11.1c (tconverter as a shell over nt::ConvertJob) fixed what these
tests first pinned as it was: known issue 60 (on macOS and Windows every
frame of a conversion from or to tlv failed, the lzo helpers not found
without a Qt application object; and writing a tlv ended reading a
palette already deleted), 61 (a width for a vector level crashed), 62
(every vector frame came out 1 x 1, empty) and the styles of colorfx,
which tconverter did not register. What stays as it was is said where it
is tested.
"""

from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys
import unittest
from pathlib import Path

from PIL import Image, ImageChops, ImageStat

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
        # SystemVar.ini, on Linux in ~/.config/NextToonz, so the tests give it
        # a home of its own with one pointing at the copy of stuff (in a
        # build with assertions, the Preferences need it). On macOS TEnv
        # reads <app>.app/Contents/Resources/SystemVar.ini relative to the
        # current folder (known issue 64), so the tests run tconverter from
        # a folder with one. Since step 11.1c what tconverter writes depends
        # on stuff: the styles that draw from the library.
        stuff = cls.work / "stuff"
        cls.home = cls.work / "home"
        folders = {"TOONZROOT": "", "OPENTOONZROOT": "", "TOONZCACHEROOT": "/cache",
                   "TOONZCONFIG": "/config", "TOONZFXPRESETS": "/fxs", "TOONZLIBRARY": "/library",
                   "TOONZPROFILES": "/profiles", "OpenToonzPROFILES": "/profiles",
                   "TOONZPROJECTS": "/projects", "TOONZSTUDIOPALETTE": "/studiopalette"}
        text = "[General]\n" + "".join(f'{k}="{stuff}{v}"\n' for k, v in folders.items())
        for ini in (cls.home / ".config" / "NextToonz" / "SystemVar.ini",
                    cls.work / "NextToonz.app" / "Contents" / "Resources" / "SystemVar.ini"):
            ini.parent.mkdir(parents=True)
            ini.write_text(text)

    @property
    def drawings(self) -> Path:
        return self.work / "project" / "drawings"

    def tconverter(self, name: str, *args: str, cwd: Path | None = None,
                   home: Path | None = None) -> Run:
        out_dir = self.work / "out" / name
        out_dir.mkdir(parents=True, exist_ok=True)
        cmd = [str(ARGS.tconverter.resolve()),
               *[a.replace("@OUT", str(out_dir)).replace("@D", str(self.drawings))
                  .replace("@PROJECT", str(self.work / "project")) for a in args]]
        env = dict(os.environ, QT_MAC_DISABLE_FOREGROUND_APPLICATION_TRANSFORM="1")
        if LINUX:
            env["HOME"] = str(home or self.home)
            env.setdefault("QT_QPA_PLATFORM", "offscreen")
        if ARGS.xvfb:
            env["QT_QPA_PLATFORM"] = "xcb"
            env["LIBGL_ALWAYS_SOFTWARE"] = "1"
            cmd = ["xvfb-run", "-a", "-s", "-screen 0 1280x1024x24 -noreset", *cmd]
        try:
            p = subprocess.run(cmd, env=env, cwd=cwd or self.work, capture_output=True, text=True,
                               timeout=TIMEOUT)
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
        # known issue 62 (fixed in 11.1c): every frame was 1 x 1 and empty;
        # now the frames' bounding box, enlarged by 2
        with Image.open(r.out_dir / "x.0001.png") as im:
            self.assertGreater(im.size[0], 50)
            self.assertGreater(im.size[1], 50)
            self.assertIsNotNone(im.getbbox())  # not all transparent

    def test_full_raster_to_toonz_raster(self):
        # known issue 60 (fixed in 11.1c), on every platform
        r = self.tconverter("png_to_tlv", "@D/bg_gradient..png", "@OUT/x.tlv")
        self.expect_converted(r, "bg_gradient..png")
        self.assertEqual(r.files(), ["x.tlv", "x.tpl"])

    def test_toonz_raster_to_full_raster(self):
        # known issue 60 (fixed in 11.1c), on every platform
        r = self.tconverter("tlv_to_png", "@D/card_tz.tlv", "@OUT/x..png")
        self.expect_converted(r, "card_tz.tlv")
        self.assertEqual(r.files(), ["x.0001.png"])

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

    def test_vectors_draw_what_the_renderer_draws(self):
        # known issue 62: tcomposer's render of the same frame of the same
        # level (the golden baseline of vector_basic, vec_circle alone in a
        # 320 x 180 camera), and tconverter's, scaled to its width: the
        # drawings match but for the antialiasing of their edges
        r = self.tconverter("pli_vs_golden", "@D/vec_circle.pli", "@OUT/x..png",
                            "-w", "297", "-range", "1", "1")
        self.expect_converted(r, "vec_circle.pli")
        golden = ARGS.project.parent.parent / "golden" / "expected" / "vector_basic" / "vector_basic.0001.png"
        with Image.open(r.out_dir / "x.0001.png") as a, Image.open(golden) as g:
            a, g = a.convert("RGBA"), g.convert("RGBA")
            a = a.crop(a.getchannel("A").getbbox())
            g = g.crop(g.getchannel("A").getbbox())
            self.assertLessEqual(abs(a.size[0] - g.size[0]), 1, (a.size, g.size))
            self.assertLessEqual(abs(a.size[1] - g.size[1]), 1, (a.size, g.size))
            a = a.resize(g.size, Image.BILINEAR)
            diff = ImageChops.difference(a, g)
            means = ImageStat.Stat(diff).mean
            self.assertTrue(all(m < 4 for m in means), means)  # out of 255
            # (measured on macOS: 0.5, 0.3, 0.5, 1.4 and 2.3 %)
            pixels = diff.width * diff.height
            data = diff.get_flattened_data() if hasattr(diff, "get_flattened_data") else diff.getdata()
            far = sum(1 for p in data if max(p) > 32)
            self.assertLess(far / pixels, 0.06)

    def test_a_width_scales_vectors(self):
        # known issue 61 (fixed in 11.1c): it crashed
        r = self.tconverter("pli_width", "@D/vec_circle.pli", "@OUT/x..png", "-w", "200")
        self.expect_converted(r, "vec_circle.pli")
        self.assertEqual(len(r.files()), 8)
        # the bounding box of every frame, enlarged by 2, scaled to 200
        self.assertIn(self.size(r.out_dir / "x.0001.png")[0], (200, 201))

    def test_every_style_reads(self):
        # tconverter registered no style of colorfx ("Unknown color style
        # id; id = 103", exit code 255): the engine for levels does
        r = self.tconverter("vec_styles", "@D/vec_styles.pli", "@OUT/x..png")
        self.expect_converted(r, "vec_styles.pli")
        self.assertGreater(len(r.files()), 0)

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

    def test_without_a_stuff_folder_nothing_is_written_where_it_runs(self):
        # Known issue 30: with no SystemVar.ini (and not portable) the stuff
        # folder is an empty path, and every run made
        # profiles/layouts/settings.<user>/preferences.ini in the current
        # folder. The preferences are the defaults then, kept nowhere.
        # On Linux the stuff folder is looked for under HOME, which must be
        # empty too, and is not where it runs: Qt and fontconfig keep their
        # own files there.
        here = self.work / "no_stuff"
        here.mkdir()
        home = self.work / "no_stuff_home"
        home.mkdir()
        self.tconverter("no_stuff", "@D/bg_gradient..png", "@OUT/x..png", cwd=here, home=home)
        self.assertEqual(sorted(p.name for p in here.iterdir()), [])

    def test_ffmpeg_is_looked_for_without_an_application_object(self):
        # Known issue 63: the folder next to the program, where a relative
        # ffmpeg folder is, came from QCoreApplication, which tconverter does
        # not make: Qt warned twice on stderr, and ffmpeg there was never
        # found. Now it comes from the running program's path.
        r = self.tconverter("ffmpeg_dir", "@D/bg_gradient..png", "@OUT/x..png")
        self.expect_converted(r, "bg_gradient..png")
        self.assertNotIn("Please instantiate the QApplication object first", r.err)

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
