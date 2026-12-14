#!/usr/bin/env python3
"""Build hands.m, and refuse one that knows more than the system's frameworks.

    build.py <folder>          -> <folder>/hands.dylib

The library goes into every application that is compared, so it must stay
ignorant of all of them. Checked on every build:
  - every header it includes, directly or not, is the SDK's or the compiler's;
  - it links nothing outside /System/Library and /usr/lib;
  - it has no C++ symbol (OpenToonz and Qt have little else) and calls nothing
    that looks up a symbol, a class or a method by name.
"""

from __future__ import annotations

import re
import subprocess
import sys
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


def build(folder: Path, source: Path = HERE / "hands.m") -> Path:
    folder.mkdir(parents=True, exist_ok=True)
    library = folder / NAME
    library.unlink(missing_ok=True)
    made = folder / "unchecked.dylib"
    check_source(source)
    out("clang", "-arch", "x86_64", "-arch", "arm64", "-O1", "-Wall", "-Werror", "-fobjc-arc", "-mmacosx-version-min=11.0",
        "-dynamiclib", "-framework", "AppKit", "-framework", "Carbon", "-install_name", NAME, str(source), "-o", str(made))
    check_library(made)
    made.rename(library)  # only a checked one gets the name
    return library


if __name__ == "__main__":
    try:
        print(build(Path(sys.argv[1]).resolve()))
    except Refused as e:
        sys.exit(f"build.py: refused: {e}")
