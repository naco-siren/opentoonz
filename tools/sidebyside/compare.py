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
              "phase2": "Phase 2 的行为修复"}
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
        unknown = (e["applies_to"].keys() - {"layer", "cases", "where", "what", "colours", "box", "digest", "room"}) | ((e.get("bounds") or {}).keys() - set(BOUNDS))
        if unknown or "layer" not in e["applies_to"]:
            raise ValueError(f"known_differences.yaml, {e['id']}: {unknown or 'no layer'}")
        seen.add(e["id"])
    return entries


def matches(entry: dict, case: str, d: dict) -> bool:
    if d.get("kind") not in (None, entry["id"]):
        return False
    if d.get("kind") is None and {"colours", "box"} & entry["applies_to"].keys():
        return False  # (those come with their kind)
    def any_of(patterns, value):
        return any(fnmatch.fnmatchcase(value, p) for p in (patterns if isinstance(patterns, list) else [patterns]))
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


def steps(a: Path, b: Path, ra: list, rb: list) -> tuple[list[dict], list[str]]:
    """What can be told of a step without judging the pictures: whether it
    could be done, the dialogs, the windows, and whether anything changed. And
    the steps that changed nothing on either side: copying does that, but so
    does a step that is written wrongly and does nothing."""
    found, idle, before = [], [], (None, None)
    if len(ra) != len(rb):
        found.append({"layer": "steps", "where": "end", "what": f"做完的步数不同：{len(ra)} 和 {len(rb)}"})
    for x, y in zip(ra, rb):
        def differ(what):
            found.append({"layer": "steps", "where": f"{x['n']:02d} {x['step']}", "what": what})
        for key, name in (("failed", "没做成"), ("dialogs", "对话框")):
            if x.get(key) != y.get(key):
                differ(f"{name}：{x.get(key) or '无'} / {y.get(key) or '无'}")
        titles = [[re.sub(r" : OpenToonz .*", "", p["title"]) for p in r.get("pictures", [])] for r in (x, y)]
        if titles[0] != titles[1]:
            differ(f"窗口：{titles[0]} / {titles[1]}")
        now = (content(a, x), content(b, y))
        if before[0] is not None and all(v is not None for v in (*now, *before)):
            did = [n.shape != o.shape or bool((n != o).any()) for n, o in zip(now, before)]
            if not any(did):
                idle.append(f"{x['n']:02d} {x['step']}")
            if did[0] != did[1]:
                differ(f"画面变了没有：{did[0]} / {did[1]}")
        before = now
    return found, idle


def colours(entry: dict) -> list[tuple]:
    """"153,166,178 -> 153,166,179": what a pixel is on the left and on the right."""
    return [tuple(int(v) for v in side.split(",")) for side in entry["applies_to"]["colours"].split("->")]


def canvases(a: Path, b: Path, ra: list, rb: list, entries: list[dict]) -> tuple[list[dict], int]:
    """One difference per step, and one more per registered pair of colours,
    whose pixels are taken out of it: nothing hides behind them."""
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
    boxes = [e for e in entries if e["applies_to"]["layer"] == "window" and e["applies_to"].get("box")]
    for x, y in zip(ra, rb):
        for p, q in zip(x.get("pictures", []), y.get("pictures", [])):
            u, v = (window(f / i["file"], round(i["bar"] * i["scale"])) for f, i in ((a, p), (b, q)))
            where = f"{x['n']:02d} {x['step']}" + ("" if p["main"] else f" [{p['title']}]")
            for e in boxes if p["main"] and u.shape == v.shape else []:
                to = e["applies_to"]
                if to.get("room", room(p)) != room(p):
                    continue
                x0, y0, x1, y1 = (int(n) for n in to["box"].split(","))
                m = diff_metrics(u[y0:y1, x0:x1], v[y0:y1, x0:x1])
                if m["pixels_differing"] and all(m[k] <= v for k, v in (e.get("bounds") or {}).items()):  # (else they stay with the rest)
                    found.append({"layer": "window", "where": where, "kind": e["id"], "what": f"在 {to['box']} 里：{numbers(m)}", "metrics": m})
                    u = u.copy()
                    u[y0:y1, x0:x1] = v[y0:y1, x0:x1]
            m = diff_metrics(u, v)
            if not m["same_size"] or m["pixels_differing"]:
                what = numbers(m)
                if m["same_size"]:
                    ys, xs = np.nonzero((u != v).any(axis=2))
                    what += f"；在 {xs.min()},{ys.min()} 到 {xs.max() + 1},{ys.max() + 1}"
                found.append({"layer": "window", "where": where, "what": what, "metrics": m})
    return found


def files(a: Path, b: Path) -> tuple[list[dict], int, int]:
    """The files the case left in the project: (differences, how many, how many of them are byte for byte the same)."""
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
    cs, pictures = canvases(a["folder"], b["folder"], ra, rb, entries)
    fs, total, same = files(a["folder"] / "files", b["folder"] / "files")
    if end is not None:  # what was saved before it
        fs = [d for d in fs if re.match(r"\d\d/", d["where"]) and int(d["where"][:2]) < end]
    ss, idle = steps(a["folder"], b["folder"], ra, rb)
    found += [*ss, *cs, *fs]
    if whole:
        found += windows(a["folder"], b["folder"], ra, rb, name, entries)
    for d in found:
        d["known"] = next((e["id"] for e in entries if matches(e, name, d)), None)
    return {"differences": found, "canvases": pictures, "files": total, "files_same": same, "idle": idle}
