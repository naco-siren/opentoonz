"""The steps of a case, done in one application.

Everything is found by what can be seen from outside: menus, buttons and
dialogs by their titles in the accessibility tree; cells and canvas, which are
not in it, by their place in the room all sides are given (room.ini).
"""

from __future__ import annotations

import re
import shlex
import time
from pathlib import Path

from apps import Session, Stopped

# Content of the main window, in points, and where the things of room.ini are
# in it. All sides agree on these; the title bars are of different heights.
PLACE = (60, 60, 1920, 1009)
CANVAS = (52, 62, 1390, 942)
CELL_0, CELL_SIZE = (1533, 196), (74, 15)     # the middle of the first one

MODIFIERS = {"shift": 1 << 17, "ctrl": 1 << 18, "alt": 1 << 19, "cmd": 1 << 20}
KEY_CODES = {"c": 8, "v": 9, "x": 7, "z": 6, "y": 16, "a": 0, "s": 1, "b": 11, ".": 47, ",": 43, "/": 44,
             "delete": 51, "left": 123, "right": 124, "down": 125, "up": 126}
SPECIAL = {"delete": "\x7f", "left": "", "right": "", "down": "", "up": ""}
DIALOG = re.compile(r" - (Question|Critical|Warning|Information)$")


class Failed(Exception):
    """A step could not be done as written."""


def walk(element: dict):
    yield element
    for child in element.get("children", []):
        yield from walk(child)


def parse(path: Path) -> dict:
    """scene <name>, answer <button> to <text in the dialog>, then steps."""
    case = {"name": path.stem, "about": [], "scene": None, "answers": [(" belongs to ", "Change Project")], "steps": []}
    for line in path.read_text().splitlines():
        line = line.strip()
        if line.startswith("#"):
            if not case["steps"]:
                case["about"].append(line[1:].strip())
        elif line.startswith("scene "):
            case["scene"] = line.split()[1]
        elif line.startswith("answer "):
            button, text = line[7:].split(" to ", 1)
            case["answers"].append((text, button))
        elif line:
            case["steps"].append(line)
    return case


class Hand:
    def __init__(self, session: Session, case: dict):
        self.s, self.case = session, case
        self.main = None
        self.records: list[dict] = []

    # ---- looking

    def windows(self) -> list[dict]:
        found = self.s.ask("windows")["windows"]
        if found:
            self.main = max(found, key=lambda w: w["size"][0] * w["size"][1])["id"]
        return found

    def settle(self, seconds: float = 30, quiet: float = 0.6) -> bool:
        return self.s.ask("settle", seconds, quiet)["settled"]

    def dialogs(self) -> list[dict]:
        """Dialogs, with their text and buttons."""
        found = []
        for w in self.windows():
            if w["id"] != self.main and (w["modal"] or DIALOG.search(w["title"])):
                for _ in range(20):  # (the first look at a window can come before its elements)
                    inside = list(walk(self.s.ask("tree", w["id"])))
                    if any(e["role"] == "AXButton" and e.get("title") for e in inside):
                        break
                    time.sleep(0.2)
                found.append({"title": w["title"], "id": w["id"],
                              "text": " ".join(e["value"] for e in inside if e["role"] == "AXStaticText" and e.get("value") not in (None, w["title"])),
                              "buttons": {e["title"]: e["n"] for e in inside if e["role"] == "AXButton" and e.get("title")}})
        return found

    def answer(self, record: dict) -> None:
        """Answers the dialogs the case expects. Any other is written down and
        ends the case here: nothing can be trusted behind an open dialog."""
        for _ in range(10):
            open_now = self.dialogs()
            if not open_now:
                return
            d = open_now[-1]
            button = next((b for text, b in self.case["answers"] if text in d["text"]), None)
            record.setdefault("dialogs", []).append(f"{d['title']}: {d['text']} [{' | '.join(d['buttons'])}] -> {button or 'not expected'}")
            if button is None or button not in d["buttons"]:
                raise Failed(f"a dialog that is not expected: {d['text']}")
            self.s.ask("tree", d["id"])
            self.s.ask("press", d["buttons"][button])
            time.sleep(0.3)
            self.settle()
        raise Failed("dialogs without end")

    def look(self, record: dict) -> None:
        """A picture of every window. One can close between being listed and
        being photographed (a progress bar): then everything once more."""
        for _ in range(5):
            record["pictures"], k, gone = [], 0, None
            for w in self.windows():
                kind = "main" if w["id"] == self.main else f"w{(k := k + 1)}"
                name = f"{record['n']:02d}_{kind}.png"
                try:
                    self.s.ask("picture", w["id"], self.s.results / name)
                except Stopped as e:
                    if "no picture" not in str(e):
                        raise
                    gone = w
                    break
                record["pictures"].append({"file": name, "main": kind == "main", "title": w["title"], "bar": w["bar"], "scale": w["scale"]})
            if gone is None:
                return
            self.settle()
        raise Stopped(f"no picture of the window {gone}")

    # ---- doing

    def open(self) -> None:
        record = {"n": 0, "step": f"open {self.case['scene']}"}
        self.records.append(record)
        # It asks whether to go to the scene's project, and then has the
        # scene's name in the title.
        end = time.time() + 90
        while not self.dialogs():
            if time.time() > end:
                raise Stopped("it does not ask about the project")
            time.sleep(0.2)
        # Behind the question: later the viewer has fitted the scene to the
        # size it had, and the versions differ in what becomes of that;
        # earlier the application still takes the whole screen.
        self.s.ask("place", self.main, *PLACE)
        self.settle(60, 1.0)
        while not any(w["id"] == self.main and self.case["scene"] in w["title"] for w in self.windows()):
            if time.time() > end:
                raise Stopped("the scene does not open")
            self.answer(record)
            time.sleep(0.2)
        record["settled"] = self.settle(30, 1.0)
        self.look(record)

    def menu(self, path: str) -> None:
        bar = self.s.ask("tree", 0)
        level = [bar]
        for title in path.split("/"):
            items = [i for e in level for i in self.items(e)]
            item = next((i for i in items if i.get("title") == title), None)
            if item is None:
                raise Failed(f"no {title} in the menu ({', '.join(i['title'] for i in items if i.get('title'))})")
            level = [item]
        if item.get("disabled"):
            raise Failed(f"{path} is disabled")
        self.s.ask("press", item["n"])

    @staticmethod
    def items(element: dict) -> list[dict]:
        """The items below one, whether or not a menu is between them."""
        found = []
        for c in element.get("children", []):
            found += c.get("children", []) if c["role"] == "AXMenu" else [c]
        return found

    def click(self, title: str) -> None:
        """On the middle of the button of that title. (Pressing it by the
        accessibility tree only lights up a button that can be checked.)"""
        e = next((e for e in walk(self.s.ask("tree", self.main)) if title in (e.get("title"), e.get("label")) and "box" in e), None)
        if e is None:
            raise Failed(f"no {title} in the window")
        x, y, w, h = e["box"]
        self.s.ask("mouse", self.main, x + w / 2, y + h / 2)

    @staticmethod
    def cell(row: str, col: str) -> tuple[float, float]:
        return CELL_0[0] + CELL_SIZE[0] * int(col), CELL_0[1] + CELL_SIZE[1] * int(row)

    def do(self, words: list[str], line: str) -> None:
        what = words[0]
        if what == "menu":
            self.menu(line[5:])
        elif what == "tool" or what == "button":
            self.click(line.split(" ", 1)[1])
        elif what == "cell":       # cell <row> <col>
            self.s.ask("mouse", self.main, *self.cell(*words[1:3]))
        elif what == "cells":      # cells <row> <col> <row> <col>: drag from the first to the last
            self.s.ask("mouse", self.main, *self.cell(*words[1:3]), *self.cell(*words[3:5]))
        elif what == "stroke":     # stroke x y x y ...: on the canvas
            points = [float(w) for w in words[1:]]
            self.s.ask("mouse", self.main, *[v + CANVAS[i % 2] for i, v in enumerate(points)])
        elif what == "key":        # key cmd+z
            *mods, key = words[1].split("+")
            if mods and "cmd" not in mods:
                # The menus then go by what the owner's input method makes of the key.
                raise Failed(f"{words[1]}: Shift, Option or Control need Command as well")
            self.s.ask("key", self.main, SPECIAL.get(key, key), KEY_CODES[key], sum(MODIFIERS[m] for m in mods))
        elif what == "files":      # files <folder> <how many>: wait until the project has so many there
            folder = self.s.app.home / "project/reference_project" / words[1]
            end = time.time() + 120
            while len(list(folder.glob("*.png"))) < int(words[2]):
                if time.time() > end:
                    raise Failed(f"only {len(list(folder.glob('*.png')))} files in {words[1]}")
                time.sleep(0.3)
        else:
            raise Failed(f"unknown step {what}")

    def run(self) -> None:
        self.open()
        for n, line in enumerate(self.case["steps"], 1):
            record = {"n": n, "step": line}
            self.records.append(record)
            try:
                self.do(shlex.split(line), line)
                time.sleep(0.2)  # (the events are only on their way)
                record["settled"] = self.settle()
                self.answer(record)
            except Failed as e:
                record["failed"] = str(e)
            self.look(record)
            if "failed" in record:
                return
