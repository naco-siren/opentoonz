#!/usr/bin/env python3
"""tcleanup's command line, before step 11.2 of doc/nexttoonz_core_noqt.md.

Step 11.2a: characterization tests, written against tcleanup as it is, so
that steps 11.2b and 11.2c (tcleanup as a shell over the engine API) keep
its exit codes, the lines it prints and the files it writes. What those
files hold is compared old against new, byte for byte, by the A/B tool of
the same step; here the tests look at which files are written, the lines
and the exit codes.

Each test cleans up a scratch copy of the reference project, with a
scratch copy of the stuff directory, and a timeout (see setUpClass for how
tcleanup finds that copy of stuff).

    test_tcleanup_cli.py --tcleanup <path> --stuff <stuff dir>
        --project <reference project> --work <scratch dir> [--xvfb]
        [--assertions] [--sanitizers] [unittest arguments]

Pinned as they are (the tests say so where they do; decisions of
2026-11-30 in section 10 say which step 11.2c fixes):
- known issue 66: the path of the default cleanup palette ends in a space,
  so tcleanup never finds it ("... is not found!") and never adds its
  styles, where the app's Cleanup room does;
- known issue 34 (macOS): without a stuff folder tcleanup aborts;
- a scene, or a cleanup settings file, outside a project dereferences a
  null project and crashes;
- known issue 67: -overwriteNoPaint on a level cleaned before makes its
  nopaint folder from the coded path ("+drawings/nopaint"), fails, and
  returns 0 having done nothing.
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

from PIL import Image

ARGS: argparse.Namespace | None = None
TIMEOUT = 180
LINUX = sys.platform.startswith("linux")

NOT_FOUND = ("CleanupDefaultPalette file: <stuff>/studiopalette/Global Palettes/"
             "Default Palettes/Cleanup_Palette.tpl  is not found!")


class Run:
    def __init__(self, rc, out: str, err: str, work: Path):
        self.rc = rc
        self.out_lines = [l.rstrip().replace(str(work / "stuff"), "<stuff>").replace(str(work), "<w>")
                          for l in out.splitlines() if l.strip() and not l.startswith("varName:")]
        self.err = err + out  # xvfb-run merges stderr into stdout


class TcleanupCli(unittest.TestCase):
    """Each test gets a fresh copy of the project (tcleanup writes into it)."""

    @classmethod
    def setUpClass(cls):
        assert ARGS is not None
        cls.root = ARGS.work.resolve()
        if cls.root.exists():
            shutil.rmtree(cls.root)
        cls.root.mkdir(parents=True)
        stuff = cls.root / "stuff"
        shutil.copytree(ARGS.stuff, stuff, symlinks=True)
        (stuff / "projects").mkdir(exist_ok=True)
        # tcleanup has no -TOONZROOT: TEnv reads the stuff folder from
        # SystemVar.ini, on Linux in ~/.config/OpenToonz (the tests give it a
        # home of its own), on macOS in OpenToonz.app/Contents/Resources
        # relative to the current folder (known issue 64; the tests run it
        # from a folder with one). Both point at the copy of stuff.
        folders = {"TOONZROOT": "", "OPENTOONZROOT": "", "TOONZCACHEROOT": "/cache",
                   "TOONZCONFIG": "/config", "TOONZFXPRESETS": "/fxs", "TOONZLIBRARY": "/library",
                   "TOONZPROFILES": "/profiles", "OpenToonzPROFILES": "/profiles",
                   "TOONZPROJECTS": "/projects", "TOONZSTUDIOPALETTE": "/studiopalette"}
        text = "[General]\n" + "".join(f'{k}="{stuff}{v}"\n' for k, v in folders.items())
        cls.home = cls.root / "home"
        cls.with_ini = cls.root / "run"
        for ini in (cls.home / ".config" / "OpenToonz" / "SystemVar.ini",
                    cls.with_ini / "OpenToonz.app" / "Contents" / "Resources" / "SystemVar.ini"):
            ini.parent.mkdir(parents=True)
            ini.write_text(text)

    def setUp(self):
        self.work = self.root / "cases" / self._testMethodName
        if self.work.exists():
            shutil.rmtree(self.work)
        self.work.mkdir(parents=True)
        self.project = self.work / "project"
        shutil.copytree(ARGS.project, self.project, symlinks=True)

    def tcleanup(self, *args: str, home: Path | None = None, cwd: Path | None = None) -> Run:
        cmd = [str(ARGS.tcleanup.resolve()),
               *[a.replace("@P", str(self.project)).replace("@W", str(self.work)) for a in args]]
        env = dict(os.environ, QT_MAC_DISABLE_FOREGROUND_APPLICATION_TRANSFORM="1")
        if LINUX:
            env["HOME"] = str(home or self.home)
            env.setdefault("QT_QPA_PLATFORM", "offscreen")
        if ARGS.xvfb:
            env["QT_QPA_PLATFORM"] = "xcb"
            env["LIBGL_ALWAYS_SOFTWARE"] = "1"
            cmd = ["xvfb-run", "-a", "-s", "-screen 0 1280x1024x24", *cmd]
        try:
            p = subprocess.run(cmd, env=env, cwd=cwd or self.with_ini, capture_output=True, text=True,
                               timeout=TIMEOUT)
        except subprocess.TimeoutExpired:
            self.fail(f"tcleanup did not finish in {TIMEOUT} s: {' '.join(cmd)}")
        # the stuff copy's lines are shown as <stuff>
        r = Run(p.returncode, p.stdout, p.stderr, self.work)
        r.out_lines = [l.replace(str(self.root / "stuff"), "<stuff>") for l in r.out_lines]
        return r

    def files(self, sub: str) -> list[str]:
        d = self.project / sub
        return sorted(p.name for p in d.iterdir()) if d.is_dir() else []

    def cleaned_lines(self, frames: list[str], skipped=False) -> list[str]:
        lines = ["project:reference_project", "targetPath = +drawings/bg_gradient.tlv",
                 "cleanupping bg_gradient path=<w>/project/drawings/bg_gradient.tlv"]
        for i, f in enumerate(frames):
            lines.append(f"  {f}")
            if skipped:
                lines.append("  skipped")
            elif i == 0:
                lines.append(NOT_FOUND)  # known issue 66, after the first frame
        lines.append("updating scene raster_png_basic")
        return lines

    # --- a scene ------------------------------------------------------------------

    def test_cleans_the_full_raster_levels_and_saves_the_scene(self):
        scene = self.project / "scenes" / "raster_png_basic.tnz"
        original = scene.read_bytes()
        r = self.tcleanup("@P/scenes/raster_png_basic.tnz")
        self.assertEqual(r.rc, 0, r.err)
        frames = [f"{f:04d}" for f in range(1, 9)]
        self.assertEqual(r.out_lines, self.cleaned_lines(frames))
        # the level, its palette, the copies without paint
        self.assertIn("bg_gradient.tlv", self.files("drawings"))
        self.assertIn("bg_gradient.tpl", self.files("drawings"))
        self.assertEqual(self.files("drawings/nopaint"), ["bg_gradient_np.tlv", "bg_gradient_np.tpl"])
        # the scene saved over, with a backup and an icon
        self.assertNotEqual(scene.read_bytes(), original)
        self.assertEqual((self.project / "scenes" / "raster_png_basic.tnz.bak").read_bytes(), original)
        text = scene.read_text()
        self.assertIn('"+drawings/bg_gradient.tlv"', text)
        self.assertIn("<scannedPath>", text)
        with Image.open(self.project / "scenes" / "sceneIcons" / "raster_png_basic .png") as icon:
            self.assertGreater(icon.size[0], 0)
        # the farm log
        log = (self.root / "stuff" / "toonzfarm" / "tcleanup.log").read_text(errors="replace")
        self.assertIn("cleanupping", log)

    def test_known_issue_66_the_default_cleanup_palette_is_not_found(self):
        palette = self.root / "stuff" / "studiopalette" / "Global Palettes" / "Default Palettes" / "Cleanup_Palette.tpl"
        self.assertTrue(palette.is_file())  # it is there, without the space
        r = self.tcleanup("@P/scenes/raster_png_basic.tnz")
        self.assertIn(NOT_FOUND, r.out_lines)

    def test_a_second_run_skips_the_cleaned_frames(self):
        self.assertEqual(self.tcleanup("@P/scenes/raster_png_basic.tnz").rc, 0)
        level = (self.project / "drawings" / "bg_gradient.tlv").read_bytes()
        r = self.tcleanup("@P/scenes/raster_png_basic.tnz")
        self.assertEqual(r.rc, 0, r.err)
        self.assertEqual(r.out_lines, self.cleaned_lines([f"{f:04d}" for f in range(1, 9)], skipped=True))
        self.assertEqual((self.project / "drawings" / "bg_gradient.tlv").read_bytes(), level)

    def test_overwrite_all_cleans_them_again_the_same(self):
        self.assertEqual(self.tcleanup("@P/scenes/raster_png_basic.tnz").rc, 0)
        first = {n: (self.project / n).read_bytes() for n in
                 ("drawings/bg_gradient.tlv", "drawings/bg_gradient.tpl", "scenes/raster_png_basic.tnz")}
        r = self.tcleanup("@P/scenes/raster_png_basic.tnz", "-overwriteAll")
        self.assertEqual(r.rc, 0, r.err)
        self.assertEqual(r.out_lines, self.cleaned_lines([f"{f:04d}" for f in range(1, 9)]))
        for n, data in first.items():
            self.assertEqual((self.project / n).read_bytes(), data, n)

    def test_known_issue_67_overwrite_no_paint_does_nothing_on_a_cleaned_level(self):
        self.assertEqual(self.tcleanup("@P/scenes/raster_png_basic.tnz").rc, 0)
        scene = (self.project / "scenes" / "raster_png_basic.tnz").read_bytes()
        r = self.tcleanup("@P/scenes/raster_png_basic.tnz", "-overwriteNoPaint")
        # it makes "+drawings/nopaint" (the coded path), fails and returns 0
        self.assertEqual(r.rc, 0, r.err)
        self.assertEqual(r.out_lines, ["project:reference_project"])
        self.assertEqual((self.project / "scenes" / "raster_png_basic.tnz").read_bytes(), scene)

    def test_only_visible_columns(self):
        # every column of the scene is visible: the same as without
        r = self.tcleanup("@P/scenes/raster_png_basic.tnz", "-onlyvisible")
        self.assertEqual(r.rc, 0, r.err)
        self.assertEqual(r.out_lines, self.cleaned_lines([f"{f:04d}" for f in range(1, 9)]))

    def test_a_scene_with_nothing_to_clean_is_saved(self):
        # a tlv without a scanned path is not cleaned up
        r = self.tcleanup("@P/scenes/toonz_raster_basic.tnz")
        self.assertEqual(r.rc, 0, r.err)
        self.assertEqual(r.out_lines, ["project:reference_project", "updating scene toonz_raster_basic"])
        self.assertTrue((self.project / "scenes" / "toonz_raster_basic.tnz.bak").is_file())
        self.assertNotIn("nopaint", self.files("drawings"))

    # --- a cleanup settings file ------------------------------------------------------

    def make_settings(self, folder: str) -> Path:
        # the scene's cleanup parameters as a .cln, and a tif beside it
        text = (self.project / "scenes" / "raster_png_basic.tnz").read_text()
        params = re.search(r"<cleanupParameters>(.*?)</cleanupParameters>", text, re.S).group(1)
        d = self.project / folder
        d.mkdir(exist_ok=True)
        (d / "sheet.cln").write_text(params)
        with Image.open(self.project / "drawings" / "bg_gradient.0001.png") as im:
            im.convert("RGB").save(d / "sheet.tif")
        return d / "sheet.cln"

    def test_a_settings_file_cleans_its_tif_and_saves_no_scene(self):
        self.make_settings("scenes")
        scenes = sorted(p.name for p in (self.project / "scenes").iterdir())
        r = self.tcleanup("@P/scenes/sheet.cln")
        if ARGS.sanitizers and r.rc == 1:
            # LeakSanitizer: reading the tif leaks its cloned properties
            # (known issue 65), and this path returns without clearing
            self.assertIn("TLevelReader::getImageInfo", r.err)
        else:
            self.assertEqual(r.rc, 0, r.err)
        r.out_lines = [l for l in r.out_lines if not l.startswith(("=", "Direct leak", "Indirect leak",
                                                                   "SUMMARY", "#", "    #"))]
        self.assertEqual(r.out_lines[:9], [
            "project:reference_project",
            "tifImagePath : <w>/project/scenes/sheet.tif",
            "tif single image found",
            "expose done. frameLength : 1",
            "targetPath = +drawings/sheet.tlv",
            "cleanupping sheet path=<w>/project/drawings/sheet.tlv",
            "  <noframe>",
            NOT_FOUND,
            "Cleanup from Setting file completed"])
        self.assertIn("sheet.tlv", self.files("drawings"))
        self.assertEqual(sorted(p.name for p in (self.project / "scenes").iterdir()), scenes)

    # --- as it is, and wrong ---------------------------------------------------------

    def test_a_settings_file_outside_the_scenes_folder_crashes(self):
        # no project is found for it, and the "Couldn't find the project"
        # line dereferences the null project
        self.make_settings("scans")
        r = self.tcleanup("@P/scans/sheet.cln")
        self.assertNotEqual(r.rc, 0)
        self.assertNotIn("project:reference_project", r.out_lines)
        self.assertNotIn("sheet.tlv", self.files("drawings"))

    def test_a_scene_outside_any_project_crashes(self):
        loose = self.work / "loose"
        loose.mkdir()
        shutil.copy(self.project / "scenes" / "raster_png_basic.tnz", loose / "x.tnz")
        r = self.tcleanup("@W/loose/x.tnz")
        # SIGSEGV (-11); with the sanitizers AddressSanitizer reports it and
        # exits with 1
        self.assertNotEqual(r.rc, 0)
        self.assertNotIn("updating scene x", r.out_lines)

    @unittest.skipIf(LINUX, "the stuff folder comes from ~/.config on Linux")
    def test_known_issue_34_without_stuff_it_aborts(self):
        r = self.tcleanup("@P/scenes/raster_png_basic.tnz", cwd=self.work)
        self.assertIn(r.rc, (-6, 134), r.err)  # abort()
        self.assertEqual(r.out_lines, ['Undefined: ""'])

    # --- errors -------------------------------------------------------------------

    def test_usage_errors_exit_1(self):
        r = self.tcleanup()
        self.assertEqual(r.rc, 1)
        self.assertIn("Usage error: missing argument", r.err)

    def test_a_missing_or_unreadable_scene_exits_253(self):
        r = self.tcleanup("@P/scenes/nope.tnz")
        self.assertEqual(r.rc, 253)  # main() returns -3
        # (under xvfb-run the standard error comes in the output too)
        self.assertEqual([l for l in r.out_lines if not l.startswith("can't read")],
                         ["project:reference_project"])
        self.assertIn("can't read <w>/project/scenes/nope.tnz".replace("<w>", str(self.work)), r.err)
        (self.project / "scenes" / "bad.tnz").write_text("not a scene\n")
        r = self.tcleanup("@P/scenes/bad.tnz")
        self.assertEqual(r.rc, 253)
        self.assertIn("can't read", r.err)


def main(argv: list[str]) -> int:
    global ARGS
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--tcleanup", required=True, type=Path)
    parser.add_argument("--stuff", required=True, type=Path)
    parser.add_argument("--project", required=True, type=Path)
    parser.add_argument("--work", required=True, type=Path)
    parser.add_argument("--xvfb", action="store_true")
    parser.add_argument("--assertions", action="store_true",
                        help="tcleanup was built with its assertions (no NDEBUG)")
    parser.add_argument("--sanitizers", action="store_true",
                        help="tcleanup was built with the sanitizers")
    ARGS, rest = parser.parse_known_args(argv)
    program = unittest.main(argv=[sys.argv[0], *rest], exit=False, verbosity=2)
    return 0 if program.result.wasSuccessful() else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
