"""What two sides made of the same case, compared in layers.

Every difference is a dict: layer (steps | canvas | files | window), where
(the step or the file), what, metrics if there are any, and "known": the id of
the registered difference it is (known_differences.yaml) or None. The layer
window, whole windows pixel by pixel, is for two versions that should look the
same everywhere: the one we began with and ours.
"""

from __future__ import annotations

import difflib
import fnmatch
import hashlib
import json
import re
import sys
from pathlib import Path

import numpy as np
from PIL import Image

from steps import CANVAS, ROOMS

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "nt"))
from ntpy.images import diff_metrics, load as load_frame  # noqa: E402
from ntpy.known import load_yaml  # noqa: E402

CATEGORIES = {"upstream": "上游 1.8.0 到分叉基点之间的改动", "phase1": "Phase 1 认可的渲染变化",
              "phase2": "Phase 2 的行为修复", "phase3": "Phase 3 的行为修复",
              "upstream-merge": "最后一次合并上游收进来的改动（572d59ac5 之后到 0a794c66a）",
              "rename": "改名为 NextToonz：界面文字和窗口标题里的产品名"}
BOUNDS = ("fraction_over_tolerance", "fraction_differing", "peak", "lines")
TEXT = (".tnz", ".tpl", ".xml", ".txt")
# "| #1   13 Dec 26   23:22     <machine>  <user>  5      |" in a saved scene
# or level: when, and in a level which frames. The rows of one minute are in
# the order of their milliseconds, which is chance (known issue 138).
HISTORY = re.compile(rb"\| #\d+ +\d+ [^ |]+ \d+ +\d+:\d+ ([^|]{0,80}\|)")
# Two lists of a scene are in the order of pointers, another one every time
# (known issue 68): the levels of a folder, and what goes into the xsheet.
LEVEL = rb"<(?:level|childLevel) id='\d+'/>"
FOLDER = re.compile(rb"(?:" + LEVEL + rb"){2,}")
TERMINAL = re.compile(rb"(<terminal>)(.*?)(</terminal>)", re.S)
FXNODE = re.compile(rb"<fxnode>.*?</fxnode>", re.S)


def canonical(text: bytes) -> bytes:
    """A text file without what differs from one saving to the next."""
    def in_order(pattern, t):
        parts = sorted(pattern.findall(t))
        return pattern.sub(lambda m: parts.pop(0), t)
    rows = sorted(HISTORY.findall(text))
    text = HISTORY.sub(lambda m: rows.pop(0), text)
    text = FOLDER.sub(lambda m: in_order(re.compile(LEVEL), m[0]), text)
    return TERMINAL.sub(lambda m: m[1] + in_order(FXNODE, m[2]) + m[3], text)


def known(path: Path = HERE / "known_differences.yaml") -> list[dict]:
    entries = load_yaml(path.read_text())["entries"] or []
    seen = set()
    for e in entries:
        missing = {"id", "category", "title", "applies_to", "reason"} - e.keys()
        if missing or e["id"] in seen or e["category"] not in CATEGORIES:
            raise ValueError(f"known_differences.yaml, {e.get('id', '?')}: missing {missing}, twice, or an unknown category")
        unknown = (e["applies_to"].keys() - {"layer", "cases", "where", "what", "colours", "box", "digest", "room", "rename"}) | ((e.get("bounds") or {}).keys() - set(BOUNDS))
        if "rename" in e["applies_to"] and (e["applies_to"]["layer"] not in ("steps", "files") or "->" not in e["applies_to"]["rename"]):
            unknown = unknown | {"rename"}
        if unknown or "layer" not in e["applies_to"]:
            raise ValueError(f"known_differences.yaml, {e['id']}: {unknown or 'no layer'}")
        seen.add(e["id"])
    return entries


def renames(entries: list[dict], layer: str) -> list[tuple[str, str, str]]:
    """(id, new, old) of the entries that read a name as another in that
    layer ("NextToonz -> OpenToonz"): a text that is the same on both sides
    after that, and only then, is the registered difference of the entry."""
    return [(e["id"], *(s.strip() for s in e["applies_to"]["rename"].split("->")))
            for e in entries if e["applies_to"]["layer"] == layer and "rename" in e["applies_to"]]


def renamed(rules: list[tuple[str, str, str]], x, y) -> str | None:
    """The id of the first rule after which x and y (texts, or lists or dicts
    of them) are the same, if any."""
    for kind, new, old in rules:
        if json.loads(json.dumps(x, ensure_ascii=False).replace(new, old)) == json.loads(json.dumps(y, ensure_ascii=False).replace(new, old)):
            return kind
    return None


def any_of(patterns, value) -> bool:
    return any(fnmatch.fnmatchcase(value, p) for p in (patterns if isinstance(patterns, list) else [patterns]))


def matches(entry: dict, case: str, d: dict) -> bool:
    if d.get("kind") not in (None, entry["id"]):
        return False
    if d.get("kind") is None and {"colours", "box", "rename"} & entry["applies_to"].keys():
        return False  # (those come with their kind)
    to = entry["applies_to"]
    if "digest" in to and not any_of(to["digest"], d.get("digest") or ""):
        return False
    if to["layer"] != d["layer"] or not any_of(to.get("cases", "*"), case) or not any_of(to.get("where", "*"), d["where"]) \
            or not any_of(to.get("what", "*"), d["what"]):
        return False
    m = d.get("metrics") or {}
    return all(k in m and m[k] <= v for k, v in (entry.get("bounds") or {}).items())


def canvas(folder: Path, record: dict) -> np.ndarray | None:
    """The canvas in the picture of the main window."""
    p = next((p for p in record.get("pictures", []) if p["main"]), None)
    if p is None:
        return None
    x0, y0, x1, y1 = p.get("canvas", CANVAS)
    x0, y0, x1, y1 = (round(v * p["scale"]) for v in (x0, y0 + p["bar"], x1, y1 + p["bar"]))
    return np.asarray(Image.open(folder / p["file"]).convert("RGBA"))[y0:y1, x0:x1]


def content(folder: Path, record: dict) -> np.ndarray | None:
    p = next((p for p in record.get("pictures", []) if p["main"]), None)
    return None if p is None else window(folder / p["file"], round(p["bar"] * p["scale"]))


def window(picture: Path, bar: int) -> np.ndarray:
    """A picture of a window without its title bar."""
    return np.asarray(Image.open(picture).convert("RGB"))[bar:]


def numbers(m: dict) -> str:
    if not m.get("same_size"):
        return f"大小不同：{m['a_size']} 和 {m['b_size']}"
    return f"{m['pixels_differing']} 个像素不同（{100 * m['fraction_differing']:.2f}%），最多差 {m['peak']} 级，超过 2 级的 {100 * m['fraction_over_tolerance']:.2f}%"


SELECTS = ("cell ", "cells ", "columns ", "frames ")
# Steps that have nothing to show in the windows, by what they are.
STILL = ((re.compile(r"(save|keep|menus|files)\b|menu File/Save"), "存盘、存菜单、等文件，看文件那一层"),
         (re.compile(r"menu .*/(Copy|拷贝)[^/]*$|key cmd\+c$"), "复制不改画面，看后面的粘贴"),
         (re.compile(r"menu Render/"), "渲染的结果是文件，看文件那一层"))


def work(folder: Path, record: dict) -> list[np.ndarray]:
    """What a step can show: canvas and panels of the main window (all of it
    for the buttons and keys that choose a tool), and every other window."""
    found = []
    for p in record.get("pictures", []):
        bar, s = round(p["bar"] * p["scale"]), p["scale"]
        im = window(folder / p["file"], bar)
        if p["main"] and not record["step"].startswith(("tool ", "button ", "key ")):
            found += [im[round(y0 * s):round(y1 * s), round(x0 * s):round(x1 * s)] for x0, y0, x1, y1 in ROOMS[room(p)]["work"]]
        else:
            found.append(im)
    return found


def same(a: list[np.ndarray], b: list[np.ndarray]) -> bool:
    return len(a) == len(b) and all(x.shape == y.shape and not (x != y).any() for x, y in zip(a, b))


def unchanged(folder: Path, records: list[dict]) -> list[dict]:
    """The steps of one side that changed nothing to be seen, and why:
      nature   the step is one that shows nothing: copying, saving, the same
               selection once more, or a dialog that was answered instead
      case     the case says so, with its reason
      failed   it should have changed something. All sides agreeing on nothing
               is no test of anything: this counts as a failure. So does a
               step that the case says changes nothing, and that does."""
    found, last = [], None
    for old, new in zip(records, records[1:]):
        step = new["step"]
        again = step.startswith(SELECTS) and step == last
        if step.startswith(SELECTS):
            last = step
        if "failed" in new or not old.get("pictures") or not new.get("pictures"):
            continue
        # (both by what the new step can show)
        is_same = same(work(folder, {**old, "step": step}), work(folder, new))
        said, where = new.get("unchanged"), f"{new['n']:02d} {step}"
        if not is_same:
            if said:
                found.append({"where": where, "kind": "failed", "why": f"用例写明不该变（{said}），却变了"})
            continue
        nature = next((why for pattern, why in STILL if pattern.match(step)), None)
        if again:
            nature = "选的还是同一处"
        elif not nature and new.get("dialogs"):
            nature = "没有做，弹的是：" + "；".join(new["dialogs"])
        if said:
            found.append({"where": where, "kind": "case", "why": said})
        elif nature:
            found.append({"where": where, "kind": "nature", "why": nature})
        else:
            found.append({"where": where, "kind": "failed", "why": "应当改变画面，却没有变"})
    return found


def column_cells(scene: bytes, column: int) -> str:
    """The cells of a column of the top xsheet, "1 1 - 2": the drawing of every
    row to the last that has one ("fx" in the column of an fx)."""
    found: dict[int, str] = {}
    columns = re.findall(rb"<cells>(.*?)</cells>", scene, re.S)
    for row, count, frame, step in re.findall(rb"<cell>\s*(\d+) (\d+) <(?:level|childLevel) id='\d+'/>(\S+) (-?\d+)", columns[column] if column < len(columns) else b""):
        for k in range(int(count)):
            found[int(row) + k] = str(int(frame) + k * int(step))
    # the column of an fx (a colour card...): its cells name no level, "fx"
    for row, count in re.findall(rb"<cell>\s*(\d+) (\d+)\s*</cell>", columns[column] if column < len(columns) else b""):
        for k in range(int(count)):
            found[int(row) + k] = "fx"
    return " ".join(found.get(r, "-") for r in range(max(found, default=-1) + 1))


def expected(side: dict, lines: list[str]) -> list[dict]:
    """What a case expects of one side, whatever the others do:
         same <step> <step>               the windows look the same after both
         differ <step> <step>             they do not
         cells <file> <column>: 1 1 - 2   the saved column, row by row"""
    records, found = {r["n"]: r for r in side["records"]}, []
    for line in lines:
        what, rest = line.split(" ", 1)
        try:
            if what in ("same", "differ"):
                a, b = (work(side["folder"], records[int(n)]) for n in rest.split())
                ok, got = same(a, b) == (what == "same"), "不同" if what == "same" else "相同"
            elif what == "cells":
                (name, column), cells = (p.split() if k == 0 else p.strip() for k, p in enumerate(rest.split(":", 1)))
                got = column_cells((side["folder"] / "files" / name).read_bytes(), int(column))
                ok = got == cells
            else:
                raise ValueError(f"unknown expectation {line}")
        except (KeyError, OSError) as e:
            ok, got = False, f"没有可比的：{e}"
        found.append({"what": line, "ok": bool(ok), "got": "" if ok else got})
    return found


def steps(a: Path, b: Path, ra: list, rb: list, entries: list[dict] = ()) -> list[dict]:
    """What can be told of a step without judging the pictures: whether it
    could be done, the dialogs, the windows, and whether anything changed.
    A text that differs only by the product's name is one difference of the
    kind of the rename entry."""
    found, before = [], (None, None)
    rules = renames(list(entries), "steps")
    if len(ra) != len(rb):
        found.append({"layer": "steps", "where": "end", "what": f"做完的步数不同：{len(ra)} 和 {len(rb)}"})
    def titles(r: dict, rule: tuple = ("", "", "")) -> list[str]:
        # (the main window's says which version, and when it was built: not compared)
        return [re.sub(r" : (OpenToonz|NextToonz) .*", r" : \1", p["title"].replace(rule[1], rule[2]) if rule[1] else p["title"])
                for p in r.get("pictures", [])]
    for x, y in zip(ra, rb):
        def differ(what, kind=None):
            d = {"layer": "steps", "where": f"{x['n']:02d} {x['step']}", "what": what}
            found.append(d | ({"kind": kind} if kind else {}))
        for key, name in (("failed", "没做成"), ("dialogs", "对话框")):
            if x.get(key) != y.get(key):
                differ(f"{name}：{x.get(key) or '无'} / {y.get(key) or '无'}", renamed(rules, x.get(key), y.get(key)))
        if titles(x) != titles(y):
            differ(f"窗口：{titles(x)} / {titles(y)}",
                   next((r[0] for r in rules if titles(x, r) == titles(y, r)), None))
        now = (content(a, x), content(b, y))
        if before[0] is not None and all(v is not None for v in (*now, *before)):
            did = [n.shape != o.shape or bool((n != o).any()) for n, o in zip(now, before)]
            if did[0] != did[1]:
                differ(f"画面变了没有：{did[0]} / {did[1]}")
        before = now
    return found


def colours(entry: dict) -> list[tuple]:
    """"153,166,178 -> 153,166,179": what a pixel is on the left and on the right."""
    return [tuple(int(v) for v in side.split(",")) for side in entry["applies_to"]["colours"].split("->")]


def in_boxes(u: np.ndarray, v: np.ndarray, boxes: list[dict], layer: str, where: str) -> tuple[np.ndarray, list[dict]]:
    """One difference per registered box, within its bounds, and u without
    those pixels: the rest is judged without them."""
    found = []
    for e in boxes:
        x0, y0, x1, y1 = (int(n) for n in e["applies_to"]["box"].split(","))
        m = diff_metrics(u[y0:y1, x0:x1], v[y0:y1, x0:x1])
        if m["pixels_differing"] and all(m[k] <= n for k, n in (e.get("bounds") or {}).items()):  # (else they stay with the rest)
            found.append({"layer": layer, "where": where, "kind": e["id"], "what": f"在 {e['applies_to']['box']} 里：{numbers(m)}", "metrics": m})
            u = u.copy()
            u[y0:y1, x0:x1] = v[y0:y1, x0:x1]
    return u, found


def boxes_for(entries: list[dict], layer: str, name: str, where: str) -> list[dict]:
    """The entries with a box that are for that case and step (in others their
    pixels would go with an entry that is not for them)."""
    return [e for e in entries if (to := e["applies_to"])["layer"] == layer and to.get("box") and any_of(to.get("cases", "*"), name) and any_of(to.get("where", "*"), where)]


def canvases(a: Path, b: Path, ra: list, rb: list, name: str, entries: list[dict]) -> tuple[list[dict], int]:
    """One difference per step, and one more per registered pair of colours
    and per registered box, whose pixels are taken out of it: nothing hides
    behind them."""
    found, count = [], 0
    for x, y in zip(ra, rb):
        p, q = canvas(a, x), canvas(b, y)
        if p is None or q is None:
            continue
        count += 1
        where = f"{x['n']:02d} {x['step']}"
        for e in entries:
            if e["applies_to"].get("colours") and p.shape == q.shape:
                if e["applies_to"]["layer"] != "canvas":
                    continue
                left, right = colours(e)
                mask = (p[..., :3] == left).all(axis=2) & (q[..., :3] == right).all(axis=2)
                if mask.any():
                    found.append({"layer": "canvas", "where": where, "kind": e["id"],
                                  "what": f"{int(mask.sum())} 个像素左边是 {left}、右边是 {right}", "metrics": {"pixels_differing": int(mask.sum())}})
                    p = np.where(mask[..., None], q, p)
        if p.shape == q.shape:
            p, boxed = in_boxes(p, q, boxes_for(entries, "canvas", name, where), "canvas", where)
            found += boxed
        m = diff_metrics(p, q)
        if not m["same_size"] or m["pixels_differing"]:
            found.append({"layer": "canvas", "where": where, "what": numbers(m), "metrics": m})
    return found, count


def room(picture: dict) -> str:
    """Which of the rooms the case was in, told by its canvas."""
    return next((k for k, g in ROOMS.items() if list(g["canvas"]) == list(picture.get("canvas", CANVAS))), "default")


def windows(a: Path, b: Path, ra: list, rb: list, name: str, entries: list[dict]) -> list[dict]:
    """The pictures of all windows without their title bars: one difference per
    window and step, and one more per registered box, whose pixels are taken
    out of it."""
    found = []
    for x, y in zip(ra, rb):
        for p, q in zip(x.get("pictures", []), y.get("pictures", [])):
            u, v = (window(f / i["file"], round(i["bar"] * i["scale"])) for f, i in ((a, p), (b, q)))
            where = f"{x['n']:02d} {x['step']}" + ("" if p["main"] else f" [{p['title']}]")
            if p["main"] and u.shape == v.shape:
                u, boxed = in_boxes(u, v, [e for e in boxes_for(entries, "window", name, where) if e["applies_to"].get("room", room(p)) == room(p)], "window", where)
                found += boxed
            m = diff_metrics(u, v)
            if not m["same_size"] or m["pixels_differing"]:
                what = numbers(m)
                if m["same_size"]:
                    ys, xs = np.nonzero((u != v).any(axis=2))
                    what += f"；在 {xs.min()},{ys.min()} 到 {xs.max() + 1},{ys.max() + 1}"
                found.append({"layer": "window", "where": where, "what": what, "metrics": m})
    return found


def files(a: Path, b: Path, entries: list[dict] = ()) -> tuple[list[dict], int, int]:
    """The files the case left in the project: (differences, how many, how many of them are byte for byte the same).
    A text file that differs only by the product's name is one difference of
    the kind of the rename entry."""
    rules = renames(list(entries), "files")
    names = [{str(p.relative_to(d)) for p in d.rglob("*") if p.is_file()} for d in (a, b)]
    found, same = [], 0
    for n in sorted(names[0] ^ names[1]):
        found.append({"layer": "files", "where": n, "what": "只有左边有" if n in names[0] else "只有右边有"})
    for n in sorted(names[0] & names[1]):
        x, y = ((d / n).read_bytes() for d in (a, b))
        if x == y:
            same += 1
            continue
        d = {"layer": "files", "where": n}
        if n.endswith(".png"):
            m = diff_metrics(load_frame(a / n), load_frame(b / n))
            if m["same_size"] and not m["pixels_differing"]:
                continue  # the same picture, packed differently
            d |= {"what": numbers(m), "metrics": m}
        elif canonical(x) == canonical(y):
            continue
        elif Path(n.removesuffix(".bak")).suffix in TEXT:
            x, y = map(canonical, (x, y))
            lines = [l for l in difflib.unified_diff(*(t.decode(errors="replace").splitlines() for t in (x, y)), "左", "右", lineterm="", n=1)]
            changed = [l for l in lines[2:] if l[:1] in ("+", "-")]
            d |= {"what": f"{len(changed)} 行不同", "metrics": {"lines": len(changed)}, "diff": lines[:200],
                  "digest": hashlib.sha1("\n".join(changed).encode()).hexdigest()[:12]}
            kind = renamed(rules, x.decode(errors="replace"), y.decode(errors="replace"))
            if kind:
                d["kind"] = kind
        else:
            d |= {"what": f"内容不同（{len(x)} 和 {len(y)} 字节）", "digest": hashlib.sha1(canonical(x) + b"|" + canonical(y)).hexdigest()[:12]}
        found.append(d)
    return found, len(names[0] | names[1]), same


def case(a: dict, b: dict, name: str, entries: list[dict], whole: bool = False) -> dict:
    """a, b: {folder, records, crashed} of one case. A crash is a result: what
    the other side did after that step has nothing to be compared with."""
    found, ra, rb = [], a["records"], b["records"]
    crashes = [x.get("crashed") for x in (a, b)]
    end = min([c["n"] for c in crashes if c], default=None)
    if end is not None:
        told = [f"{c['log'][0] if c['log'] else ''}".strip() if c and c["n"] == end else "无" for c in crashes]
        step = next(x["records"][end]["step"] for x, c in zip((a, b), crashes) if c and c["n"] == end)
        if "无" in told:
            found.append({"layer": "steps", "where": f"{end:02d} {step}", "what": f"崩溃：{told[0]} / {told[1]}"})
        ra, rb = ra[:end], rb[:end]
    cs, pictures = canvases(a["folder"], b["folder"], ra, rb, name, entries)
    fs, total, same = files(a["folder"] / "files", b["folder"] / "files", entries)
    if end is not None:  # what was saved before it
        fs = [d for d in fs if re.match(r"\d\d/", d["where"]) and int(d["where"][:2]) < end]
    found += [*steps(a["folder"], b["folder"], ra, rb, entries), *cs, *fs]
    if whole:
        found += windows(a["folder"], b["folder"], ra, rb, name, entries)
    for d in found:
        d["known"] = next((e["id"] for e in entries if matches(e, name, d)), None)
    return {"differences": found, "canvases": pictures, "files": total, "files_same": same}
