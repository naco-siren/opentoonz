"""Editing steps at random, the same ones for the same seed (drive.py)."""

from __future__ import annotations

import random

SETUP = """scene {scene}
answer Do you want to=>Yes
newlevel vector v 1 4 2 1
current 0 2
newlevel toonz t 1 3 1 1
current 0 3
newlevel raster r 1 2 3 1
"""
COMMANDS = {  # for a selection of cells, of columns, of frames; how often
    "cells": (("MI_Copy", 8), ("MI_Paste", 10), ("MI_PasteCellContent", 2), ("MI_PasteInto", 2), ("MI_Cut", 6), ("MI_Clear", 8),
              ("MI_Insert", 5), ("MI_Reframe1", 2), ("MI_Reframe2", 3), ("MI_Reframe3", 2), ("MI_IncreaseStep", 3),
              ("MI_DecreaseStep", 3), ("MI_ResetStep", 2), ("MI_Reverse", 2), ("MI_Swing", 1), ("MI_Step2", 1), ("MI_Each2", 1),
              ("MI_CreateBlankDrawing", 4), ("MI_InsertBlankDrawing", 3), ("MI_Duplicate", 4)),
    "columns": (("MI_Copy", 6), ("MI_Paste", 6), ("MI_PasteAbove", 3), ("MI_Cut", 4), ("MI_Clear", 5), ("MI_Insert", 4), ("MI_InsertAbove", 2),
                ("MI_DeactivateSelectedColumns", 1), ("MI_LockSelectedColumns", 1), ("MI_UnlockAllColumns", 2), ("MI_ActivateAllColumns", 1),
                ("MI_DisableSelectedColumns", 1), ("MI_EnableAllColumns", 1), ("MI_Reframe2", 1)),
    "frames": (("MI_Copy", 4), ("MI_Paste", 3), ("MI_Cut", 3), ("MI_Clear", 3), ("MI_Duplicate", 5), ("MI_Insert", 3)),
}


TIMELINE = {"MI_Copy", "MI_Paste", "MI_Cut", "MI_Clear", "MI_Insert", "MI_Reframe1", "MI_Reframe2", "MI_Reframe3",
            "MI_IncreaseStep", "MI_DecreaseStep", "MI_CreateBlankDrawing", "MI_Duplicate"}


def timeline(scene: str, seed: int, count: int) -> str:
    """Of those, the ones that the application without Qt has as well (native.py).

    With a tool that is chosen: the two do not start with the same one, and what
    kind of level a new drawing gets goes by the tool."""
    out: list[str] = []
    lines = steps(scene, seed, count).splitlines()
    for line in lines:
        what, _, more = line.partition(" ")
        if what in ("columns", "movecolumns", "frames"):
            continue
        if what == "do" and (more not in TIMELINE or not out[-1].startswith("cells ")):
            continue
        if what == "pref" and more.split()[0] not in ("deleteShifts", "pasteOverwrites", "dragColumns", "autoStretch", "autoRenumber"):
            continue
        out.append(line)
    out.insert(1, "tool T_Brush")
    return "\n".join(out) + "\n"


def marks(scene: str, seed: int, count: int) -> str:
    """The onion skin's marks and the range that is played, in both applications (native.py)."""
    r = random.Random(f"{scene}/marks/{seed}")
    out, row, rows = [f"scene {scene}", "answer Do you want to=>Yes", "tool T_Brush", "newlevel vector v 1 9 1 1", "current 4 1"], 4, 9
    items = ("Activate Onion Skin", "Deactivate Onion Skin", "Extend Onion Skin To Scene", "Limit Onion Skin To Level",
             "Clear All Onion Skin Markers", "Clear All Fixed Onion Skin Markers", "Clear All Relative Onion Skin Markers")
    for _ in range(count):
        what, kind = r.random(), r.choice(("fixed", "moving"))
        if what < 0.4:
            first = r.choice([i for i in range(rows + 2) if i != row])
            out.append(f"mark {kind} {first} " + " ".join(str(r.randint(-1, rows + 2)) for _ in range(r.randint(0, 3))))
        elif what < 0.5:
            out.append(f"opacity {kind} {r.choice([i for i in range(rows) if i != row])} {r.choice(('auto', r.randint(1, 100)))}")
        elif what < 0.62:
            out.append(f"ruler {r.randint(0, rows)} {r.choices(items, (6, 1, 2, 2, 1, 2, 2))[0]}")
        elif what < 0.72:
            row = r.randrange(rows)
            out.append(f"current {row} 1")
        elif what < 0.8:
            out.append(f"ruler {r.randint(0, rows)} {r.choice(('Set Start Marker', 'Set Stop Marker'))}")
        elif what < 0.9:
            out.append("range " + " ".join(str(r.randint(0, rows)) for _ in range(r.randint(1, 4))))
        elif what < 0.93:
            out.append(r.choice(("played once", "played loop 7")) + "\ncurrent %d 1" % row)
        else:
            out.append(r.choice(("undo", "undo\nredo", "redo")))
    out += ["undo"] * 12 + ["redo"] * 12
    return "\n".join(line.strip() for line in out) + "\n"


def steps(scene: str, seed: int, count: int) -> str:
    r = random.Random(f"{scene}/{seed}")
    out = [SETUP.format(scene=scene)]

    def pick(kind: str) -> str:
        names, weights = zip(*COMMANDS[kind])
        return "do " + r.choices(names, weights)[0]

    def rect() -> tuple[int, int, int, int]:
        r0, c0 = r.randint(0, 11), r.randint(0, 5)
        return r0, c0, r0 + r.choice((0, 0, 1, 2, 3, 5)), c0 + r.choice((0, 0, 0, 1, 2))

    for _ in range(count):
        what = r.random()
        if what < 0.5:
            out.append("cells %d %d %d %d" % rect())
            out.append(pick("cells"))
        elif what < 0.66:
            a = r.randint(0, 5)
            out.append("columns " + " ".join(map(str, sorted({a, a + r.choice((0, 0, 1, 2))}))))
            out.append(pick("columns"))
            if r.random() < 0.3:
                out.append(f"columns {a}")
                out.append(f"movecolumns {a} " + " ".join(str(r.randint(0, 6)) for _ in range(r.randint(1, 3))))
        elif what < 0.78:
            r0, c0, r1, c1 = rect()
            up = r.random() < 0.25
            to = [r.randint(0, 14) for _ in range(r.randint(1, 4))]
            out.append(f"extend {r0} {c0} {r1} {c1} {int(r.random() < 0.6 and not up)} {int(up)} " + " ".join(map(str, to)))
        elif what < 0.88:
            r0, c0, r1, c1 = rect()
            keys = r.choice(("-", "-", "s", "a", "ca", "cas"))
            out.append(f"move {r0} {c0} {r1} {c1} {keys} " + " ".join(f"{r.randint(0, 12)},{r.randint(0, 6)}" for _ in range(r.randint(1, 3))))
        elif what < 0.95:
            out.append(f"frames {r.choice('vtr')} " + " ".join(str(i) for i in sorted(r.sample(range(1, 7), r.randint(1, 3)))))
            out.append(pick("frames"))
        else:
            out.append(f"pref {r.choice(('deleteShifts', 'pasteOverwrites', 'dragColumns', 'autoStretch', 'autoRenumber', 'animationSheet', 'inHold', 'autoCreate'))} {r.randint(0, 1)}")
        then = r.random()
        if then < 0.3:
            out += ["undo", "redo"]
        elif then < 0.5:
            out.append("undo")
    out += ["undo"] * 25 + ["redo"] * 25
    return "\n".join(out) + "\n"
