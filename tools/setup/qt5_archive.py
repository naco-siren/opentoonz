#!/usr/bin/env python3
"""Keeps this Mac's qt@5 after Homebrew stops offering it (2027-05-19).

    qt5_archive.py make [--root DIR]
        Copies qt@5 and every Homebrew library it links to, read from the
        installed files, into <local>/cache/qt5/<version>-<arch>/: one
        .tar.gz per package and manifest.json. Only reads Homebrew's folders
        and never calls brew.

    qt5_archive.py restore <archive folder> <prefix>
        Puts them back under <prefix> as <prefix>/Cellar/<package>/<version>
        with links in <prefix>/opt. For another prefix than the one they were
        made for, the paths in libraries, programs and text files are
        rewritten; for the same one (/usr/local) the files go back as they
        were, and a package that is there already is left alone.

A build uses a restored copy with
    cmake --preset dev -DQT_PATH=<prefix>/opt/qt@5/lib \\
        -DCMAKE_PREFIX_PATH=<prefix>/opt/qt@5
(in a new build folder: an old CMakeCache.txt remembers the other copy).
Nothing here belongs to Homebrew's own records: `brew` does not know of a
restored package.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import platform
import re
import subprocess
import sys
import tarfile
import time
from pathlib import Path



def run(*cmd) -> str:
    return subprocess.run([str(c) for c in cmd], check=True, text=True, stdout=subprocess.PIPE).stdout


def files(folder: Path):
    return (p for p in sorted(folder.rglob("*")) if p.is_file() and not p.is_symlink())


def is_macho(p: Path) -> bool:
    with p.open("rb") as f:
        head = f.read(8)
    # A universal file starts as a Java class does; that has its version, 45 or more, in the last byte
    return p.suffix not in (".a", ".o") and (head[:4] == b"\xcf\xfa\xed\xfe"
                                             or head[:7] == b"\xca\xfe\xba\xbe\0\0\0" and head[7:] < b"\x14")


def sha256(p: Path) -> str:
    h = hashlib.sha256()
    with p.open("rb") as f:
        while block := f.read(1 << 20):
            h.update(block)
    return h.hexdigest()


def packages(prefix: Path) -> dict[str, Path]:
    """qt@5 and what it links to, and what that links to: name in opt, folder."""
    found, todo = {}, ["qt@5"]
    while todo:
        name = todo.pop()
        if name in found:
            continue
        found[name] = keg = (prefix / "opt" / name).resolve(strict=True)
        for p in files(keg):
            if is_macho(p):
                todo += re.findall(rf"^\s+{prefix}/(?:opt|Cellar)/([^/]+)/", run("otool", "-L", p), re.M)
    return found


def make(root: Path) -> None:
    prefix = Path("/opt/homebrew" if platform.machine() == "arm64" else "/usr/local")
    kegs = packages(prefix)
    out = root / "cache/qt5" / f"{kegs['qt@5'].name}-{platform.machine()}"
    out.mkdir(parents=True)  # an archive that exists is not touched
    manifest = {"made": time.strftime("%Y-%m-%d"), "macos": platform.mac_ver()[0], "prefix": str(prefix), "packages": {}}
    for name, keg in sorted(kegs.items()):
        archive = out / f"{keg.parent.name}-{keg.name}.tar.gz"
        run("tar", "-czf", archive, "-C", prefix / "Cellar", f"{keg.parent.name}/{keg.name}")
        manifest["packages"][name] = {"folder": f"{keg.parent.name}/{keg.name}", "file": archive.name,
                                      "sha256": sha256(archive)}
        print(f"{name} {keg.name}: {archive.stat().st_size / 1e6:.1f} MB", flush=True)
    (out / "manifest.json").write_text(json.dumps(manifest, indent=1) + "\n")
    print(out)


def rewrite(keg: Path, change) -> None:
    """Every path into the archived packages, from the old prefix to the new."""
    for p in files(keg):
        mode = p.stat().st_mode
        if is_macho(p):
            args, own = [], run("otool", "-D", p).splitlines()[1:]
            for old in re.findall(r"^\s+(/\S+) \(compatibility", run("otool", "-L", p), re.M):
                if (new := change(old)) != old:
                    args += ["-id", new] if old in own else ["-change", old, new]
            if not args:
                continue
            p.chmod(mode | 0o200)
            subprocess.run(["install_name_tool", *args, str(p)], check=True, stderr=subprocess.DEVNULL)
            subprocess.run(["codesign", "-f", "-s", "-", str(p)], check=True, stderr=subprocess.DEVNULL)
        else:
            data = p.read_bytes()
            if b"\0" in data:
                continue
            new = change(data.decode("latin-1")).encode("latin-1")
            if new == data:
                continue
            p.chmod(mode | 0o200)
            p.write_bytes(new)
        p.chmod(mode)


def restore(archive: Path, prefix: Path) -> None:
    m = json.loads((archive / "manifest.json").read_text())
    prefix = prefix.absolute()
    for name, k in m["packages"].items():
        if sha256(archive / k["file"]) != k["sha256"]:
            sys.exit(f"{k['file']} is damaged")
    names = "|".join(re.escape(n) for n in {*m["packages"], *(k["folder"].split("/")[0] for k in m["packages"].values())})
    pattern = re.compile(rf"{re.escape(m['prefix'])}/(opt|Cellar)/({names})(?![\w@.-])")
    for name, k in m["packages"].items():
        keg, link = prefix / "Cellar" / k["folder"], prefix / "opt" / name
        if keg.exists() or link.is_symlink():
            print(f"{name}: there already, left alone")
            continue
        keg.parent.mkdir(parents=True, exist_ok=True)
        link.parent.mkdir(parents=True, exist_ok=True)
        with tarfile.open(archive / k["file"]) as t:
            t.extractall(prefix / "Cellar", filter="tar")
        if str(prefix) != m["prefix"]:
            rewrite(keg, lambda s: pattern.sub(lambda f: f"{prefix}/{f[1]}/{f[2]}", s))
        link.symlink_to(os.path.join("..", "Cellar", k["folder"]))
        print(f"{name}: {keg}", flush=True)


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="what", required=True)
    a = sub.add_parser("make")
    a.add_argument("--root", type=Path, help="the machine-local root (default: $NEXTTOONZ_LOCAL, else local/)")
    a = sub.add_parser("restore")
    a.add_argument("archive", type=Path)
    a.add_argument("prefix", type=Path)
    args = ap.parse_args()
    if args.what == "restore":
        return restore(args.archive, args.prefix)
    common = run("git", "-C", Path(__file__).parent, "rev-parse", "--path-format=absolute", "--git-common-dir").strip()
    make(args.root or Path(os.environ.get("NEXTTOONZ_LOCAL") or Path(common).parent / "local"))


if __name__ == "__main__":
    main()
