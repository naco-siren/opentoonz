"""The steps of a case, done in one application.

Everything is found by what can be seen from outside: menus, buttons and
dialogs by their titles in the accessibility tree; cells and canvas, which are
not in it, by their place in the room all sides are given (rooms/*.ini).
"""

from __future__ import annotations

import re
import shlex
import time
from pathlib import Path

from PIL import Image

from apps import Session, Stopped

# Content of the main window, in points, and where the things of rooms/*.ini
# are in it. All sides agree on these; the title bars are of different heights.
PLACE = (60, 60, 1920, 1009)
# How near its border a press may come.
EDGE = 8
ROOMS = {
    # canvas: its corners. cell: the middle of the first one, and from one to the next column and row.
    # tab: the handle of a selection, from the middle of its last cell. (The one above it shows only
    # while the application itself sees the Control key go down, which it does not from here.)
    # grip: the bar cells are dragged by, from the middle of a cell. head: the name of the first column,
    # thumb: its thumbnail, lock: its padlock. keyicon: a keyframe's key, from the middle of its cell.
    "default": {"canvas": (52, 62, 1390, 942), "cell": (1533, 196), "col": (74, 0), "row": (0, 15), "pick": (-10, 0),
                "tab": (16, 11), "grip": (-34, 0), "head": (1520, 78), "thumb": (1533, 140), "lock": (1561, 93),
                "keyicon": (31, -3),
                # work: where a command shows what it did, canvas and panels. Not the bars above and below them:
                # buttons light up there also for a command that does nothing.
                "work": ((52, 62, 1390, 942), (1400, 62, 1920, 1009))},
}
ROOMS["strip"] = {**ROOMS["default"], "canvas": (52, 62, 1270, 942), "work": ((52, 62, 1270, 942), (1270, 62, 1920, 1009)), "frame": (1327, 88, 74)}  # (71 from one to the next in the release, 77 in ours: upstream)
ROOMS["horizontal"] = {**ROOMS["default"], "canvas": (52, 62, 1890, 664), "work": ((52, 62, 1890, 664), (52, 664, 1920, 1009)), "cell": (356, 929), "col": (0, -24), "row": (50, 0),
                       "pick": (-8, 5), "grip": (0, -9), "head": (240, 928), "thumb": (139, 929),
                       # The columns go upwards from the camera's row, and that moves with their number; the release
                       # has one row less (upstream b661104a4). So it is looked for: the colours of its name.
                       "camera": (320, 941, ((48, 109, 166), (52, 117, 178)))}
ROOMS["cast"] = {**ROOMS["default"], "canvas": (52, 62, 1390, 575), "work": ((52, 62, 1390, 575), (38, 646, 1920, 1009), (1400, 62, 1920, 1009))}
CANVAS = ROOMS["default"]["canvas"]

MODIFIERS = {"shift": 1 << 17, "ctrl": 1 << 18, "alt": 1 << 19, "cmd": 1 << 20}
KEY_CODES = {"c": 8, "v": 9, "x": 7, "z": 6, "y": 16, "a": 0, "s": 1, "b": 11, ".": 47, ",": 43, "/": 44,
             "delete": 51, "left": 123, "right": 124, "down": 125, "up": 126}
DIGITS = (29, 18, 19, 20, 21, 23, 22, 26, 28, 25)
SPECIAL = {"delete": "\x7f", "left": "", "right": "", "down": "", "up": ""}
DIALOG = re.compile(r" - (Question|Critical|Warning|Information)$")


class Failed(Exception):
    """A step could not be done as written."""


def walk(element: dict):
    yield element
    for child in element.get("children", []):
        yield from walk(child)


def words(line: str) -> list[str]:
    return line.split() if line.startswith(("menu ", "tool ", "button ", "in ")) else shlex.split(line)  # ("Reframe on 2's")


def parse(path: Path) -> dict:
    """scene <name>, answer <button> to <text in the dialog>, then steps.
    unchanged <why>: the step after it is not to change the picture. What to
    expect of ours, whatever the others do, is in <name>.expected."""
    case = {"name": path.stem, "about": [], "scene": None, "answers": [(" belongs to ", "Change Project")], "steps": [],
            "room": "default", "preferences": {}, "unchanged": {}, "expected": [], "recent": None}
    beside = path.with_suffix(".expected")
    if beside.is_file():
        case["expected"] = [l.strip() for l in beside.read_text().splitlines() if l.strip() and not l.startswith("#")]
    for line in path.read_text().splitlines():
        line = line.strip()
        if line.startswith("#"):
            if not case["steps"]:
                case["about"].append(line[1:].strip())
        elif line.startswith("scene "):
            case["scene"] = line.split()[1]
        elif line.startswith("room "):
            case["room"] = line.split()[1]
        elif line.startswith("recent "):  # recent <scene>: the one recent scene, in scenes/ of the project
            case["recent"] = line.split()[1]
        elif line.startswith("pref "):
            _, name, value = line.split(" ", 2)
            case["preferences"][name] = value
        elif line.startswith("language "):  # (as QSettings writes it)
            case["preferences"]["CurrentLanguageName"] = '"' + "".join(f"\\x{ord(c):x}" if ord(c) > 127 else c for c in line.split()[1]) + '"'
        elif line.startswith("answer "):
            button, text = line[7:].split(" to ", 1)
            case["answers"].append((text, button))
        elif line.startswith("unchanged "):
            case["unchanged"][str(len(case["steps"]) + 1)] = line[10:]
        elif line:
            case["steps"].append(line)
    return case


class Hand:
    def __init__(self, session: Session, case: dict, keep):
        self.s, self.case = session, case
        self.main, self.keep, self.coming, self.typing = None, keep, "", False
        self.room = ROOMS[case["room"]]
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
            if d["title"] and (self.coming + " ").startswith(f"in {d['title']} "):
                return  # (the next step deals with it)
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
                    if self.typing and kind != "main":
                        self.without_chance(w["id"], self.s.results / name)
                except Stopped as e:
                    if "no picture" not in str(e):
                        raise
                    gone = w
                    break
                record["pictures"].append({"file": name, "main": kind == "main", "title": w["title"], "bar": w["bar"], "scale": w["scale"],
                                           "canvas": self.room["canvas"]})
            if gone is None:
                return
            self.settle()
        raise Stopped(f"no picture of the window {gone}")

    def without_chance(self, window: int, picture: Path) -> None:
        """The caret of a text field is there or not, by when one looks. Of
        its two pictures all sides keep the same one."""
        for _ in range(7):
            time.sleep(0.2)
            again = picture.with_suffix(".again.png")
            self.s.ask("picture", window, again)
            if Image.open(again).tobytes() < Image.open(picture).tobytes():
                again.replace(picture)
            again.unlink(missing_ok=True)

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

    def menus(self) -> None:
        """The titles of all menus, kept like a file of the project."""
        def titles(e, depth):
            for i in self.items(e):
                if i.get("title") and "://" not in i["title"] and ".tnz" not in i["title"]:
                    yield "  " * depth + i["title"]
                    yield from titles(i, depth + 1)
        # (the first is the application's own, where the system adds things)
        bar = {"children": self.items(self.s.ask("tree", 0))[1:]}
        to = self.s.results / f"files/{self.records[-1]['n']:02d}/menus.txt"
        to.parent.mkdir(parents=True, exist_ok=True)
        to.write_text("\n".join(titles(bar, 0)) + "\n")

    def menu(self, path: str) -> None:
        """File/Save All; a slash in a title is written twice; a title that
        ends with * is the first that begins so (File/Open Recent Scene File/2.*)."""
        bar = self.s.ask("tree", 0)
        level = [bar]
        for title in (t.replace("//", "/") for t in re.split(r"(?<!/)/(?!/)", path)):
            items = [i for e in level for i in self.items(e)]
            def fits(t: str) -> bool:
                return t.startswith(title[:-1]) if title.endswith("*") else t == title
            item = next((i for i in items if fits(i.get("title", "").strip())), None)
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
        self.mouse((x + w / 2, y + h / 2))

    # ---- places in the room

    def find_columns(self) -> None:
        """Where the timeline has its columns now, from a picture."""
        if "camera" not in self.room:
            return
        x, at, colours = self.room["camera"]
        picture = self.s.results / "columns.png"
        self.s.ask("picture", self.main, picture)
        w = next(w for w in self.windows() if w["id"] == self.main)
        im = Image.open(picture).convert("RGB")
        picture.unlink()
        y = next((y for y in range(760, int(w["size"][1]) - 1) if im.getpixel((round(x * w["scale"]), round((y + w["bar"]) * w["scale"]))) in colours), None)
        if y is None:
            raise Failed("the camera's row of the timeline is not to be seen")
        self.room = {**ROOMS[self.case["room"]]}
        for k in ("cell", "head", "thumb"):
            self.room[k] = (self.room[k][0], self.room[k][1] + y - at)

    def cell(self, row, col, part: str | None = None) -> tuple[float, float]:
        g = self.room
        at = g[part] if part else (0, 0)
        return tuple(g["cell"][i] + g["col"][i] * int(col) + g["row"][i] * int(row) + at[i] for i in (0, 1))

    def column(self, col, part: str) -> tuple[float, float]:
        return tuple(self.room[part][i] + self.room["col"][i] * int(col) for i in (0, 1))

    def mouse(self, *points, modifiers: str = "-", how: str = "mouse") -> None:
        outside = [p for p in points if not (0 <= p[0] < PLACE[2] and 0 <= p[1] < PLACE[3])]
        if outside:
            raise Failed(f"outside the window: {outside}")
        # Near the border the system may take the press for itself, to resize the window: it
        # did so at the last column of points from 2026-12-22 on, in all three versions alike
        edge = [p for p in points if not (EDGE <= p[0] < PLACE[2] - EDGE and EDGE <= p[1] < PLACE[3] - EDGE)]
        if edge:
            raise Failed(f"on the border of the window, where the system may resize it: {edge}")
        held = 0 if modifiers == "-" else sum(MODIFIERS[m] for m in modifiers.split("+"))
        self.s.ask(how, self.main, held, *[v for p in points for v in p])

    def select(self, r0, c0, r1, c1) -> None:
        """One cell by a click, more by a drag from the first to the last. (Beside
        the middle: the handle of the last selection may cover that.)"""
        if self.cell(0, c0)[0] + self.room["col"][0] / 2 > PLACE[2] - 15:
            # (the timeline scrolls when one clicks there, and the next cells are elsewhere)
            raise Failed(f"column {c0} is not whole in the window")
        a, b = self.cell(r0, c0, "pick"), self.cell(r1, c1, "pick")
        self.mouse(a, *([b] if a != b else []))

    def do(self, words: list[str], line: str) -> None:
        what = words[0]
        if what in ("cell", "cells", "extend", "move", "movekeys", "columns", "movecolumns", "lock"):
            self.find_columns()
        if what == "menu":
            self.menu(line[5:])
        elif what == "menus":
            self.menus()
        elif what == "tool" or what == "button":
            self.click(line.split(" ", 1)[1])
        elif what in ("undo", "redo"):     # undo [how often]
            for k in range(int(words[1]) if len(words) > 1 else 1):
                if k:
                    self.settle()
                key = "z" if what == "undo" else "y"
                self.s.ask("key", self.main, key, KEY_CODES[key], MODIFIERS["cmd"])
        elif what == "cell":       # cell <row> <col>
            self.select(*words[1:3], *words[1:3])
        elif what == "cells":      # cells <row> <col> <row> <col>
            self.select(*words[1:5])
        elif what == "extend":     # extend <r0> <c0> <r1> <c1> <modifiers> <row>...: the handle of the cells, over these rows
            r0, c0, r1, c1, held = words[1:6]
            self.select(r0, c0, r1, c1)
            self.settle()
            self.mouse(self.cell(r1, c1, "tab"), *[self.cell(r, c1, "pick") for r in words[6:]], modifiers=held)
        elif what == "move":       # move <r0> <c0> <r1> <c1> <modifiers> <row>,<col>...: the cells, by their bar
            r0, c0, r1, c1, held = words[1:6]
            self.select(r0, c0, r1, c1)
            self.settle()
            self.mouse(self.cell(r0, c0, "grip"), *[self.cell(*p.split(","), "grip") for p in words[6:]], modifiers=held)
        elif what == "movekeys":   # movekeys <row> <col> <modifiers> <row>...: by the key of that keyframe, over these rows
            if "keyicon" not in self.room:
                raise Failed(f"the keys are not known in the room {self.case['room']}")
            row, col, held = words[1:4]
            self.mouse(self.cell(row, col, "keyicon"), *[self.cell(r, col, "keyicon") for r in words[4:]], modifiers=held)
        elif what == "columns":    # columns <col>...: by their thumbnails
            for k, c in enumerate(words[1:]):
                if k:
                    self.settle()
                self.mouse(self.column(c, "thumb"), modifiers="cmd" if k else "-")
        elif what == "movecolumns":  # movecolumns <taken> <col>...: by the name
            self.mouse(*[self.column(c, "head") for c in words[1:]])
        elif what == "lock":       # lock <col>: its padlock
            self.mouse(self.column(words[1], "lock"))
        elif what == "frames":     # frames <place in the strip>...
            for k, f in enumerate(words[1:]):
                if k:
                    self.settle()
                g = self.room["frame"]
                self.mouse((g[0], g[1] + g[2] * int(f)), modifiers="cmd" if k else "-")
        elif what == "save" or what == "keep":
            # save [all]: the scene (and its levels). Both keep what is new in the project then, under the step's number.
            if what == "save":
                self.menu("File/Save All" if len(words) > 1 else "File/Save Scene Only")
                time.sleep(0.2)
                self.settle()
                self.answer(self.records[-1])
                time.sleep(2.7)  # ("Saved All" stays on the window for 2.5 s: gone by the next picture or not, by chance)
            self.keep(self.s.app.home / "project/reference_project", self.s.results / f"files/{self.records[-1]['n']:02d}")
        elif what == "stroke":     # stroke [late] x y x y ...: on the canvas; late: all of it reaches the application at once
            late = words[1] == "late"
            points = [float(w) for w in words[1 + late:]]
            x0, y0 = self.room["canvas"][:2]
            self.mouse(*[(points[i] + x0, points[i + 1] + y0) for i in range(0, len(points), 2)],
                       how="late" if late else "mouse")
        elif what == "in":         # in <window> press <button>, in <window> field <n> <digits>: in a dialog, or a window that is not one
            title, act = line[3:].split(f" {next(w for w in words if w in ('press', 'field'))} ", 1)
            w = next((w for w in self.windows() if w["title"] == title), None)
            if w is None:
                raise Failed(f"no window {title}")
            inside = list(walk(self.s.ask("tree", w["id"])))
            if " press " in line:
                e = next((e for e in inside if e["role"] in ("AXButton", "AXCheckBox") and "box" in e
                          and act in (e.get("title"), e.get("label"))), None)
            else:
                n, digits = act.split()
                fields = [e for e in inside if e["role"] == "AXTextField"]
                e = fields[int(n)] if int(n) < len(fields) else None
            if e is None:
                raise Failed(f"not in the window {title}: {act}")
            x, y, width, height = e["box"]
            self.s.ask("mouse", w["id"], 0, x + width - 4 if " field " in line else x + width / 2, y + height / 2)
            if " field " in line:
                # (digits only: letters would go by the owner's input method)
                for c in "\x7f" * len(str(e.get("value", ""))) + digits:
                    self.s.ask("key", w["id"], c, 51 if c == "\x7f" else DIGITS[int(c)], 0, "text")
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
            if str(n) in self.case["unchanged"]:
                record["unchanged"] = self.case["unchanged"][str(n)]
            self.coming = self.case["steps"][n] if n < len(self.case["steps"]) else ""
            self.records.append(record)
            try:
                self.do(words(line), line)
                time.sleep(0.2)  # (the events are only on their way)
                # (a dialog with a text field never does, its caret blinks)
                self.typing = self.coming.startswith("in ") or " field " in line and line.startswith("in ")
                record["settled"] = self.settle(3 if self.typing else 30)
                self.answer(record)
            except Failed as e:
                record["failed"] = str(e)
            self.look(record)
            if "failed" in record:
                return
