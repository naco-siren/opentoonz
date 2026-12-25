#!/usr/bin/env python3
"""Which target each source file belongs to now, and where it was before the
layout moved it (doc/nexttoonz_layout.md, 5.7): the list step 10 and picking
upstream fixes start from.

    tools/layout/owners.py [--build DIR]... [--before 8e5a7e764] [--all]

Prints tab-separated lines: path now, path before the layout (upstream's,
"-" when the file did not move or is new), owner. The owner is

- for a file a target compiles: that target (from the compile_commands.json
  of the builds given, by default build/dev and build/noqt; several,
  comma-separated, if several compile it);
- for a header in core/<dir>/include: the target of core/<dir> (core/tcg:
  tcg, headers only);
- for any other file: the target that compiles most of the files in its
  folder or the nearest folder above it, marked "(folder)";
- for the headers left in toonz/sources/include: "ui-include", the UI
  libraries' shared headers, which step 10 divides.

Only sources and headers (.c .cc .cpp .cxx .m .mm .h .hpp .inc) under core/,
toonz/sources/, tests/ and plugins/ are listed; --all lists every tracked file
under those folders. "Before" is the commit the layout started from (the
upstream merge); the moves are git's renames from there to HEAD.
"""
import argparse
import collections
import json
import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SOURCE = (".c", ".cc", ".cpp", ".cxx", ".m", ".mm", ".h", ".hpp", ".inc")
FOLDERS = ("core/", "toonz/sources/", "tests/", "plugins/")


def git(*args: str) -> str:
    return subprocess.run(["git", "-C", str(ROOT), *args], check=True,
                          capture_output=True, text=True).stdout


def compiled_by(build: Path) -> dict[str, set[str]]:
    """path relative to ROOT -> targets that compile it"""
    owners: dict[str, set[str]] = collections.defaultdict(set)
    for cmd in json.load(open(build / "compile_commands.json")):
        out = cmd.get("output") or ""
        if not out:
            m = re.search(r"(?:^|\s)-o\s+(\S+)", cmd.get("command", ""))
            out = m.group(1) if m else ""
        m = re.search(r"CMakeFiles/([^/]+)\.dir/", out)
        if not m:
            continue
        src = os.path.normpath(os.path.join(cmd["directory"], cmd["file"]))
        try:
            rel = os.path.relpath(src, ROOT)
        except ValueError:
            continue
        if not rel.startswith(".."):
            owners[rel].add(m.group(1))
    return owners


def main(argv: list[str]) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--build", type=Path, action="append",
                    help="a configured build with compile_commands.json, repeatable"
                         " (default: build/dev and build/noqt, those that are there)")
    ap.add_argument("--before", default="8e5a7e764",
                    help="the commit the layout started from (default 8e5a7e764)")
    ap.add_argument("--all", action="store_true", help="every tracked file, not only sources")
    args = ap.parse_args(argv)

    builds = args.build or [b for b in (ROOT / "build" / "dev", ROOT / "build" / "noqt")
                            if (b / "compile_commands.json").exists()]
    if not builds:
        ap.error("no build with a compile_commands.json; configure one or give --build")
    compiled: dict[str, set[str]] = collections.defaultdict(set)
    for b in builds:
        for f, targets in compiled_by(b.resolve()).items():
            compiled[f] |= targets
    files = [f for f in git("ls-files", *FOLDERS).splitlines()
             if args.all or f.endswith(SOURCE)]
    before = {}
    for line in git("diff", "--name-status", "-M90%", "--diff-filter=R",
                    args.before, "HEAD", "--", *FOLDERS).splitlines():
        _, old, new = line.split("\t")
        before[new] = old

    # the target that compiles most files of each folder
    per_folder: dict[str, collections.Counter] = collections.defaultdict(collections.Counter)
    for f, targets in compiled.items():
        for t in targets:
            per_folder[os.path.dirname(f)][t] += 1
    core_target = {}  # core/<dir> -> its target
    for folder, counts in per_folder.items():
        parts = folder.split("/")
        if parts[0] == "core" and len(parts) > 1:
            core_target.setdefault(parts[1], collections.Counter()).update(counts)
    core_target = {d: c.most_common(1)[0][0] for d, c in core_target.items()}
    core_target["tcg"] = "tcg"

    def folder_owner(path: str) -> str:
        folder = os.path.dirname(path)
        while folder:
            if per_folder.get(folder):
                return per_folder[folder].most_common(1)[0][0] + " (folder)"
            folder = os.path.dirname(folder)
        return "-"

    out = sys.stdout
    for f in files:
        if f in compiled:
            owner = ",".join(sorted(compiled[f]))
        elif f.startswith("core/") and "/include/" in f:
            owner = core_target.get(f.split("/")[1], "-")
        elif f.startswith("toonz/sources/include/"):
            owner = "ui-include"
        else:
            owner = folder_owner(f)
        out.write(f"{f}\t{before.get(f, '-')}\t{owner}\n")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
