#!/usr/bin/env python3
"""Names of ours that a library of macOS exports as well.

    python3 tools/macos/system_names.py build/dev [another build]...

dyld makes one of the C++ names (typeinfo, vtables, inline functions) that
more than one library exports, whoever they belong to: a class of ours with
the name of one of Apple's is then taken for that one, in some of our
libraries and not in others. TException was one (known issue 194).

Not reported: the names of the standard library and of boost and the types of
functions, which are the same thing on both sides, and main. Looks at the macOS it runs on; another
one can have other names. Exit status 1 if there are any.
"""
import re
import subprocess
import sys
from pathlib import Path

SAME = re.compile(
    r"^(?:(?:typeinfo|typeinfo name|vtable|VTT|guard variable) for |non-virtual thunk to )?"
    r"(?:std::|boost::|operator new|operator delete|void \(\)|decltype|__gnu_cxx::|__cxxabi)"
    r"|^(?:[\w:<>*&, ]+ )?std::")


def run(*args) -> str:
    return subprocess.run(args, capture_output=True, text=True, errors="replace").stdout


def ours(build: Path) -> dict[str, str]:
    names = {}
    for f in sorted(build.rglob("*")):
        if not f.is_file() or f.is_symlink() or "CMakeFiles" in f.parts or f.suffix in (".o", ".a"):
            continue
        with f.open("rb") as start:
            if start.read(4) != b"\xcf\xfa\xed\xfe":
                continue
        for line in run("nm", "-gU", str(f)).splitlines():
            names.setdefault(line.split()[-1], f.name)
    return names


def main() -> int:
    if len(sys.argv) < 2 or sys.argv[1].startswith("-"):
        print(__doc__)
        return 2
    names = {}
    for build in sys.argv[1:]:
        names |= ours(Path(build))
    exports = subprocess.Popen(["xcrun", "dyld_info", "-all_dyld_cache", "-exports"],
                               stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, errors="replace")
    library, count, found = "", 0, {}
    for line in exports.stdout:
        if line.startswith("/"):
            library = line.split(" [")[0].rstrip(":\n")
            count += 1
            continue
        word = line.split()
        if len(word) > 1 and word[1] in names and word[1] != "_main":
            found.setdefault(word[1], library)
    if not names or count < 100:
        print(f"nothing to compare: {len(names)} names of ours, {count} libraries of macOS")
        return 2
    bad = 0
    for name, library in sorted(found.items()):
        plain = run("c++filt", name).strip()
        if SAME.search(plain) or re.match(r"__ZT[IS]P*F", name):
            continue
        bad += 1
        print(f"{plain}: {names[name]} and {library}")
    print(f"{'ok' if not bad else 'NOT ok'}: {len(names)} names of ours, {count} libraries of macOS, {bad} in both")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
