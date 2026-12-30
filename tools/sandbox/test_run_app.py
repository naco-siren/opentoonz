#!/usr/bin/env python3
"""What run_app.py and tools/appkit/run.sh refuse to use as a stuff folder: the
settings somebody uses. Nothing is started; HOME is a made-up one, and the real
folders of /Applications are only named."""

import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]


class RealSettings(unittest.TestCase):
    def setUp(self):
        t = tempfile.TemporaryDirectory()
        self.addCleanup(t.cleanup)
        self.dir = Path(t.name).resolve()
        self.home = self.dir / "home"
        self.real = self.home / "Library/Application Support/NextToonz"
        (self.real / "profiles").mkdir(parents=True)
        (self.real / "profiles/preferences.ini").write_text("mine")
        self.before = self.everything(self.home)

    def everything(self, folder: Path) -> list:
        return [(str(p), p.lstat().st_mtime_ns, p.read_bytes() if p.is_file() else b"") for p in sorted(folder.rglob("*"))]

    def run_with(self, *command, **more) -> subprocess.CompletedProcess:
        env = {k: v for k, v in os.environ.items() if k != "NEXTTOONZ_LOCAL"}
        return subprocess.run([str(c) for c in command], env={**env, "HOME": str(self.home), **more}, capture_output=True, text=True)

    def check(self, folder) -> subprocess.CompletedProcess:
        return self.run_with(sys.executable, REPO / "tools/sandbox/run_app.py", "--check", folder)

    def assertRefused(self, folder):
        r = self.check(folder)
        self.assertEqual(r.returncode, 1, f"{folder}: {r.stderr}")
        self.assertIn("refused", r.stderr)

    def test_by_name(self):
        for n in ("NextToonz", "OpenToonz"):
            for f in (f"/Applications/{n}/{n}_stuff", f"/Applications/{n}", f"/applications/{n.upper()}/{n}_stuff/profiles",
                      self.home / f"Library/Caches/{n}/x", self.home / f"Documents/{n}/projects"):
                self.assertRefused(f)
        for f in ("/", "/Applications", self.home, self.home / "Library/Preferences", self.home / "Library/Something"):
            self.assertRefused(f)

    def test_by_a_link(self):
        (self.dir / "link").symlink_to(self.real)
        self.assertRefused(self.dir / "link")
        self.assertRefused(self.dir / "link/profiles")
        mine = self.dir / "mine"
        (mine / "a").mkdir(parents=True)
        self.assertEqual(self.check(mine).returncode, 0)
        (mine / "a/profiles").symlink_to(self.real / "profiles")
        self.assertRefused(mine)

    def test_a_folder_of_its_own(self):
        for f in (self.dir / "local/runs/native/stuff", "/private/tmp/nt_not_there/stuff", REPO / "stuff"):
            self.assertEqual(self.check(f).returncode, 0, f)

    def test_a_home_that_stays(self):
        """--home, where a program keeps what it looks for at its next start:
        refused like a stuff folder, and before anything is made in it."""
        (self.dir / "link").symlink_to(self.real)
        inside = self.dir / "inside_home"
        (inside / "Library").mkdir(parents=True)
        (inside / "Library/Application Support").symlink_to(self.real.parent)
        for home in (self.home / "Library", self.real, self.real / "recovery", self.dir / "link", inside,
                     Path("/Applications/OpenToonz/OpenToonz_stuff")):
            r = self.run_with(sys.executable, REPO / "tools/sandbox/run_app.py", "--guard-only", "--home", home, "--",
                              "/usr/bin/true")
            self.assertEqual(r.returncode, 1, f"{home}: {r.stderr}")
            self.assertIn("refused", r.stderr)
        self.assertEqual(self.everything(self.home), self.before)

        mine = self.dir / "mine/home"
        recovery = "Library/Application Support/NextToonz/recovery"
        for command in (["/bin/sh", "-c", f'mkdir -p "$CFFIXED_USER_HOME/{recovery}/1_0"'],
                        ["/bin/sh", "-c", f'test -d "$CFFIXED_USER_HOME/{recovery}/1_0"']):
            r = self.run_with(sys.executable, REPO / "tools/sandbox/run_app.py", "--guard-only", "--home", mine, "--", *command)
            self.assertEqual(r.returncode, 0, r.stderr)
        self.assertTrue((mine / recovery / "1_0").is_dir())
        self.assertEqual(self.everything(self.home), self.before)

    def shell(self, local: Path) -> str:
        """tools/appkit/run.sh --fresh, which has to end before it does anything"""
        r = self.run_with("/bin/bash", REPO / "tools/appkit/run.sh", "--fresh", NEXTTOONZ_LOCAL=str(local))
        self.assertEqual(r.returncode, 1, r.stdout + r.stderr)
        self.assertEqual(r.stdout, "")
        self.assertEqual(self.everything(self.home), self.before)
        return r.stderr

    def test_the_shells_script(self):
        self.assertIn("refused", self.shell(self.real))
        for name in ("stuff", "reference_project", "home"):
            native = self.dir / name / "runs/native"
            native.mkdir(parents=True)
            (native / name).symlink_to(self.real)
            self.assertIn("链接", self.shell(self.dir / name))
            self.assertTrue((native / name).is_symlink())
        native = self.dir / "inside/runs/native"
        (native / "stuff").mkdir(parents=True)
        (native / "stuff/profiles").symlink_to(self.real / "profiles")
        self.assertIn("refused", self.shell(self.dir / "inside"))
        self.assertEqual([p.name for p in native.iterdir()], ["stuff"])


if __name__ == "__main__":
    unittest.main()
