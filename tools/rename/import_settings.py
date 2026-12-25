#!/usr/bin/env python3
"""Copies the settings of an OpenToonz stuff folder into NextToonz's, once,
by hand: NextToonz itself never reads the old folder (decision of
2026-12-25, question 8).

    tools/rename/import_settings.py [--from DIR] [--to DIR] [--apply]

Without --apply it only says what it would copy (a dry run). It

- reads the old folder and writes nothing there;
- copies the files of profiles/, library/, fxs/ and studiopalette/ that the
  new folder does not have, keeping their times;
- never overwrites: a file the new folder already has is left as it is and
  listed (copy it by hand if the old one is the one to keep);
- skips symbolic links, .log files and .DS_Store;
- does not copy projects/: the projects folders of OpenToonz in Documents
  and Desktop are listed by NextToonz as they are, and a project in the old
  stuff folder can be opened from there.

Defaults: --from /Applications/OpenToonz/OpenToonz_stuff,
--to /Applications/NextToonz/NextToonz_stuff (the folders the two bundles'
SystemVar.ini name). Run it with NextToonz closed: it writes its settings
when it quits.
"""

from __future__ import annotations

import argparse
import os
import shutil
import sys
from pathlib import Path

OLD = Path("/Applications/OpenToonz/OpenToonz_stuff")
NEW = Path("/Applications/NextToonz/NextToonz_stuff")
FOLDERS = ("profiles", "library", "fxs", "studiopalette")
SKIP_NAMES = {".DS_Store"}
SKIP_SUFFIXES = (".log",)


def plan(old: Path, new: Path) -> tuple[list[Path], list[Path], list[Path]]:
    """(to copy, already there, skipped), relative to the folders."""
    copy, there, skipped = [], [], []
    for top in FOLDERS:
        if not (old / top).is_dir():
            continue
        for folder, dirs, files in os.walk(old / top):
            folder = Path(folder)
            for d in list(dirs):
                if (folder / d).is_symlink():
                    skipped.append((folder / d).relative_to(old))
                    dirs.remove(d)
            dirs.sort()
            for f in sorted(files):
                rel = (folder / f).relative_to(old)
                if (folder / f).is_symlink() or f in SKIP_NAMES or f.endswith(SKIP_SUFFIXES):
                    skipped.append(rel)
                elif (new / rel).exists() or (new / rel).is_symlink():
                    there.append(rel)
                else:
                    copy.append(rel)
    return copy, there, skipped


def main(argv: list[str]) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--from", dest="old", type=Path, default=OLD, help=f"the OpenToonz stuff folder (default {OLD})")
    ap.add_argument("--to", dest="new", type=Path, default=NEW, help=f"NextToonz's stuff folder (default {NEW})")
    ap.add_argument("--apply", action="store_true", help="copy (without it: only list)")
    args = ap.parse_args(argv)
    old, new = args.old.resolve(), args.new.resolve()
    if not old.is_dir():
        sys.exit(f"import_settings.py: no folder {old}")
    if old == new or old in new.parents or new in old.parents:
        sys.exit(f"import_settings.py: {old} and {new} overlap")
    if args.apply and (new == OLD.resolve() or OLD.resolve() in new.parents):
        sys.exit(f"import_settings.py: {new} is OpenToonz's own folder; it is only read")
    if args.apply and not new.is_dir():
        sys.exit(f"import_settings.py: no folder {new}: start NextToonz once first, which makes it")

    copy, there, skipped = plan(old, new)
    verb = "copying" if args.apply else "would copy"
    print(f"from {old}\nto   {new}")
    for rel in copy:
        print(f"{verb}: {rel}")
        if args.apply:
            (new / rel).parent.mkdir(parents=True, exist_ok=True)
            # (exclusive: a file that appeared meanwhile is not overwritten)
            with open(old / rel, "rb") as src, open(new / rel, "xb") as dst:
                shutil.copyfileobj(src, dst)
            shutil.copystat(old / rel, new / rel)
    for rel in there:
        print(f"already there, not copied: {rel}")
    for rel in skipped:
        print(f"skipped: {rel}")
    print(f"{len(copy)} {'copied' if args.apply else 'to copy'}, {len(there)} already there, {len(skipped)} skipped"
          + ("" if args.apply else "; nothing written (give --apply to copy)"))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
