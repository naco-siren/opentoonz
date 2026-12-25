#!/usr/bin/env python3
"""Tests of import_settings.py on made-up folders only: never on the real
stuff folders (the defaults are not used here).

    tools/rename/test_import_settings.py
"""

import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

SCRIPT = Path(__file__).resolve().parent / "import_settings.py"


def listing(top: Path) -> dict[str, tuple[bytes, int]]:
    return {str(p.relative_to(top)): (p.read_bytes() if p.is_file() and not p.is_symlink() else b"", p.lstat().st_mtime_ns)
            for p in sorted(top.rglob("*"))}


class ImportSettings(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="nt-import-")
        root = Path(self.tmp.name)
        self.old, self.new = root / "OpenToonz_stuff", root / "NextToonz_stuff"
        files = {"profiles/layouts/settings.me/preferences.ini": "[General]\nlanguage=x\n",
                 "profiles/layouts/rooms/Default/room1.ini": "room",
                 "profiles/layouts/shortcuts/defopentoonz.ini": "old shortcuts",
                 "library/palettes/p.tpl": "palette",
                 "fxs/presets/a.fx": "fx",
                 "studiopalette/Global Palettes/g.tpl": "studio",
                 "projects/mine/scenes/a.tnz": "a project",
                 "config/qss/x.qss": "not a setting",
                 "profiles/toonz.log": "log",
                 "library/.DS_Store": "finder"}
        for rel, text in files.items():
            (self.old / rel).parent.mkdir(parents=True, exist_ok=True)
            (self.old / rel).write_text(text)
        os.utime(self.old / "library/palettes/p.tpl", ns=(1_000_000_000_000_000_000, 1_000_000_000_000_000_000))
        (self.old / "library/link.tpl").symlink_to(self.old / "library/palettes/p.tpl")
        (self.new / "profiles/layouts/shortcuts").mkdir(parents=True)
        (self.new / "profiles/layouts/shortcuts/defopentoonz.ini").write_text("new shortcuts")

    def tearDown(self):
        self.tmp.cleanup()

    def run_it(self, *args):
        return subprocess.run([sys.executable, str(SCRIPT), "--from", str(self.old), "--to", str(self.new), *args],
                              capture_output=True, text=True)

    def test_a_dry_run_writes_nothing(self):
        before_old, before_new = listing(self.old), listing(self.new)
        r = self.run_it()
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("would copy: library/palettes/p.tpl", r.stdout)
        self.assertIn("nothing written", r.stdout)
        self.assertEqual(listing(self.old), before_old)
        self.assertEqual(listing(self.new), before_new)

    def test_apply_copies_the_settings_only_and_never_overwrites(self):
        before_old = listing(self.old)
        r = self.run_it("--apply")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(listing(self.old), before_old)  # the source is only read
        self.assertEqual((self.new / "profiles/layouts/settings.me/preferences.ini").read_text(), "[General]\nlanguage=x\n")
        self.assertEqual((self.new / "studiopalette/Global Palettes/g.tpl").read_text(), "studio")
        self.assertEqual((self.new / "library/palettes/p.tpl").stat().st_mtime_ns, 1_000_000_000_000_000_000)
        # the one already there is kept and listed
        self.assertEqual((self.new / "profiles/layouts/shortcuts/defopentoonz.ini").read_text(), "new shortcuts")
        self.assertIn("already there, not copied: profiles/layouts/shortcuts/defopentoonz.ini", r.stdout)
        # not settings, or skipped
        for rel in ("projects", "config", "profiles/toonz.log", "library/.DS_Store", "library/link.tpl"):
            self.assertFalse((self.new / rel).exists() or (self.new / rel).is_symlink(), rel)
        self.assertIn("skipped: library/link.tpl", r.stdout)
        # a second time copies nothing
        again = self.run_it("--apply")
        self.assertIn("0 copied", again.stdout)

    def test_refuses_overlapping_folders_and_a_missing_target(self):
        r = subprocess.run([sys.executable, str(SCRIPT), "--from", str(self.old), "--to", str(self.old / "profiles"), "--apply"],
                           capture_output=True, text=True)
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("overlap", r.stderr)
        r = subprocess.run([sys.executable, str(SCRIPT), "--from", str(self.old), "--to", str(self.new.parent / "none"), "--apply"],
                           capture_output=True, text=True)
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("start NextToonz once first", r.stderr)


if __name__ == "__main__":
    unittest.main()
