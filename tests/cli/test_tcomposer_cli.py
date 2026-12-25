#!/usr/bin/env python3
"""tcomposer's command line, before step 11 of doc/nexttoonz_core_noqt.md.

Step 11a: characterization tests, written against tcomposer as it is, so
that step 11c (tcomposer becomes a shell over the engine API) keeps every
one of these: exit codes, the lines it prints, the files it writes. The
pixels themselves are the golden tests' business (tests/golden).

Each test runs tcomposer on scratch copies of the stuff directory and the
reference project (never the source tree), with a timeout. Lines whose
order depends on the threads are only checked as a set; with -nthreads 1
the order is checked too.

    test_tcomposer_cli.py --tcomposer <path> --stuff <stuff dir>
        --project <reference project> --work <scratch dir> [--xvfb]
        [unittest arguments, e.g. -v or a test name]

What a frame that fails to compute does (tcomposer waited for ever until
step 11c, known issue 54) is tested one level down, in
tests/unit/thread/test_movierenderer.cpp: no scene of the reference project
makes a frame fail.
"""

from __future__ import annotations

import argparse
import os
import re
import shutil
import subprocess
import sys
import unittest
from pathlib import Path

from PIL import Image, ImageChops

ARGS: argparse.Namespace | None = None
TIMEOUT = 120

SCENE = "scenes/raster_png_basic.tnz"  # 8 frames, 320x180, output +outputs/raster_png_basic.png


class Run:
    def __init__(self, rc: int, out: str, err: str, out_dir: Path):
        self.rc = rc
        self.out_lines = [l.rstrip() for l in out.splitlines() if l.strip()]
        # what tcomposer writes to stderr: under xvfb-run it arrives merged
        # into stdout, so the messages are looked for in both
        self.err = err + out
        self.out_dir = out_dir

    def files(self) -> list[str]:
        return sorted(p.name for p in self.out_dir.iterdir()) if self.out_dir.is_dir() else []

    def lines_after(self, first: str) -> list[str]:
        """tcomposer's own lines: from 'Loading <scene>' on (the plugin
        loader and TEnv print before it)."""
        for i, line in enumerate(self.out_lines):
            if line.startswith(first):
                return self.out_lines[i:]
        return []


class TcomposerCli(unittest.TestCase):
    work: Path

    @classmethod
    def setUpClass(cls):
        assert ARGS is not None
        cls.work = ARGS.work.resolve()
        if cls.work.exists():
            shutil.rmtree(cls.work)
        cls.work.mkdir(parents=True)
        shutil.copytree(ARGS.stuff, cls.work / "stuff", symlinks=True)
        (cls.work / "stuff" / "projects").mkdir(exist_ok=True)
        shutil.copytree(ARGS.project, cls.work / "project", symlinks=True)

    def tcomposer(self, name: str, *args: str) -> Run:
        out_dir = self.work / "out" / name
        out_dir.mkdir(parents=True, exist_ok=True)
        cmd = [str(ARGS.tcomposer.resolve()),
               *[a.replace("@OUT", str(out_dir)).replace("@PROJECT", str(self.work / "project")) for a in args],
               "-TOONZROOT", str(self.work / "stuff")]
        env = dict(os.environ, QT_MAC_DISABLE_FOREGROUND_APPLICATION_TRANSFORM="1")
        if sys.platform.startswith("linux"):
            env.setdefault("QT_QPA_PLATFORM", "offscreen")
        if ARGS.xvfb:
            env["QT_QPA_PLATFORM"] = "xcb"
            env["LIBGL_ALWAYS_SOFTWARE"] = "1"
            cmd = ["xvfb-run", "-a", "-s", "-screen 0 1280x1024x24 -noreset", *cmd]
        try:
            p = subprocess.run(cmd, env=env, cwd=self.work, capture_output=True, text=True, timeout=TIMEOUT)
        except subprocess.TimeoutExpired:
            self.fail(f"tcomposer did not finish in {TIMEOUT} s: {' '.join(cmd)}")
        return Run(p.returncode, p.stdout, p.stderr, out_dir)

    def frames(self, run: Run, ext: str = "png") -> list[int]:
        return [int(f.split(".")[-2]) for f in run.files() if f.endswith("." + ext)]

    # --- rendering -------------------------------------------------------

    def test_single_thread_render_prints_in_order(self):
        r = self.tcomposer("basic", f"@PROJECT/{SCENE}", "-o", "@OUT/x.png", "-nthreads", "1")
        self.assertEqual(r.rc, 0, r.err)
        self.assertEqual(self.frames(r), list(range(1, 9)))
        lines = r.lines_after("Loading ")
        out = str(r.out_dir)
        self.assertEqual(lines[:4], ["Loading raster_png_basic", "project: reference_project",
                                     "scene loaded", f"Generating {out}/x.png"])
        self.assertEqual(lines[4:12], [f"{out}/x.{f:04d}.png computed" for f in range(1, 9)])
        self.assertTrue(lines[12].startswith("Compositing completed in "), lines[12:])
        self.assertTrue(any(l.endswith("seconds spent on rendering") for l in lines[13:]))
        with Image.open(r.out_dir / "x.0001.png") as im:
            self.assertEqual(im.size, (320, 180))

    def test_range_step_and_a_range_past_the_end(self):
        r = self.tcomposer("range", f"@PROJECT/{SCENE}", "-o", "@OUT/x.png", "-range", "2", "4")
        self.assertEqual((r.rc, self.frames(r)), (0, [2, 3, 4]))
        r = self.tcomposer("step", f"@PROJECT/{SCENE}", "-o", "@OUT/x.png", "-step", "3")
        self.assertEqual((r.rc, self.frames(r)), (0, [1, 4, 7]))
        r = self.tcomposer("past_end", f"@PROJECT/{SCENE}", "-o", "@OUT/x.png", "-range", "7", "20")
        self.assertEqual((r.rc, self.frames(r)), (0, [7, 8]))

    def test_shrink_halves_the_image(self):
        r = self.tcomposer("shrink", f"@PROJECT/{SCENE}", "-o", "@OUT/x.png", "-shrink", "2", "-range", "1", "1")
        self.assertEqual(r.rc, 0, r.err)
        with Image.open(r.out_dir / "x.0001.png") as im:
            self.assertEqual(im.size, (160, 90))

    def test_thread_counts_by_name_and_number(self):
        for value in ("single", "half", "all", "3"):
            with self.subTest(nthreads=value):
                r = self.tcomposer(f"nthreads_{value}", f"@PROJECT/{SCENE}", "-o", "@OUT/x.png",
                                   "-nthreads", value, "-range", "1", "2")
                self.assertEqual((r.rc, self.frames(r)), (0, [1, 2]))
                out = str(r.out_dir)
                self.assertEqual(sorted(l for l in r.out_lines if l.endswith(" computed")),
                                 [f"{out}/x.0001.png computed", f"{out}/x.0002.png computed"])

    def test_a_bad_thread_count_stops_before_rendering(self):
        for value in ("0", "abc"):
            with self.subTest(nthreads=value):
                r = self.tcomposer(f"nthreads_bad_{value}", f"@PROJECT/{SCENE}", "-o", "@OUT/x.png", "-nthreads", value)
                self.assertEqual(r.rc, 1)
                self.assertEqual(r.lines_after("Loading ")[-1], "Qualifier 'nthreads': bad input")
                self.assertEqual(r.files(), [])

    def test_tile_sizes_by_name_and_number(self):
        for value in ("none", "large", "medium", "small", "1"):
            with self.subTest(maxtilesize=value):
                r = self.tcomposer(f"tile_{value}", f"@PROJECT/{SCENE}", "-o", "@OUT/x.png",
                                   "-maxtilesize", value, "-range", "1", "1")
                self.assertEqual((r.rc, self.frames(r)), (0, [1]))

    def test_a_bad_tile_size_stops_before_rendering(self):
        for value in ("-3", "xyz"):
            with self.subTest(maxtilesize=value):
                r = self.tcomposer(f"tile_bad_{value}", f"@PROJECT/{SCENE}", "-o", "@OUT/x.png", "-maxtilesize", value)
                self.assertEqual(r.rc, 1)
                self.assertEqual(r.lines_after("Loading ")[-1], "Qualifier 'maxtilesize': bad input")
                self.assertEqual(r.files(), [])

    def test_without_o_the_output_settings_decide(self):
        r = self.tcomposer("default_out", f"@PROJECT/{SCENE}", "-range", "1", "1")
        self.assertEqual(r.rc, 0, r.err)
        outputs = self.work / "project" / "outputs"
        self.assertIn(f"Generating {outputs}/raster_png_basic.png", r.out_lines)
        self.assertTrue((outputs / "raster_png_basic.0001.png").is_file())

    def test_the_extension_of_o_picks_the_format(self):
        r = self.tcomposer("tif", f"@PROJECT/{SCENE}", "-o", "@OUT/x.tif", "-range", "1", "2")
        self.assertEqual((r.rc, self.frames(r, "tif")), (0, [1, 2]))

    def test_multimedia_writes_a_level_per_column(self):
        r = self.tcomposer("multimedia", "@PROJECT/scenes/stage_showcase.tnz", "-o", "@OUT/x.png",
                           "-multimedia", "1", "-range", "1", "2", "-nthreads", "1")
        self.assertEqual(r.rc, 0, r.err)
        columns = sorted({f.rsplit(".", 2)[0] for f in r.files()})
        self.assertEqual(columns, sorted([
            "x_ColorCardFx(ColorCard01)", "x_filter_red(Col17)", "x_on_peg1(Col11)", "x_on_peg2(Col12)",
            "x_opacity_110(Col16)", "x_path_aim(Col13)", "x_rot_scale(Col9)", "x_shear(Col10)",
            "x_so_2_to_8(Col15)", "x_so_5(Col14)", "x_timing(Col19)", "x_y_const(Col8)", "x_y_ease(Col4)",
            "x_y_ease_pct(Col5)", "x_y_expo(Col6)", "x_y_expr(Col7)", "x_y_linear(Col2)", "x_y_speed(Col3)"]))
        self.assertEqual(len(r.files()), 36)
        # one line for each frame of each column. The number is the column's
        # place in a set ordered by address, where the column without frames
        # takes one too: any 18 numbers (known issue 83)
        line = re.compile(re.escape(str(r.out_dir)) + r"/x\.png, column (\d+), frame (\d+) computed$")
        computed = [m.groups() for m in map(line.match, r.out_lines) if m]
        self.assertEqual(len(set(computed)), 36, r.out_lines)
        self.assertEqual(len({column for column, _ in computed}), 18)
        self.assertEqual({frame for _, frame in computed}, {"1", "2"})

    def test_a_corrupt_or_missing_input_frame_still_renders(self):
        # the level's image cannot be read: that layer is left out of the
        # frame, the render succeeds (it is not a failed frame)
        project = self.work / "project_broken_input"
        if not project.exists():
            shutil.copytree(self.work / "project", project, symlinks=True)
        frame2 = project / "drawings" / "bg_gradient.0002.png"
        frame2.write_bytes(b"not a png" * 10)
        (project / "drawings" / "bg_gradient.0003.png").unlink()
        r = self.tcomposer("broken_input", str(project / SCENE), "-o", "@OUT/x.png", "-nthreads", "1")
        if ARGS.assertions:
            # with assertions (the sanitizer build), assert(false) in
            # TLevelColumnFx::getImageInfo stops tcomposer before any frame
            self.assertIn(r.rc, (134, -6))  # SIGABRT
            return
        self.assertEqual((r.rc, self.frames(r)), (0, list(range(1, 9))))
        self.assertFalse(any(" failed" in l for l in r.out_lines))

    def test_the_external_program_fx_starts_no_program(self):
        # Decision Q13f-C (known issue 76): tcomposer installs no runner for
        # the external program fx, so the program a scene names is never
        # started. The scene is fx_blur_over_colorcard with its blur turned
        # into an external program fx whose <path> is a script that leaves
        # a marker file; the fx passes its input through (its output never
        # reached the tile), so the frame is the one without the fx.
        if sys.platform == "win32":
            self.skipTest("the marker script is a shell script")
        scenes = self.work / "project" / "scenes"
        text = (scenes / "fx_blur_over_colorcard.tnz").read_text()
        marker = self.work / "external_program_ran"
        script = self.work / "leave_a_marker.sh"
        script.write_text(f"#!/bin/sh\ntouch '{marker}'\n")
        script.chmod(0o755)
        blur = re.search(r"<STD_blurFx id='7'>.*?</STD_blurFx>", text, re.S)
        self.assertIsNotNone(blur)
        external = f"""<externalProgramFx id='7'>
            <name>
              nexttoonzMarker 
            </name>
            <path>
              "{script}" 
            </path>
            <args>
              "$src $out" 
            </args>
            <params>
              </params>
            <ports>
              <port name='src' ext='png'/>
              <outport name='out' ext='png'/>
              </ports>
            <super>
              <params>
                </params>
              <ports>
                <src>
                  <Toonz_columnFx id='6'/>
                </src>
                </ports>
              <numberId>
                1 
              </numberId>
              <name>
                External01 
              </name>
              <fxId>
                External01 
              </fxId>
              <opened>
                0 
              </opened>
              </super>
          </externalProgramFx>"""
        (scenes / "external_program.tnz").write_text(
            text.replace(blur.group(0), external).replace("<STD_blurFx id='7'/>", "<externalProgramFx id='7'/>"))
        internal = re.search(r"<internal>.*?</internal>", text, re.S).group(0)
        (scenes / "external_program_none.tnz").write_text(
            text.replace(internal, "<internal>\n        </internal>")
                .replace("<STD_blurFx id='7'/>", "<Toonz_columnFx id='6'/>"))

        frames = []
        for name in ("external_program", "external_program_none"):
            r = self.tcomposer(name, f"@PROJECT/scenes/{name}.tnz", "-o", "@OUT/x.png",
                               "-range", "1", "1", "-nthreads", "1")
            self.assertEqual((r.rc, self.frames(r)), (0, [1]), r.err)
            with Image.open(r.out_dir / "x.0001.png") as im:
                frames.append(im.convert("RGBA"))
        self.assertFalse(marker.exists(), "the external program ran")
        self.assertEqual(frames[0].size, frames[1].size)
        self.assertIsNone(ImageChops.difference(frames[0], frames[1]).getbbox())

    # --- errors ----------------------------------------------------------

    def test_an_empty_range_or_a_step_under_1_exits_1(self):
        # tcomposer waited for ever on these until step 11c
        for name, args in (("reversed_range", ("-range", "5", "2")), ("step_0", ("-step", "0")),
                           ("step_negative", ("-step", "-1"))):
            with self.subTest(case=name):
                r = self.tcomposer(name, f"@PROJECT/{SCENE}", "-o", "@OUT/x.png", "-nthreads", "1", *args)
                self.assertEqual(r.rc, 1)
                self.assertEqual(r.files(), [])
                last = r.lines_after("Loading ")[-1]
                self.assertTrue(last in ("the range is empty: it ends before it starts",
                                         "the step must be 1 or more"), last)

    def test_usage_errors_exit_1(self):
        r = self.tcomposer("unknown_qualifier", f"@PROJECT/{SCENE}", "-bogus", "1")
        self.assertEqual(r.rc, 1)
        self.assertIn("Usage error: unknown qualifier '-bogus'", r.err)
        r = self.tcomposer("no_arguments")
        self.assertEqual(r.rc, 1)
        self.assertIn("Usage error: missing argument", r.err)

    def test_a_missing_scene_exits_254(self):
        r = self.tcomposer("missing_scene", "@PROJECT/scenes/nope.tnz", "-o", "@OUT/x.png")
        self.assertEqual(r.rc, 254)  # main() returns -2
        self.assertEqual(r.lines_after("Loading "), ["Loading nope", "project: reference_project"])
        self.assertEqual(r.files(), [])

    def test_a_scene_outside_any_project_exits_254(self):
        loose = self.work / "loose"
        loose.mkdir(exist_ok=True)
        shutil.copy(self.work / "project" / SCENE, loose / "x.tnz")
        r = self.tcomposer("outside_project", str(loose / "x.tnz"), "-o", "@OUT/x.png")
        self.assertEqual(r.rc, 254)
        self.assertIn("Couldn't find the project", r.err)
        lines = r.lines_after("Loading ")
        self.assertEqual(lines[0], "Loading x")
        # nothing after it but that message (on stdout under xvfb-run)
        self.assertEqual([l for l in lines[1:] if l != "Couldn't find the project"], [])

    def test_frames_that_cannot_be_saved_fail_and_exit_255(self):
        blocker = self.work / "blocker"  # a file where the output folder should be
        blocker.write_text("not a folder")
        r = self.tcomposer("unwritable", f"@PROJECT/{SCENE}", "-o", str(blocker / "x.png"),
                           "-range", "1", "2", "-nthreads", "1")
        self.assertEqual(r.rc, 255)  # main() returns -1: not every frame was saved
        self.assertEqual([l for l in r.out_lines if " failed" in l],
                         [f"{blocker}/x.0001.png failed: Toonz Exception",
                          f"{blocker}/x.0002.png failed: Toonz Exception"])
        self.assertTrue(any(l.startswith("Compositing completed in ") for l in r.out_lines))


def main(argv: list[str]) -> int:
    global ARGS
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--tcomposer", required=True, type=Path)
    parser.add_argument("--stuff", required=True, type=Path)
    parser.add_argument("--project", required=True, type=Path)
    parser.add_argument("--work", required=True, type=Path)
    parser.add_argument("--xvfb", action="store_true")
    parser.add_argument("--assertions", action="store_true",
                        help="tcomposer was built with its assertions (no NDEBUG)")
    ARGS, rest = parser.parse_known_args(argv)
    program = unittest.main(argv=[sys.argv[0], *rest], exit=False, verbosity=2)
    return 0 if program.result.wasSuccessful() else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
