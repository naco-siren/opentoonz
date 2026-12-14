"""The report of a run: index.html for reading, report.json for programs.

Per case three lines (canvas, files, pictures), the differences as registered
or not, whose they are when a third version ran along, and the pictures of
every step side by side. The tool does not judge the pictures.
"""

from __future__ import annotations

import html
import json
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import compare

STYLE = """
body{font:14px/1.5 -apple-system,sans-serif;margin:24px;color:#222;background:#fff}
h2{margin-top:40px;border-top:2px solid #888;padding-top:12px} table{border-collapse:collapse}
td,th{border:1px solid #ccc;padding:4px 8px;text-align:left;vertical-align:top} .bad{background:#ffe1dc} .good{background:#e4f5e4} .reg{background:#fff5d6}
.pair{display:flex;gap:8px;margin:4px 0 18px} .pair figure{flex:1;margin:0;min-width:0} .pair img{width:100%;border:1px solid #999}
figcaption{font-size:12px;color:#555} pre{font-size:11px;background:#f5f5f5;padding:6px;max-height:220px;overflow:auto}
"""
LAYERS = {"steps": "步骤", "canvas": "画布", "files": "文件"}
WINDOW = {"window": "整窗"}
QUIET = {"failed": "应当改变而没有变：算失败", "case": "用例写明为什么不变", "nature": "本来就不该变"}


UPSTREAM = "第三方与官方也不同、与我们相同：上游的改动或构建环境"
OURS = "第三方与官方相同、与我们不同：分叉之后我们改的"
ALL = "三方各不相同"
NOBODY = "说不清"


def esc(x) -> str:
    return html.escape(str(x))


def whose(d: dict, others: dict[str, list[dict]] | None) -> str:
    """Whose a difference between the first and the last side is, told by the
    one in between: does it differ from the first, from the last?"""
    if others is None:
        return ""
    # A crash by writing outside an array comes at one step or another: that
    # the third version crashed too, and ours did not, is what counts.
    if d["what"].startswith("崩溃：") and d["what"].endswith(" / 无") and any(
            o["what"].startswith("崩溃：") and o["what"].endswith(" / 无") for o in others["last"]):
        return OURS
    has = {k: any(o["layer"] == d["layer"] and o["where"] == d["where"] and o.get("kind") == d.get("kind") for o in v) for k, v in others.items()}
    return {(True, False): UPSTREAM, (False, True): OURS, (True, True): ALL, (False, False): NOBODY}[has["first"], has["last"]]


def agrees(entry: dict, d: dict) -> bool:
    """Whether the third version says the same as the category of the entry:
    what upstream changed it has too, what we changed since it has not. (Both
    can be in one place, if what we changed is registered as well.)"""
    w = d["whose"]
    return w in ("", NOBODY) or w == (UPSTREAM if entry["category"] == "upstream" else OURS) or (w == ALL and d.get("ours_known", False))


def room_of(side: dict) -> str:
    """Told by the first picture of the main window."""
    return next((compare.room(p) for r in side["records"] for p in r.get("pictures", []) if p["main"]), "default")


def window_list(name: str, middle: str, last: str, near: list[dict]) -> str:
    """The steps at which the version we began with and ours do not look exactly the same."""
    if not near:
        return f"<p class=good>整窗逐像素：{esc(last)} 和 {esc(middle)} 每一步都完全一样。</p>"
    rows = "".join(f"<tr class={'reg' if d['known'] else 'bad'}><td><a href='#{esc(name)}-{esc(d['where'][:2])}'>{esc(d['where'])}</a><td>{esc(d['what'])}<td>{esc(d['known'] or '未登记')}</tr>"
                   for d in sorted(near, key=lambda d: d["where"]))
    return f"<h3>整窗逐像素：{esc(last)} 和 {esc(middle)} 不同的步骤</h3><table><tr><th>步骤<th>差别<th>登记</tr>{rows}</table>"


def everything_near(cases: list[dict], middle: str | None, last: str) -> str:
    """The same for the whole run, without the steps where only what is
    registered for every case (the thumbnails) differs."""
    if not middle:
        return ""
    rows = "".join(f"<tr class={'reg' if d['known'] else 'bad'}><td>{esc(c['name'])}<td><a href='#{esc(c['name'])}-{esc(d['where'][:2])}'>{esc(d['where'])}</a><td>{esc(d['what'])}<td>{esc(d['known'] or '未登记')}</tr>"
                   for c in cases for d in sorted(c["near"], key=lambda d: d["where"]) if not d.get("kind"))
    return (f"<h3>最该看的：{esc(last)} 和 {esc(middle)} 整窗逐像素不同的步骤</h3><p>只差按框登记的缩略图的不列在这里，各用例里有全表。</p>"
            + (f"<table><tr><th>用例<th>步骤<th>差别<th>登记</tr>{rows}</table>" if rows else "<p class=good>没有。</p>"))


def upstream_list(out: Path, cases: list[dict], labels: list[str], entries: list[dict]) -> str:
    """What can be seen to differ from the release because upstream changed
    it: not judged, but shown to be there, and not ours."""
    rows = ""
    for e in (e for e in entries if e["applies_to"]["layer"] == "picture"):
        seen, ours, some = 0, 0, []
        if e["applies_to"].get("box") and len(labels) == 3:
            x0, y0, x1, y1 = (int(v) for v in e["applies_to"]["box"].split(","))
            some = [c for c in cases if c["room"] == e["applies_to"].get("room", "default")][:6]
            for c in some:
                for p in c["pairs"]:
                    if not p.get("main") or not all(l in p for l in labels):
                        continue
                    a, b, d = (compare.window(out / p[l], p["bars"][l])[y0:y1, x0:x1] for l in labels)
                    seen += a.shape != d.shape or bool((a != d).any())
                    ours += b.shape != d.shape or bool((b != d).any())
        rows += (f"<tr><td>{esc(e['id'])}<td>{esc(compare.CATEGORIES[e['category']])}<td>{esc(e['title'])}<td>{esc(e['reason'])}"
                 f"<td>{f'{len(some)} 条用例里 {seen} 步与官方版不同，{ours} 步与第三方不同' if some else ''}</tr>")
    return f"<h3>看截图时会看到的、与官方版的界面差别</h3><table><tr><th>编号<th>类别<th>内容<th>来历<th>在它那块地方量到的</tr>{rows}</table>" if rows else ""


def quiet_list(label: str, quiet: list[dict]) -> str:
    """The steps after which nothing was to be seen, by whether that is right."""
    if not quiet:
        return ""
    rows = "".join(f"<tr class={'bad' if q['kind'] == 'failed' else ''}><td>{esc(QUIET[q['kind']])}<td>{esc(q['where'])}<td>{esc(q['why'])}</tr>"
                   for kind in QUIET for q in quiet if q["kind"] == kind)
    count = "，".join(f"{t} {sum(q['kind'] == k for q in quiet)}" for k, t in QUIET.items())
    return (f"<details{' open' if any(q['kind'] == 'failed' for q in quiet) else ''}><summary>{esc(label)} 画面没变的步骤 {len(quiet)}（{count}）</summary>"
            f"<table><tr><th>类别<th>步骤<th>说明</tr>{rows}</table></details>")


def expected_list(label: str, checks: list[dict]) -> str:
    """What the case expects of our side, line by line."""
    if not checks:
        return ""
    bad = sum(not k["ok"] for k in checks)
    rows = "".join(f"<tr class={'good' if k['ok'] else 'bad'}><td><code>{esc(k['what'])}</code><td>{'对' if k['ok'] else '不对：' + esc(k['got'])}</tr>" for k in checks)
    return f"<details{' open' if bad else ''}><summary>{esc(label)} 与预期记录逐项核对 {len(checks)} 项，不对 {bad} 项</summary><table>{rows}</table></details>"


def measure(out: Path, name: str, labels: list[str], entries: list[dict], expected: list[str]) -> tuple[dict, dict, dict | None]:
    """What there is to compute for one case, in a process of its own."""
    sides = {l: {"folder": out / name / l, **json.loads((out / name / l / "run.json").read_text())} for l in labels}
    first, last = sides[labels[0]], sides[labels[-1]]
    others = None
    if len(labels) == 3:
        middle = sides[labels[1]]
        others = {"first": compare.case(first, middle, name, entries)["differences"],
                  "last": compare.case(middle, last, name, entries, whole=True)["differences"]}
    return sides, {**compare.case(first, last, name, entries), "quiet": compare.unchanged(last["folder"], last["records"]),
                   "expected": compare.expected(last, expected)}, others


def write(out: Path) -> int:
    run = json.loads((out / "run.json").read_text())
    labels = [a["label"] for a in run["apps"]]
    first, last, middle = labels[0], labels[-1], labels[1] if len(labels) == 3 else None
    entries = compare.known()
    result = {"run": run, "cases": []}
    body, failures = [], 0
    with ProcessPoolExecutor(max_workers=6) as pool:
        measured = {i["name"]: pool.submit(measure, out, i["name"], labels, entries, i.get("expected", [])) for i in run["cases"]}
    for info in run["cases"]:
        name = info["name"]
        sides, c, others = measured[name].result()
        for d in c["differences"]:
            d["whose"] = whose(d, others)
            if others:
                d["ours_known"] = all(o["known"] for o in others["last"] if (o["layer"], o["where"]) == (d["layer"], d["where"]))
            e = next((e for e in entries if e["id"] == d["known"]), None)
            if e and not agrees(e, d):
                d["whose"] += f"（登记成 {d['known']}，类别对不上，不算）"
                d["known"] = None
        near = [d for d in others["last"] if d["layer"] == "window"] if others else []
        bad_checks = [(l, k) for l in labels for k in sides[l]["checks"] if not k["ok"]]
        stopped = [(l, sides[l]["stopped"]) for l in labels if sides[l]["stopped"]]
        new = [d for d in [*c["differences"], *near] if not d["known"]]
        crashed = [(l, sides[l]["crashed"]) for l in labels if sides[l].get("crashed")]
        # (the same failure on all sides is no difference, but the case did not test what it says)
        nowhere = [f"{r['n']:02d} {r['step']}：{r['failed']}" for r in sides[last]["records"] if r.get("failed")]
        # (nor did it where a command changed nothing, or ours is not as expected)
        wrong = [f"{q['where']}：{q['why']}" for q in c["quiet"] if q["kind"] == "failed"] + [f"预期 {k['what']}，不对：{k['got']}" for k in c["expected"] if not k["ok"]]
        failures += len(nowhere) + len(wrong) + len(new) + len(bad_checks) + len(stopped)

        def line(layer, clean):
            ds = [d for d in c["differences"] if d["layer"] == layer]
            n = sum(not d["known"] for d in ds)
            css = "bad" if n else "reg" if ds else "good"
            return f"<tr class={css}><th>{LAYERS[layer]}</th><td>{clean}{f'；{len(ds)} 处差异，未登记 {n}' if ds else '；没有差异'}</td></tr>"
        steps_done = [len(sides[l]["records"]) for l in labels]
        pictures = sum(len(r.get("pictures", [])) for r in sides[last]["records"])
        body += [f"<h2 id={esc(name)}>{esc(name)}</h2><p>{esc(info['about'])}（场景 {esc(info['scene'])}）</p><table>",
                 line("canvas", f"{c['canvases']} 张画布逐像素比"),
                 line("files", f"{c['files']} 个新的或改过的文件，{c['files_same']} 个逐字节相同"),
                 line("steps", f"整窗截图 {pictures} 组，见下；各方做完 {' / '.join(map(str, steps_done))} 步"), "</table>"]
        if others:
            body.append(window_list(name, middle, last, near))
        if nowhere:
            body.append(f"<p class=bad>{esc(last)} 没做成的步骤：</p><pre>{esc(chr(10).join(nowhere))}</pre>")
        for l, s in crashed:
            body.append(f"<details class=reg><summary><b>{esc(l)} 崩溃</b>，在第 {s['n']} 步 <code>{esc(s['after'])}</code>（{esc(s['log'][0] if s['log'] else '')}）</summary>"
                        f"<pre>{esc(chr(10).join(s['log']))}</pre></details>")
        for l, s in stopped:
            body.append(f"<p class=bad>{esc(l)} 没有跑完：</p><pre>{esc(s)}</pre>")
        rows = "".join(f"<tr class={'good' if k['ok'] else 'bad'}><td>{esc(l)}</td><td>{'启动前' if k['when'] == 'before' else '结束后'}</td>"
                       f"<td>{esc(k['what'])}</td><td>{'过' if k['ok'] else '没过'}</td><td>{esc(k['detail'])}</td></tr>"
                       for l in labels for k in sides[l]["checks"])
        n_checks = sum(len(sides[l]["checks"]) for l in labels)
        active = " / ".join(f"{sides[l]['active'] or 0:.2f}" for l in labels)
        body.append(f"<details{' open' if bad_checks else ''}><summary>启动前后的检查 {n_checks} 项，没过 {len(bad_checks)} 项；占用前台 {active} 秒</summary><table>{rows}</table></details>")
        body += [quiet_list(last, c["quiet"]), expected_list(last, c["expected"])]
        for title, ds in (("未登记的差异（先当作我们的回归来查）", [d for d in c["differences"] if not d["known"]]), ("已登记的差异", [d for d in c["differences"] if d["known"]])):
            if ds:
                body.append(f"<h3>{title}</h3><table><tr><th>层<th>在哪<th>差别（{esc(first)} / {esc(last)}）<th>登记<th>归属</tr>")
                for d in ds:
                    more = f"<pre>{esc(chr(10).join(d['diff']))}</pre>" if d.get("diff") else ""
                    body.append(f"<tr class={'reg' if d['known'] else 'bad'}><td>{LAYERS[d['layer']]}<td>{esc(d['where'])}<td>{esc(d['what'])}{more}<td>{esc(d['known'] or '')}<td>{esc(d['whose'])}</tr>")
                body.append("</table>")
        body.append("<h3>整窗截图</h3>")
        pairs = []
        for i in range(max(steps_done)):
            records = {l: sides[l]["records"][i] if i < len(sides[l]["records"]) else None for l in labels}
            some = next(r for r in records.values() if r)
            body.append(f"<b id='{esc(name)}-{some['n']:02d}'>{some['n']:02d}</b> <code>{esc(some['step'])}</code>")
            for k in range(max(len((r or {}).get("pictures", [])) for r in records.values())):
                figures, pair = [], {"step": some["step"], "bars": {}, "main": k == 0}
                for l, r in records.items():
                    ps = (r or {}).get("pictures", [])
                    if k < len(ps):
                        path = f"{name}/{l}/{ps[k]['file']}"
                        pair[l], pair["bars"][l] = path, round(ps[k]["bar"] * ps[k]["scale"])
                        pair["main"] &= ps[k]["main"]
                        figures.append(f"<figure><a href='{esc(path)}'><img loading=lazy src='{esc(path)}'></a><figcaption>{esc(l)}：{esc(ps[k]['title'])}</figcaption></figure>")
                    else:
                        figures.append(f"<figure><figcaption>{esc(l)}：没有这个窗口</figcaption></figure>")
                body.append(f"<div class=pair>{''.join(figures)}</div>")
                pairs.append(pair)
        result["cases"].append({"name": name, "room": room_of(sides[last]), **{k: v for k, v in c.items()}, "pairs": pairs, "stopped": stopped, "crashed": crashed, "near": near, "failed": nowhere, "wrong": wrong,
                                "checks_failed": [[l, k] for l, k in bad_checks]})

    used = {d["known"] for c in result["cases"] for d in [*c["differences"], *c["near"]] if d["known"]}
    registered = "".join(f"<tr><td>{esc(e['id'])}<td>{esc(compare.CATEGORIES[e['category']])}<td>{esc(e['title'])}<td>{esc(e['reason'])}</tr>" for e in entries if e["id"] in used)
    top = "".join(
        f"<tr class={'bad' if any(not d['known'] for d in [*c['differences'], *c['near']]) or c['stopped'] or c['failed'] or c['wrong'] or c['checks_failed'] else 'good'}><td><a href='#{esc(c['name'])}'>{esc(c['name'])}</a>"
        + "".join(f"<td>{sum(d['layer'] == l for d in c['differences'])}（未登记 {sum(d['layer'] == l and not d['known'] for d in c['differences'])}）" for l in LAYERS)
        + f"<td>{len({d['where'] for d in c['near']})}（未登记 {len({d['where'] for d in c['near'] if not d['known']})}）"
        + f"<td>{sum(q['kind'] != 'failed' for q in c['quiet'])}<td>{len(c['wrong'])}"
        + f"<td>{esc('、'.join(l for l, _ in c['crashed']))}<td>{len(c['stopped']) + len(c['failed']) + len(c['checks_failed'])}</tr>" for c in result["cases"])
    apps = "".join(f"<li><b>{esc(a['label'])}</b>：{esc(a['bundle'])}，stuff {esc(a['stuff'])}</li>" for a in run["apps"])
    page = (f"<!doctype html><meta charset=utf-8><title>并排对照 {esc(run['when'])}</title><style>{STYLE}</style><h1>并排对照 {esc(run['when'])}</h1><ul>{apps}</ul>"
            f"<p>比较的是 {esc(first)} 和 {esc(last)}{f'；{esc(middle)} 只用来分清差异是谁的' if middle else ''}。工具的提交：{esc(run['tool'])}。截图由人或模型判读，工具不判。</p>"
            f"<table><tr><th>用例<th>步骤<th>画布<th>文件<th>整窗与第三方不同的步<th>画面没变，应该的<th>该变没变，或与预期不符<th>崩溃<th>没跑完、没做成、检查没过</tr>{top}</table>"
            + everything_near(result["cases"], middle, last) + upstream_list(out, result["cases"], labels, entries)
            + (f"<h3>用到的登记</h3><table><tr><th>编号<th>类别<th>内容<th>理由</tr>{registered}</table>" if registered else "") + "\n".join(body))
    (out / "index.html").write_text(page)
    (out / "report.json").write_text(json.dumps(result, indent=1, ensure_ascii=False, default=str))
    for c in result["cases"]:
        ds = c["differences"]
        print(f"{c['name']}: " + ", ".join(f"{LAYERS[l]} {sum(d['layer'] == l for d in ds)} 处（未登记 {sum(d['layer'] == l and not d['known'] for d in ds)}）" for l in LAYERS)
              + f", 整窗与第三方不同的步未登记 {len({d['where'] for d in c['near'] if not d['known']})}/{len({d['where'] for d in c['near']})}, 崩溃 {[l for l, _ in c['crashed']] or '无'}, 没跑完 {len(c['stopped'])}, 没做成 {c['failed'] or '无'}, 检查没过 {len(c['checks_failed'])}, 该变没变或与预期不符 {c['wrong'] or '无'}")
    print(out / "index.html")
    return 1 if failures else 0
