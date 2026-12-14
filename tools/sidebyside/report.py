"""The report of a run: index.html for reading, report.json for programs.

Per case three lines (canvas, files, pictures), the differences as registered
or not, whose they are when a third version ran along, and the pictures of
every step side by side. The tool does not judge the pictures.
"""

from __future__ import annotations

import html
import json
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


def esc(x) -> str:
    return html.escape(str(x))


def whose(d: dict, others: dict[str, list[dict]] | None) -> str:
    """Whose a difference between the first and the last side is, told by the
    one in between: does it differ from the first, from the last?"""
    if others is None:
        return ""
    has = {k: any(o["layer"] == d["layer"] and o["where"] == d["where"] and o.get("kind") == d.get("kind") for o in v) for k, v in others.items()}
    return {(True, False): "第三方与官方也不同、与我们相同：上游的改动或构建环境",
            (False, True): "第三方与官方相同、与我们不同：分叉之后我们改的",
            (True, True): "三方各不相同",
            (False, False): "说不清"}[has["first"], has["last"]]


def write(out: Path) -> int:
    run = json.loads((out / "run.json").read_text())
    labels = [a["label"] for a in run["apps"]]
    first, last, middle = labels[0], labels[-1], labels[1] if len(labels) == 3 else None
    entries = compare.known()
    result = {"run": run, "cases": []}
    body, failures = [], 0
    for info in run["cases"]:
        name = info["name"]
        sides = {}
        for l in labels:
            folder = out / name / l
            sides[l] = {"folder": folder, **json.loads((folder / "run.json").read_text())}
        c = compare.case(sides[first], sides[last], name, entries)
        others = None
        if middle:
            others = {"first": compare.case(sides[first], sides[middle], name, entries)["differences"],
                      "last": compare.case(sides[middle], sides[last], name, entries)["differences"]}
        for d in c["differences"]:
            d["whose"] = whose(d, others)
        bad_checks = [(l, k) for l in labels for k in sides[l]["checks"] if not k["ok"]]
        stopped = [(l, sides[l]["stopped"]) for l in labels if sides[l]["stopped"]]
        new = [d for d in c["differences"] if not d["known"]]
        failures += len(new) + len(bad_checks) + len(stopped)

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
        for l, s in stopped:
            body.append(f"<p class=bad>{esc(l)} 没有跑完：</p><pre>{esc(s)}</pre>")
        rows = "".join(f"<tr class={'good' if k['ok'] else 'bad'}><td>{esc(l)}</td><td>{'启动前' if k['when'] == 'before' else '结束后'}</td>"
                       f"<td>{esc(k['what'])}</td><td>{'过' if k['ok'] else '没过'}</td><td>{esc(k['detail'])}</td></tr>"
                       for l in labels for k in sides[l]["checks"])
        n_checks = sum(len(sides[l]["checks"]) for l in labels)
        active = " / ".join(f"{sides[l]['active'] or 0:.2f}" for l in labels)
        body.append(f"<details{' open' if bad_checks else ''}><summary>启动前后的检查 {n_checks} 项，没过 {len(bad_checks)} 项；占用前台 {active} 秒</summary><table>{rows}</table></details>")
        if c["idle"]:
            body.append(f"<p>主窗口的画面没有变的步骤（复制、渲染这类操作本该如此，否则是用例写错了）：{esc('、'.join(c['idle']))}</p>")
        for title, ds in (("未登记的差异（先当作我们的回归来查）", new), ("已登记的差异", [d for d in c["differences"] if d["known"]])):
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
            body.append(f"<b>{some['n']:02d}</b> <code>{esc(some['step'])}</code>")
            for k in range(max(len((r or {}).get("pictures", [])) for r in records.values())):
                figures, pair = [], {"step": some["step"]}
                for l, r in records.items():
                    ps = (r or {}).get("pictures", [])
                    if k < len(ps):
                        path = f"{name}/{l}/{ps[k]['file']}"
                        pair[l] = path
                        figures.append(f"<figure><a href='{esc(path)}'><img loading=lazy src='{esc(path)}'></a><figcaption>{esc(l)}：{esc(ps[k]['title'])}</figcaption></figure>")
                    else:
                        figures.append(f"<figure><figcaption>{esc(l)}：没有这个窗口</figcaption></figure>")
                body.append(f"<div class=pair>{''.join(figures)}</div>")
                pairs.append(pair)
        result["cases"].append({"name": name, **{k: v for k, v in c.items()}, "pairs": pairs, "stopped": stopped,
                                "checks_failed": [[l, k] for l, k in bad_checks]})

    used = {d["known"] for c in result["cases"] for d in c["differences"] if d["known"]}
    registered = "".join(f"<tr><td>{esc(e['id'])}<td>{esc(compare.CATEGORIES[e['category']])}<td>{esc(e['title'])}<td>{esc(e['reason'])}</tr>" for e in entries if e["id"] in used)
    top = "".join(
        f"<tr class={'bad' if any(not d['known'] for d in c['differences']) or c['stopped'] or c['checks_failed'] else 'good'}><td><a href='#{esc(c['name'])}'>{esc(c['name'])}</a>"
        + "".join(f"<td>{sum(d['layer'] == l for d in c['differences'])}（未登记 {sum(d['layer'] == l and not d['known'] for d in c['differences'])}）" for l in LAYERS)
        + f"<td>{len(c['stopped']) + len(c['checks_failed'])}</tr>" for c in result["cases"])
    apps = "".join(f"<li><b>{esc(a['label'])}</b>：{esc(a['bundle'])}，stuff {esc(a['stuff'])}</li>" for a in run["apps"])
    page = (f"<!doctype html><meta charset=utf-8><title>并排对照 {esc(run['when'])}</title><style>{STYLE}</style><h1>并排对照 {esc(run['when'])}</h1><ul>{apps}</ul>"
            f"<p>比较的是 {esc(first)} 和 {esc(last)}{f'；{esc(middle)} 只用来分清差异是谁的' if middle else ''}。工具的提交：{esc(run['tool'])}。截图由人或模型判读，工具不判。</p>"
            f"<table><tr><th>用例<th>步骤<th>画布<th>文件<th>没跑完、检查没过</tr>{top}</table>"
            + (f"<h3>用到的登记</h3><table><tr><th>编号<th>类别<th>内容<th>理由</tr>{registered}</table>" if registered else "") + "\n".join(body))
    (out / "index.html").write_text(page)
    (out / "report.json").write_text(json.dumps(result, indent=1, ensure_ascii=False, default=str))
    for c in result["cases"]:
        ds = c["differences"]
        print(f"{c['name']}: " + ", ".join(f"{LAYERS[l]} {sum(d['layer'] == l for d in ds)} 处（未登记 {sum(d['layer'] == l and not d['known'] for d in ds)}）" for l in LAYERS)
              + f", 没跑完 {len(c['stopped'])}, 检查没过 {len(c['checks_failed'])}, 画面没变的步骤 {c['idle'] or '无'}")
    print(out / "index.html")
    return 1 if failures else 0
