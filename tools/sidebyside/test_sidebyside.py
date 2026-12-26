#!/usr/bin/env python3
"""What the tool must not let through. Starts no application.

    local/cache/venv/bin/python tools/sidebyside/test_sidebyside.py
"""

import json
import sys
import tempfile
import unittest
import unittest.mock
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import build  # noqa: E402
import compare  # noqa: E402
import report  # noqa: E402
from apps import project_files  # noqa: E402
from sidebyside import quiet_enough, run_cases  # noqa: E402
from steps import CANVAS, ROOMS, Failed, Hand, parse, words  # noqa: E402

BAR = 28


class Library(unittest.TestCase):
    """hands.m keeps to the system's frameworks, or there is no library."""

    def setUp(self):
        self.folder = Path(self.enterContext(tempfile.TemporaryDirectory()))
        self.source = (HERE / "hands.m").read_text()

    def build(self, old: str = "", new: str = "") -> Path:
        self.assertTrue(not old or old in self.source)
        f = self.folder / "hands.m"
        f.write_text(self.source.replace(old, new, 1) if old else self.source)
        return build.build(self.folder / "out", f)

    def refused(self, old: str, new: str) -> None:
        with self.assertRaises(build.Refused):
            self.build(old, new)
        self.assertFalse((self.folder / "out/hands.dylib").exists())

    def test_as_it_is(self):
        self.assertTrue(self.build().is_file())

    def test_header_of_the_application(self):
        (self.folder / "app.h").write_text("int x;\n")
        self.refused("#import <stdio.h>", f'#import <stdio.h>\n#import "{self.folder}/app.h"\n')

    def test_class_by_name(self):
        self.refused("static FILE *out;", 'static FILE *out;\nClass k(void){return NSClassFromString(@"QWidget");}')

    def test_symbol_by_name(self):
        self.refused("static FILE *out;", '#import <dlfcn.h>\nstatic FILE *out;\nvoid *k(void){return dlsym(RTLD_DEFAULT,"x");}')

    def test_runtime(self):
        self.refused("static FILE *out;", "#import <objc/runtime.h>\nstatic FILE *out;\nIMP k(id x){return class_getMethodImplementation([x class],@selector(a));}")

    def test_cplusplus_symbol(self):
        self.refused("static FILE *out;", 'void q(void) __asm("__ZN7QString4nullEv");\nvoid q(void){}\nstatic FILE *out;\nvoid k(void){q();}')


    def test_menus(self):
        """Only the application's own menus are read: one left out is told, and
        so is another way to the menu bar. (That the system's is not read is
        checked without ever reading it, on a tree made up here.)"""
        self.refused("NSMakeRange(1, own.count)", "NSMakeRange(2, own.count - 1)")
        self.refused("static FILE *out;", "static FILE *out;\nid k(void){return [NSApp accessibilityAttributeValue:NSAccessibilityMenuBarAttribute];}")
        own = [{"title": "menus"}, {"title": "File"}, {"title": "Edit"}]
        self.assertTrue(build.only_own_menus({"children": own}))
        self.assertFalse(build.only_own_menus({"children": [{"title": "Apple"}, *own]}))
        self.assertFalse(build.only_own_menus({"error": "x"}))


class Comparison(unittest.TestCase):
    ENTRIES = compare.known()

    def setUp(self):
        self.folder = Path(self.enterContext(tempfile.TemporaryDirectory()))

    def side(self, name: str, pixels=(), files=None, steps=("a", "b"), **record) -> dict:
        f = self.folder / name
        (f / "files").mkdir(parents=True)
        for n, data in (files or {}).items():
            (f / "files" / n).parent.mkdir(parents=True, exist_ok=True)
            (f / "files" / n).write_bytes(data)
        records = []
        for n, s in enumerate(steps):
            im = np.full((CANVAS[3] + BAR + 20, CANVAS[2] + 100, 3), 100, np.uint8)
            for step, x, y, colour in pixels:
                if step == n:
                    im[y, x] = colour
            Image.fromarray(im).save(f / f"{n}.png")
            records.append({"n": n, "step": s, "pictures": [{"file": f"{n}.png", "main": True, "title": "t", "bar": BAR, "scale": 1}], **record})
        return {"folder": f, "records": records}

    def found(self, a: dict, b: dict) -> list[tuple]:
        return [(d["layer"], d["known"]) for d in compare.case(a, b, "x", self.ENTRIES)["differences"]]

    def test_nothing(self):
        self.assertEqual(self.found(self.side("a"), self.side("b")), [])

    def test_one_pixel_by_one(self):
        self.assertEqual(self.found(self.side("a"), self.side("b", [(1, 300, 300, 101), (0, 300, 300, 101)])), [("canvas", None)] * 2)

    def test_registered_colour_hides_nothing_else(self):
        a = self.side("a", [(1, 300, 300, (153, 166, 178))])
        b = self.side("b", [(1, 300, 300, (153, 166, 179))])
        c = self.side("c", [(1, 300, 300, (153, 166, 179)), (1, 301, 300, 101)])
        back = self.found(b, a)
        self.assertEqual(self.found(a, b), [("canvas", "table-colour")])
        self.assertEqual(self.found(a, c), [("canvas", "table-colour"), ("canvas", None)])
        self.assertEqual(back, [("canvas", None)])

    def test_changed_in_one_only(self):
        """Outside the canvas the pictures are not judged, but that a step
        changes something in one application and nothing in the other is told."""
        x = CANVAS[2] + 50
        self.assertEqual(self.found(self.side("a"), self.side("b", [(1, x, 300, 0)])), [("steps", None)])

    def test_unchanged(self):
        """A command that changes nothing to be seen fails, unless nothing is
        what it does, or the case says why."""
        steps = ("open x", "cells 0 0 1 0", "menu Edit/Copy Cells", "menu Edit/Paste Cells", "undo", "cells 0 0 1 0", "menu Edit/Cut Cells", "save")
        a = self.side("a", [(n, 300, 300, 0) for n in range(1, 6)], steps=steps)
        def kinds(side):
            return [(q["where"], q["kind"]) for q in compare.unchanged(side["folder"], side["records"])]
        self.assertEqual(kinds(a), [("02 menu Edit/Copy Cells", "nature"), ("03 menu Edit/Paste Cells", "failed"), ("04 undo", "failed"),
                                    ("05 cells 0 0 1 0", "nature"), ("07 save", "nature")])
        a["records"][3]["unchanged"] = a["records"][6]["unchanged"] = "because"   # the second one does change it
        a["records"][4]["dialogs"] = ["No more Undo"]
        self.assertEqual(kinds(a), [("02 menu Edit/Copy Cells", "nature"), ("03 menu Edit/Paste Cells", "case"), ("04 undo", "nature"),
                                    ("05 cells 0 0 1 0", "nature"), ("06 menu Edit/Cut Cells", "failed"), ("07 save", "nature")])

    def test_unchanged_but_for_a_button(self):
        """What lights up in the bars is not what the command did."""
        b = self.side("b", [(1, 300, 30, 0)], steps=("open x", "menu Edit/Paste Cells"))
        self.assertEqual([q["kind"] for q in compare.unchanged(b["folder"], b["records"])], ["failed"])
        c = self.side("c", [(1, 300, 30, 0)], steps=("open x", "tool Brush Tool"))
        self.assertEqual(compare.unchanged(c["folder"], c["records"]), [])

    def test_expected(self):
        scene = (b"<cells>\n<cell>\n 0 2 <level id='1'/>0001 1 \n</cell>\n<cell>\n 3 2 <level id='1'/>0004 0 \n</cell>\n</cells>\n<cells></cells>")
        a = self.side("a", [(1, 300, 300, 0)], files={"01/s.tnz": scene}, steps=("a", "b", "c"))
        lines = ["same 0 2", "differ 0 1", "cells 01/s.tnz 0: 1 2 - 4 4", "cells 01/s.tnz 1:"]
        self.assertEqual([k["ok"] for k in compare.expected(a, lines)], [True] * 4)
        wrong = ["same 0 1", "differ 0 2", "cells 01/s.tnz 0: 1 2 - 4", "same 0 9", "cells 02/s.tnz 0: 1"]
        self.assertEqual([k["ok"] for k in compare.expected(a, wrong)], [False] * 5)

    def test_cells_of_an_fx_column(self):
        scene = b"<cells>\n<cell>\n 0 3 \n</cell>\n<cell>\n 5 1 \n</cell>\n</cells>"
        self.assertEqual(compare.column_cells(scene, 0), "fx fx fx - - fx")

    def test_failed_and_dialogs(self):
        self.assertEqual(self.found(self.side("a", steps=("a",)), self.side("b", steps=("a",), failed="no x")), [("steps", None)])
        self.assertEqual(self.found(self.side("c", steps=("a",)), self.side("d", steps=("a",), dialogs=["q"])), [("steps", None)])
        self.assertEqual(self.found(self.side("e"), self.side("f", steps=("a",))), [("steps", None)])

    def test_the_rename_by_its_rule_only(self):
        """A dialog, a title or a saved text that differs only by the
        product's name is the rename entry; one that differs otherwise too is
        not (the main window's title says which version and is not compared)."""
        def titled(side, *titles):
            for r in side["records"]:
                r["pictures"] = [r["pictures"][0] | {"title": "scene : OpenToonz 1.8.0"},
                                 *({"file": r["pictures"][0]["file"], "main": False, "title": t, "bar": BAR, "scale": 1} for t in titles)]
            return side
        old = titled(self.side("a", steps=("a",), dialogs=["OpenToonz 1.8 - Warning: x"]), "OpenToonz Startup")
        new = titled(self.side("b", steps=("a",), dialogs=["NextToonz 1.8 - Warning: x"]), "NextToonz Startup")
        new["records"][0]["pictures"][0]["title"] = "scene : NextToonz 1.8"
        self.assertEqual(self.found(old, new), [("steps", "rename-steps")] * 2)
        other = titled(self.side("c", steps=("a",), dialogs=["NextToonz 1.8 - Warning: y"]), "NextToonz Begin")
        self.assertEqual(self.found(old, other), [("steps", None)] * 2)
        a, b, c = (self.side(n, files={"menus.txt": t}) for n, t in (("d", b"About OpenToonz\n"), ("e", b"About NextToonz\n"), ("f", b"About NextToonz!\n")))
        self.assertEqual(self.found(a, b), [("files", "rename-files")])
        self.assertEqual(self.found(a, c), [("files", None)])

    def test_crash(self):
        """A crash is a difference of its own; what the other side did from
        that step on has nothing to be compared with."""
        a = self.side("a", files={"01/s.tnz": b"1\n"}, steps=("a", "b", "c")) | {"crashed": {"n": 2, "after": "c", "log": ["signal 11"]}}
        del a["records"][2]["pictures"]
        b = self.side("b", [(2, 300, 300, 0), (3, 300, 300, 0)], files={"01/s.tnz": b"2\n", "03/s.tnz": b"3\n"}, steps=("a", "b", "c", "d"))
        found = compare.case(a, b, "x", [])["differences"]
        self.assertEqual([(d["layer"], d["where"], d["what"]) for d in found], [("steps", "02 c", "崩溃：signal 11 / 无"), ("files", "01/s.tnz", "2 行不同")])
        self.assertEqual(self.found(a, a), [])

    def test_whole_windows(self):
        x, y = CANVAS[2] + 50, 300
        box = {"id": "t", "category": "phase1", "title": "", "reason": "", "applies_to": {"layer": "window", "box": f"{x},{y},{x + 5},{y + 5}"}, "bounds": {"peak": 20}}
        a = self.side("a")
        for name, pixels, expected in (("b", [(1, x, y + BAR, 110)], ["t"]), ("c", [(1, x, y + BAR, 130)], [None]), ("d", [(1, x, y + BAR, 110), (1, x + 5, y + BAR, 110)], ["t", None])):
            found = compare.case(a, self.side(name, pixels), "x", [box], whole=True)["differences"]
            self.assertEqual([d["known"] for d in found if d["layer"] == "window"], expected)

    def test_digest(self):
        entry = {"id": "t", "category": "phase2", "title": "", "reason": "", "applies_to": {"layer": "files", "digest": ["0" * 12]}}
        a, b, c = (self.side(n, files={"s.tnz": t}) for n, t in (("a", b"1\n"), ("b", b"2\n"), ("c", b"3\n")))
        d = compare.case(a, b, "x", [entry])["differences"][0]
        self.assertIsNone(d["known"])
        entry["applies_to"]["digest"] = [d["digest"]]
        self.assertEqual([compare.case(a, s, "x", [entry])["differences"][0]["known"] for s in (b, c)], ["t", None])

    def test_the_third_version_must_agree(self):
        for category, whose, ok in (("phase2", report.OURS, True), ("phase2", report.UPSTREAM, False), ("phase2", report.ALL, False),
                                    ("upstream", report.UPSTREAM, True), ("upstream", report.OURS, False), ("phase1", "", True),
                                    ("upstream-merge", report.OURS, True), ("upstream-merge", report.UPSTREAM, False)):
            self.assertEqual(report.agrees({"category": category}, {"whose": whose}), ok)
        self.assertTrue(report.agrees({"category": "upstream"}, {"whose": report.ALL, "ours_known": True}))

    def test_any_build_of_ours_may_be_the_third(self):
        """The answer is the same whether the third version had the change
        already or not; what upstream changed it always has."""
        for category in ("phase1", "phase2", "phase3", "upstream-merge", "rename"):
            for whose in (report.OURS, report.UPSTREAM, report.ALL):
                self.assertTrue(report.agrees({"category": category}, {"whose": whose}, bare=False), (category, whose))
        for whose, ok in ((report.OURS, False), (report.UPSTREAM, True), (report.ALL, False)):
            self.assertEqual(report.agrees({"category": "upstream"}, {"whose": whose}, bare=False), ok)
        for stuff, bare in (("git:6d043a367", True), ("git:572d59ac5", True), ("git:ce257b505", False), ("git:HEAD", False), ("/a/folder", False), ("git:0000000", False)):
            self.assertEqual(report.without_ours({"stuff": stuff}), bare, stuff)

    def test_titles_without_the_build(self):
        """Two builds of ours differ in the time in the title only: nothing."""
        def side(name, title):
            s = self.side(name)
            for p in s["records"][0]["pictures"]:
                p["title"] = title
            return s
        a, b, c = (side(n, t) for n, t in (("a", "x : NextToonz 1.8 (built 1)"), ("b", "x : NextToonz 1.8 (built 2)"), ("c", "y : NextToonz 1.8 (built 2)")))
        self.assertEqual(self.found(a, b), [])
        self.assertEqual(self.found(a, c), [("steps", None)])

    def test_whose_crash(self):
        """The third version crashed at another step: still not ours. It did
        not crash, or ours did: not so."""
        def crash(n, what):
            return {"layer": "steps", "where": f"{n:02d} x", "what": what}
        d = crash(2, "崩溃：signal 11 / 无")
        self.assertEqual(report.whose(d, {"first": [d], "last": [crash(4, "崩溃：signal 11 / 无")]}), report.OURS)
        self.assertEqual(report.whose(d, {"first": [d], "last": []}), report.UPSTREAM)
        self.assertEqual(report.whose(crash(2, "崩溃：无 / signal 11"), {"first": [], "last": [crash(2, "崩溃：无 / signal 11")]}), report.OURS)
        self.assertEqual(report.whose(d, {"first": [d], "last": [crash(4, "崩溃：无 / signal 11")]}), report.UPSTREAM)

    def test_text(self):
        scene = (b'"| #    DATE: |%s"\n<level id=\'1\'/><level id=\'2\'/>\n'
                 b"<terminal>\n<fxnode>\n4\n</fxnode>\n<fxnode>\n6\n</fxnode>\n</terminal>\n<x>%s</x>\n")
        row = b"| #1   13 Dec 26   23:%02d                                   |"
        a = scene % (row % 1, b"1")
        b = (scene % (row % 59, b"1")).replace(b"id='1'/><level id='2'", b"id='2'/><level id='1'").replace(b"\n4\n", b"\n_\n").replace(b"\n6\n", b"\n4\n").replace(b"\n_\n", b"\n6\n")
        self.assertNotEqual(a, b)
        child = a.replace(b"<level id='1'/>", b"<childLevel id='1'/>"), a.replace(b"<level id='1'/><level id='2'/>", b"<level id='2'/><childLevel id='1'/>")
        self.assertEqual(*map(compare.canonical, child))
        self.assertEqual(self.found(self.side("a", files={"s.tnz": a}), self.side("b", files={"s.tnz": b})), [])
        self.assertEqual(self.found(self.side("c", files={"s.tnz": a}), self.side("d", files={"s.tnz": b.replace(b"<x>1", b"<x>2")})), [("files", None)])
        self.assertEqual(self.found(self.side("e", files={"s.tnz": a}), self.side("f", files={"s.tnz": b.replace(b"<level id='1'/>", b"<level id='3'/>")})), [("files", None)])

    def test_level(self):
        level = b"PLI|| #1   13 Dec 26   23:51                           2 |\0\1%s"
        self.assertEqual(self.found(self.side("a", files={"l.pli": level % b"a"}), self.side("b", files={"l.pli": (level % b"a").replace(b":51", b":52")})), [])
        self.assertEqual(self.found(self.side("c", files={"l.pli": level % b"a"}), self.side("d", files={"l.pli": level % b"b"})), [("files", None)])
        self.assertEqual(self.found(self.side("e", files={"l.pli": b""}), self.side("f")), [("files", None)])

    def test_registered_within_bounds_only(self):
        def png(n: int, by: int) -> bytes:
            im = np.full((100, 100, 3), 100, np.uint8)
            im.reshape(-1, 3)[:n] += by
            p = self.folder / "p.png"
            Image.fromarray(im).save(p)
            return p.read_bytes()
        k = 0
        for name, n, by, expected in (("outputs/vector_a.0001.png", 150, 50, "vector-edges-render"), ("outputs/vector_a.0001.png", 250, 50, None),
                                      ("outputs/vector_a.0001.png", 150, 100, None), ("outputs/raster_a.0001.png", 1, 1, None)):
            k += 1
            self.assertEqual(self.found(self.side(f"a{k}", files={name: png(0, 0)}), self.side(f"b{k}", files={name: png(n, by)})), [("files", expected)])

    def test_a_box_is_of_its_cases_only(self):
        """A box takes its pixels out of the cases and steps it names only: elsewhere
        they stay with the rest of the window, for the entries of that case."""
        box = {"id": "b", "category": "phase2", "title": "t", "reason": "r",
               "applies_to": {"layer": "window", "box": "0,0,50,50", "cases": ["y"], "where": ["01 *"]}}
        whole = {"id": "w", "category": "phase2", "title": "t", "reason": "r", "applies_to": {"layer": "window", "cases": ["x"]}}
        a, b = self.side("a"), self.side("b", pixels=[(0, 10, 10 + BAR, 0), (1, 10, 10 + BAR, 0)])
        found = lambda name: [(d["where"][:2], d["known"]) for d in compare.case(a, b, name, [box, whole], whole=True)["differences"] if d["layer"] == "window"]
        self.assertEqual(found("x"), [("00", "w"), ("01", "w")])
        self.assertEqual(found("y"), [("00", None), ("01", "b")])

    def test_a_box_on_the_canvas(self):
        """What is in a registered box is that entry, within its bounds; what
        differs outside it, in the same step, still has to be explained."""
        x0, y0 = compare.CANVAS[:2]
        box = {"id": "b", "category": "phase1", "title": "t", "reason": "r",
               "applies_to": {"layer": "canvas", "box": "0,0,20,20", "cases": ["x"], "where": ["00 *"]}, "bounds": {"fraction_differing": 0.003}}
        a = self.side("a")

        def found(name, *points, case="x"):
            b = self.side(name, pixels=[(0, x0 + x, y0 + BAR + y, 0) for x, y in points])
            return [(d["where"][:2], d["known"]) for d in compare.case(a, b, case, [box])["differences"] if d["layer"] == "canvas"]
        self.assertEqual(found("b", (5, 5)), [("00", "b")])
        self.assertEqual(found("c", (5, 5), (30, 5)), [("00", "b"), ("00", None)])
        self.assertEqual(found("d", (5, 5), (6, 5)), [("00", None)])  # more than its bounds
        self.assertEqual(found("e", (5, 5), case="y"), [("00", None)])

    def test_registry_is_checked(self):
        f = self.folder / "k.yaml"
        for entry in ('id: a\n    category: other\n    title: t\n    reason: r\n    applies_to:\n      layer: canvas',
                      'id: a\n    category: phase1\n    title: t\n    applies_to:\n      layer: canvas',
                      'id: a\n    category: phase1\n    title: t\n    reason: r\n    applies_to:\n      scene: x'):
            f.write_text(f"version: 1\nentries:\n  - {entry}\n")
            with self.assertRaises(ValueError):
                compare.known(f)


class Runs(unittest.TestCase):
    """A busy machine runs no case; a case that fails runs once more, and what
    failed only once is unstable, not a failure."""

    APPS = [{"label": "official", "bundle": "b", "stuff": "s"}, {"label": "ours", "bundle": "b", "stuff": "s"}]

    def setUp(self):
        self.folder = Path(self.enterContext(tempfile.TemporaryDirectory()))
        self.enterContext(unittest.mock.patch("builtins.print"))

    def machine(self, loads):
        """A clock that the waiting moves on, and the loads it sees one after the other."""
        t, slept, loads = [0.0], [], iter(loads)
        def sleep(s):
            slept.append(s)
            t[0] += s
        return dict(load=lambda: next(loads), sleep=sleep, clock=lambda: t[0]), slept

    def test_waits_for_a_quiet_machine(self):
        m, slept = self.machine([50, 40, 20, 99])
        self.assertEqual(quiet_enough(32, 600, **m), (True, 20))
        self.assertEqual(len(slept), 2)

    def test_waits_no_longer_than_its_patience(self):
        m, slept = self.machine([50] * 100)
        self.assertEqual(quiet_enough(32, 60, **m), (False, 50))
        self.assertEqual(sum(slept), 60)

    def test_a_busy_machine_skips_the_case(self):
        """Not run is neither a pass nor a difference: the run does not pass."""
        case = {"name": "c", "about": [], "scene": "s", "expected": []}
        apps = [type("App", (), a)() for a in self.APPS]
        run_cases(self.folder / "out", apps, None, [case], lambda: (False, "负载 99"))
        self.assertEqual(json.loads((self.folder / "out/run.json").read_text())["cases"][0]["skipped"], "负载 99")
        self.assertEqual(report.write(self.folder / "out"), 1)
        result = json.loads((self.folder / "out/report.json").read_text())
        self.assertEqual((result["cases"], result["skipped"]), ([], [["c", "负载 99"]]))

    def sides(self, out: Path, ours_differs: bool) -> None:
        """One case in two versions: ours has one pixel of the canvas that is not
        the official one's, or not."""
        for a in self.APPS:
            f = out / "c" / a["label"]
            (f / "files").mkdir(parents=True)
            records = []
            for n, step in enumerate(("open s", "cell 0 0")):
                im = np.full((CANVAS[3] + BAR + 20, CANVAS[2] + 100, 3), 100, np.uint8)
                if n:
                    im[300 + BAR, 300] = 200 if ours_differs and a["label"] == "ours" else 0
                Image.fromarray(im).save(f / f"{n}.png")
                records.append({"n": n, "step": step, "pictures": [{"file": f"{n}.png", "main": True, "title": "t", "bar": BAR, "scale": 1}]})
            (f / "run.json").write_text(json.dumps({"records": records, "checks": [], "stopped": None, "crashed": None, "active": 0}))
        (out / "run.json").write_text(json.dumps({"when": "w", "tool": "t", "apps": self.APPS,
                                                   "cases": [{"name": "c", "about": "", "scene": "s", "expected": []}]}))

    def outcome(self, again: bool | None) -> tuple[int, list, list]:
        """The first run differs; again: the second does too, or not."""
        out = self.folder / "out"
        self.sides(out, True)
        if again is not None:
            self.sides(out / "again", again)
        rc = report.write(out)
        c = json.loads((out / "report.json").read_text())["cases"][0]
        return rc, [d["where"] for d in report.unregistered(c["differences"], c["near"])], [w for w, _ in c["unstable"]]

    def test_failed_once_only_is_unstable(self):
        self.assertEqual(self.outcome(False), (0, [], ["第一次"]))

    def test_failed_both_times_is_a_failure(self):
        self.assertEqual(self.outcome(True), (1, ["01 cell 0 0"], []))

    def test_not_run_again_is_a_failure(self):
        self.assertEqual(self.outcome(None), (1, ["01 cell 0 0"], []))

    def test_the_same_difference_by_other_pixels(self):
        """The same place, layer and kind: the same failure, however many pixels."""
        c = {"near": [], "nowhere": [], "wrong": [], "bad_checks": [], "stopped": []}
        one = report.problems({**c, "differences": [{"layer": "canvas", "where": "03 x", "known": None, "what": "174 个像素不同"}]})
        two = report.problems({**c, "differences": [{"layer": "canvas", "where": "03 x", "known": None, "what": "180 个像素不同"}]})
        self.assertEqual(report.stability(one, two), (set(one), []))
        self.assertEqual(report.stability(one, {}), (set(), [("第一次", "画布 03 x：174 个像素不同")]))


class Cases(unittest.TestCase):
    def test_parse(self):
        for p in (HERE / "cases").glob("*.txt"):
            c = parse(p)
            self.assertTrue(c["about"] and c["scene"] and c["steps"], p.name)
            self.assertIn(Path(f"scenes/{c['scene']}.tnz"), project_files(), p.name)
            self.assertTrue(c["room"] in ROOMS and (HERE / f"rooms/{c['room']}.ini").is_file(), p.name)
            for line in c["steps"]:
                self.assertTrue(words(line))
            json.dumps(c)
            for line in c["expected"]:
                self.assertIn(line.split()[0], ("same", "differ", "cells"), p.name)
        for p in (HERE / "cases").glob("*.expected"):
            self.assertTrue(p.with_suffix(".txt").is_file(), p.name)

    def test_presses_keep_off_the_border(self):
        """No press of a case comes near the border of the window, where the
        system may resize it instead (drag_extend did, from 2026-12-22 on)."""
        class Session:
            def ask(self, what, *args):
                return {"settled": True}
        mice = ("cell", "cells", "extend", "move", "movekeys", "columns", "movecolumns", "lock", "frames", "stroke")
        for p in (HERE / "cases").glob("*.txt"):
            c = parse(p)
            hand = Hand(Session(), c, None)
            hand.find_columns = lambda: None
            for line in c["steps"]:
                if words(line)[0] in mice:
                    try:
                        hand.do(words(line), line)
                    except Failed as e:
                        self.fail(f"{p.name}: {line}: {e}")
        hand = Hand(Session(), {"room": "default"}, None)
        hand.find_columns = lambda: None
        with self.assertRaisesRegex(Failed, "border"):
            hand.do(words("extend 3 4 4 5 - 8"), "extend 3 4 4 5 - 8")

    def test_words(self):
        self.assertEqual(words("menu Cells/Reframe/Reframe on 2's")[0], "menu")
        self.assertEqual(words('type "a b"'), ["type", "a b"])

    def test_registry_names_cases(self):
        """An entry for a case that is no longer there would never be missed."""
        names = {p.stem for p in (HERE / "cases").glob("*.txt")}
        for e in compare.known():
            cases = e["applies_to"].get("cases", [])
            self.assertLessEqual({cases} if isinstance(cases, str) else set(cases), names, e["id"])


if __name__ == "__main__":
    unittest.main()
