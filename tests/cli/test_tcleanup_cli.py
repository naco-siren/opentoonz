#!/usr/bin/env python3
"""tcleanup's command line (step 11.2 of doc/nexttoonz_core_noqt.md).

Step 11.2a: characterization tests, written against tcleanup as it was, so
that step 11.2c (tcleanup as a shell over the engine API) keeps its exit
codes, the lines it prints and the files it writes; 11.2c changed them
where the decisions of 2026-11-30 said (below). What those
files hold is compared old against new, byte for byte, by the A/B tool of
the same step; here the tests look at which files are written, the lines
and the exit codes.

Each test cleans up a scratch copy of the reference project, with a
scratch copy of the stuff directory, and a timeout (see setUpClass for how
tcleanup finds that copy of stuff).

    test_tcleanup_cli.py --tcleanup <path> --stuff <stuff dir>
        --project <reference project> --work <scratch dir> [--xvfb]
        [--assertions] [--sanitizers] [unittest arguments]

Fixed in step 11.2c (the tests say so where they do):
- known issue 66: the path of the default cleanup palette ended in a
  space, so tcleanup never found it ("... is not found!");
- known issue 34: without a stuff folder tcleanup aborted; it says why
  and exits with 1, and on macOS it finds its bundle's SystemVar.ini
  from any folder (known issue 64);
- a scene, or a cleanup settings file, outside a project dereferenced a
  null project and crashed; it says "Couldn't find the project" (-2).
Fixed since: known issue 67, -overwriteNoPaint on a level cleaned before
made its nopaint folder from the coded path ("+drawings/nopaint"), failed,
and returned 0 having done nothing; it cleans into the copy without paint,
and a folder it cannot make is an error.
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

# what tcleanup printed before step 11.2c (known issue 66)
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
        # SystemVar.ini, on Linux in ~/.config/NextToonz (the tests give it a
        # home of its own), on macOS in NextToonz.app/Contents/Resources
        # relative to the current folder (known issue 64; the tests run it
        # from a folder with one). Both point at the copy of stuff.
        folders = {"TOONZROOT": "", "OPENTOONZROOT": "", "TOONZCACHEROOT": "/cache",
                   "TOONZCONFIG": "/config", "TOONZFXPRESETS": "/fxs", "TOONZLIBRARY": "/library",
                   "TOONZPROFILES": "/profiles", "OpenToonzPROFILES": "/profiles",
                   "TOONZPROJECTS": "/projects", "TOONZSTUDIOPALETTE": "/studiopalette"}
        text = "[General]\n" + "".join(f'{k}="{stuff}{v}"\n' for k, v in folders.items())
        cls.home = cls.root / "home"
        cls.with_ini = cls.root / "run"
        for ini in (cls.home / ".config" / "NextToonz" / "SystemVar.ini",
                    cls.with_ini / "NextToonz.app" / "Contents" / "Resources" / "SystemVar.ini"):
            ini.parent.mkdir(parents=True)
            ini.write_text(text)

    def setUp(self):
        self.work = self.root / "cases" / self._testMethodName
        if self.work.exists():
            shutil.rmtree(self.work)
        self.work.mkdir(parents=True)
        self.project = self.work / "project"
        shutil.copytree(ARGS.project, self.project, symlinks=True)

    def tcleanup(self, *args: str, home: Path | None = None, cwd: Path | None = None,
                 program: Path | None = None) -> Run:
        cmd = [str(program or ARGS.tcleanup.resolve()),
               *[a.replace("@P", str(self.project)).replace("@W", str(self.work)) for a in args]]
        env = dict(os.environ, QT_MAC_DISABLE_FOREGROUND_APPLICATION_TRANSFORM="1")
        if LINUX:
            env["HOME"] = str(home or self.home)
            env.setdefault("QT_QPA_PLATFORM", "offscreen")
        if ARGS.xvfb:
            env["QT_QPA_PLATFORM"] = "xcb"
            env["LIBGL_ALWAYS_SOFTWARE"] = "1"
            cmd = ["xvfb-run", "-a", "-s", "-screen 0 1280x1024x24 -noreset", *cmd]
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
        for f in frames:
            lines.append(f"  {f}")
            if skipped:
                lines.append("  skipped")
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

    def test_known_issue_66_the_default_cleanup_palette_is_found(self):
        palette = self.root / "stuff" / "studiopalette" / "Global Palettes" / "Default Palettes" / "Cleanup_Palette.tpl"
        self.assertTrue(palette.is_file())
        r = self.tcleanup("@P/scenes/raster_png_basic.tnz")
        self.assertEqual(r.rc, 0, r.err)
        self.assertNotIn(NOT_FOUND, r.out_lines)
        self.assertFalse([l for l in r.out_lines if "CleanupDefaultPalette" in l])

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

    def test_known_issue_67_overwrite_no_paint_cleans_into_the_copy_only(self):
        self.assertEqual(self.tcleanup("@P/scenes/raster_png_basic.tnz").rc, 0)
        level = (self.project / "drawings" / "bg_gradient.tlv").read_bytes()
        copy = self.project / "drawings" / "nopaint" / "bg_gradient_np.tlv"
        copy.unlink()
        r = self.tcleanup("@P/scenes/raster_png_basic.tnz", "-overwriteNoPaint")
        self.assertEqual(r.rc, 0, r.err)
        lines = ["project:reference_project", "targetPath = +drawings/nopaint/bg_gradient_np.tlv",
                 "cleanupping bg_gradient path=<w>/project/drawings/nopaint/bg_gradient_np.tlv"]
        lines += [f"  {f:04d}" for f in range(1, 9)] + ["updating scene raster_png_basic"]
        self.assertEqual(r.out_lines, lines)
        self.assertTrue(copy.is_file())
        self.assertEqual((self.project / "drawings" / "bg_gradient.tlv").read_bytes(), level)
        # the scene keeps the level's own path
        text = (self.project / "scenes" / "raster_png_basic.tnz").read_text()
        self.assertIn('"+drawings/bg_gradient.tlv"', text)
        self.assertNotIn("nopaint", text)

    def test_known_issue_67_a_nopaint_folder_it_cannot_make_is_an_error(self):
        self.assertEqual(self.tcleanup("@P/scenes/raster_png_basic.tnz").rc, 0)
        shutil.rmtree(self.project / "drawings" / "nopaint")
        (self.project / "drawings" / "nopaint").write_text("a file in the way")
        r = self.tcleanup("@P/scenes/raster_png_basic.tnz", "-overwriteNoPaint")
        self.assertEqual(r.rc, 255, r.err)  # main() returns -1
        self.assertIn("Can't make directory", r.err)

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
        self.assertEqual(r.out_lines[:8], [
            "project:reference_project",
            "tifImagePath : <w>/project/scenes/sheet.tif",
            "tif single image found",
            "expose done. frameLength : 1",
            "targetPath = +drawings/sheet.tlv",
            "cleanupping sheet path=<w>/project/drawings/sheet.tlv",
            "  <noframe>",
            "Cleanup from Setting file completed"])
        self.assertIn("sheet.tlv", self.files("drawings"))
        self.assertEqual(sorted(p.name for p in (self.project / "scenes").iterdir()), scenes)

    # --- as it is, and wrong ---------------------------------------------------------

    def test_a_settings_file_outside_the_scenes_folder_is_in_no_project(self):
        # it crashed (a null project) before step 11.2c
        self.make_settings("scans")
        r = self.tcleanup("@P/scans/sheet.cln")
        self.assertEqual(r.rc, 254, r.err)  # main() returns -2
        self.assertIn("Couldn't find the project", r.err)
        self.assertNotIn("project:reference_project", r.out_lines)
        self.assertNotIn("sheet.tlv", self.files("drawings"))

    def test_a_scene_outside_any_project(self):
        # it crashed (a null project) before step 11.2c
        loose = self.work / "loose"
        loose.mkdir()
        shutil.copy(self.project / "scenes" / "raster_png_basic.tnz", loose / "x.tnz")
        r = self.tcleanup("@W/loose/x.tnz")
        self.assertEqual(r.rc, 254, r.err)
        self.assertIn("Couldn't find the project", r.err)
        self.assertNotIn("updating scene x", r.out_lines)

    def test_known_issue_34_a_missing_stuff_folder_exits_1(self):
        # it aborted before step 11.2c; a SystemVar.ini (in HOME on Linux,
        # under the current folder on macOS) naming a folder that is not
        # there
        here = self.work / "nostuff"
        ini_text = '[General]\nTOONZROOT="' + str(self.work / "nope") + '"\n'
        for ini in (here / "home" / ".config" / "NextToonz" / "SystemVar.ini",
                    here / "NextToonz.app" / "Contents" / "Resources" / "SystemVar.ini"):
            ini.parent.mkdir(parents=True)
            ini.write_text(ini_text)
        r = self.tcleanup("@P/scenes/raster_png_basic.tnz", home=here / "home", cwd=here)
        self.assertEqual(r.rc, 1, r.err)
        self.assertEqual(r.out_lines[:1], ['Directory "<w>/nope" not found or not readable'])

    @unittest.skipIf(LINUX, "macOS: the bundle's SystemVar.ini (known issue 64)")
    def test_known_issue_64_the_bundle_settings_are_found_from_any_folder(self):
        # without a SystemVar.ini under the current folder it aborted
        # ('Undefined: ""'); now it reads the one of its bundle. The bundle of
        # the build names the stuff folder in use on this machine, and
        # tcleanup writes its log there: so this runs a copy of the program in
        # a bundle of its own (the libraries are found beside it), whose
        # SystemVar.ini names the copy of stuff.
        here = ARGS.tcleanup.resolve().parent
        contents = self.work / "Own.app" / "Contents"
        macos = contents / "MacOS"
        macos.mkdir(parents=True)
        for p in here.iterdir():
            if p.suffix in (".dylib", ".so"):
                (macos / p.name).symlink_to(p)
        for name in ("Frameworks", "PlugIns"):
            if (here.parent / name).is_dir():
                (contents / name).symlink_to(here.parent / name)
        shutil.copy2(ARGS.tcleanup.resolve(), macos / "tcleanup")
        (contents / "Resources").mkdir()
        shutil.copy(self.with_ini / "NextToonz.app" / "Contents" / "Resources" / "SystemVar.ini",
                    contents / "Resources")
        log = self.root / "stuff" / "toonzfarm" / "tcleanup.log"
        before = log.read_text(errors="replace") if log.exists() else ""
        r = self.tcleanup("@P/scenes/raster_png_basic.tnz", cwd=self.work, program=macos / "tcleanup")
        self.assertEqual(r.rc, 0, r.err)
        self.assertNotIn('Undefined: ""', r.out_lines)
        self.assertNotEqual(log.read_text(errors="replace"), before)  # that stuff folder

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
