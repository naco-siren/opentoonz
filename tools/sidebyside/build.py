#!/usr/bin/env python3
"""Build hands.m, and refuse one that knows more than the system's frameworks.

    build.py <folder>          -> <folder>/hands.dylib

The library goes into every application that is compared, so it must stay
ignorant of all of them. Checked on every build:
  - every header it includes, directly or not, is the SDK's or the compiler's;
  - it links nothing outside /System/Library and /usr/lib;
  - it has no C++ symbol (OpenToonz and Qt have little else) and calls nothing
    that looks up a symbol, a class or a method by name;
  - put into a small application of three menus (menus.m), it reads these three
    and nothing else of the menu bar: the first menu there is the system's, with
    the documents and servers the person at the machine used last.
"""

from __future__ import annotations

import json
import os
import re
import select
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
NAME = "hands.dylib"
# ways round the other checks
FORBIDDEN = re.compile(
    r"^_(dlsym|dlopen|dladdr|NSLookup\w*|NSAddImage|_dyld_(?!private$)\w+|NSClassFromString|NSSelectorFromString|NSProtocolFromString|"
    r"sel_registerName|sel_getUid|"
    r"objc_(getClass|lookUpClass|getRequiredClass|getMetaClass|copyClassList|getClassList|copyClassNames\w*|getProtocol)|"
    r"(class|object|method|ivar)_\w+)$")


class Refused(Exception):
    pass


def out(*command: str) -> str:
    r = subprocess.run(command, capture_output=True, text=True)
    if r.returncode:
        raise Refused(f"{command[0]} failed:\n{r.stdout}{r.stderr}")
    return r.stdout


def headers(source: Path, sdk: Path, compiler: Path) -> list[str]:
    """The headers of the source that are neither the SDK's nor the compiler's."""
    rule = out("clang", "-M", "-fobjc-arc", "-isysroot", str(sdk), str(source))
    names = re.sub(r"\\\n", " ", rule).split(":", 1)[1].split()
    files = [Path(n).resolve() for n in names]
    return [str(f) for f in files if f != source.resolve() and sdk not in f.parents and compiler not in f.parents]


def refuse(bad: list[str]) -> None:
    if bad:
        raise Refused("hands.m may know the system's frameworks only:\n  " + "\n  ".join(sorted(set(bad))))


def check_source(source: Path) -> None:
    sdk = Path(out("xcrun", "--show-sdk-path").strip()).resolve()
    compiler = Path(out("clang", "-print-resource-dir").strip()).resolve()
    refuse([f"it includes {h}" for h in headers(source, sdk, compiler)])
    # one way only to the menu bar: ownMenus()
    ways = re.findall(r"NSAccessibility\w*MenuBar\w*|accessibility\w*MenuBar\w*|AX\w*MenuBar\w*\"\)", source.read_text())
    if ways != ["NSAccessibilityMenuBarAttribute"]:
        raise Refused(f"hands.m may go to the menu bar in ownMenus() only: {ways}")


def check_library(library: Path) -> None:
    bad = []
    for line in out("otool", "-L", str(library)).splitlines()[1:]:
        name = line.split(" (")[0].strip()
        if name.endswith(":") or name == NAME:  # the file's own lines
            continue
        if not name.startswith(("/System/Library/", "/usr/lib/")):
            bad.append(f"it links {name}")
    for line in out("nm", "-j", str(library)).splitlines():
        name = line.strip()
        if name.startswith("__Z"):
            bad.append(f"it has the C++ symbol {name}")
        if FORBIDDEN.match(name):
            bad.append(f"it uses {name[1:]}")
    refuse(bad)


OWN = ["File", "Edit"]   # of menus.m, after the application's own


def only_own_menus(bar: dict) -> bool:
    menus = bar.get("children", [])
    return len(menus) == 1 + len(OWN) and [m.get("title") for m in menus[1:]] == OWN


def check_menus(library: Path) -> None:
    """The library in an application of ours: what it reads of the menu bar."""
    folder = library.parent
    program, pipes = folder / "menus", [folder / "menus_in", folder / "menus_out"]
    out("clang", "-fobjc-arc", "-framework", "AppKit", str(HERE / "menus.m"), "-o", str(program))
    for p in pipes:
        p.unlink(missing_ok=True)
        os.mkfifo(p)
    back, to = os.open(pipes[1], os.O_RDONLY | os.O_NONBLOCK), os.open(pipes[0], os.O_RDWR)
    child = subprocess.Popen([str(program)], env={**os.environ, "DYLD_INSERT_LIBRARIES": str(library), "HANDS_IN": str(pipes[0]), "HANDS_OUT": str(pipes[1])})
    try:
        os.write(to, b"tree\t0\nend\n")
        got, end = b"", time.time() + 30
        while got.count(b"\n") < 2 and time.time() < end:
            if select.select([back], [], [], 0.2)[0]:
                got += os.read(back, 1 << 20)
                time.sleep(0.02)
        lines = got.splitlines()
        if len(lines) < 2 or not only_own_menus(json.loads(lines[1])):
            # (what it read instead is nobody's business, and not shown)
            raise Refused("hands.m may read the application's own menus only: in menus.m it read something else of the menu bar, or nothing")
    finally:
        child.kill()
        child.wait()
        os.close(to)
        os.close(back)


def macos_min() -> str:
    """The oldest macOS of the build (tools/setup/versions.env)."""
    versions = (HERE.parent / "setup/versions.env").read_text(encoding="utf-8")
    return re.search(r"^macos_min=(\S+)$", versions, re.M).group(1)


def build(folder: Path, source: Path = HERE / "hands.m") -> Path:
    folder.mkdir(parents=True, exist_ok=True)
    library = folder / NAME
    library.unlink(missing_ok=True)
    made = folder / "unchecked.dylib"
    check_source(source)
    out("clang", "-arch", "x86_64", "-arch", "arm64", "-O1", "-Wall", "-Werror", "-fobjc-arc", f"-mmacosx-version-min={macos_min()}",
        "-dynamiclib", "-framework", "AppKit", "-framework", "Carbon", "-install_name", NAME, str(source), "-o", str(made))
    check_library(made)
    check_menus(made)
    made.rename(library)  # only a checked one gets the name
    return library


if __name__ == "__main__":
    try:
        print(build(Path(sys.argv[1]).resolve()))
    except Refused as e:
        sys.exit(f"build.py: refused: {e}")
