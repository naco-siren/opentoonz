#!/usr/bin/env bash
# Configures, builds and tests the core without Qt (WITH_QT=OFF; see
# doc/nexttoonz_core_noqt.md and tests/README.md), checks that
# nothing in that build reached Qt, and, given a GoogleTest source tree,
# runs the core tests in the iPad simulator as well.
#
# Usage: noqt_test.sh <preset> <googletest source dir or -> \
#            <iOS skia dir or -> [cmake args...]
#   Run from the repository root. The preset (CMakePresets.json) is one without
#   Qt, such as noqt or ci-macos-noqt; the build is in build/<preset>. The third-party libraries the full build
#   needs must be installed (the configuration still finds them), but not Qt.
#   "-" for the GoogleTest sources skips the iPad simulator. The iOS skia dir
#   is an unpacked skia-pack for the simulator (ci-scripts/skia/skia_pack.sh
#   iosSim-x64): since step 8d the core draws vector images with Skia there
#   too.
#   With NEXTTOONZ_CTEST_JUNIT set, ctest also writes a JUnit report there.

set -euo pipefail

if [ $# -lt 3 ]; then
    echo "usage: $0 <preset> <googletest source dir or -> <iOS skia dir or -> [cmake args...]" >&2
    exit 2
fi
preset="$1"
build="build/$preset"
gtest_src="$2"
ios_skia="$3"
shift 3
root="$(pwd)"

cmake --preset "$preset" -DWITH_QT=OFF "$@"
cmake --build "$build"

echo "--- nothing reached Qt"
# The compile commands name no Qt directory or macro...
if grep -qiE 'qt5|qt@5|/qt6|QT_[A-Z]+_LIB' "$build/compile_commands.json"; then
    echo "compile_commands.json mentions Qt" >&2
    exit 1
fi
# ...no object file depends on a Qt header, wherever it was found (a Qt in a
# default include directory would not show in the compile commands)...
if ninja -C "$build" -t deps | grep -E '/Qt[A-Za-z]*\.framework/|/qt5/|/qt6/|/include/Qt[A-Z][A-Za-z]*/'; then
    echo "a source of the no-Qt build includes a Qt header" >&2
    exit 1
fi
# ...and no library of it links Qt.
libs=$(find "$build" \( -name 'libtnz*.dylib' -o -name 'libtnz*.so' \
    -o -name 'libcolorfx.*' -o -name 'libimage.*' -o -name 'libsound.*' \
    -o -name 'libtoonzlib.*' -o -name 'libnexttoonzengine.*' \) -type f)
for lib in $libs; do
    if { otool -L "$lib" 2>/dev/null || ldd "$lib"; } | grep -E 'Qt[A-Za-z]*\.framework|libQt'; then
        echo "$lib links Qt" >&2
        exit 1
    fi
done
echo "ok: $(echo $libs | wc -w | tr -d ' ') libraries, no Qt"

echo "--- what a native shell links has no Qt and no OpenGL"
# the core and the tools with what they bring, by the program of the tools'
# tests, which stands for the shells that are not there; on macOS the AppKit
# program itself
"$root/ci-scripts/check_core_links.sh" "$build"
"$root/ci-scripts/check_core_links.sh" --product \
    "$(find "$build" -name nexttoonz_tools_tests -type f | head -1)"
if [ "$(uname)" = Darwin ]; then
    "$root/ci-scripts/check_core_links.sh" --product \
        "$(find "$build" -name NextToonzNative.app -type d | head -1)"
fi

echo "--- nothing starts a process"
# The core starts no processes (D10, rule 2; step 13f of
# doc/nexttoonz_core_noqt.md): no library of the build without Qt, and not
# the iPad test program below, refers to a function that does. macOS's nm
# writes a leading underscore, Linux's a version (system@GLIBC_2.2.5).
# Nothing is exempt; an exemption would be listed here, with its reason.
spawn='posix_spawnp?|fork|vfork|execl|execle|execlp|execv|execve|execvp|execvpe|execvP|system|popen'
starts_processes() {
    { nm -D -u "$1" 2>/dev/null || nm -u "$1"; } |
        sed -E 's/^ *U +//; s/^ +//; s/@.*$//; s/^_//' | grep -xE "$spawn"
}
for lib in $libs; do
    if found=$(starts_processes "$lib"); then
        echo "$lib can start a process:" $found >&2
        exit 1
    fi
done
echo "ok: no library starts a process"

echo "--- no class in two libraries"
# The type information and virtual tables the libraries export: one class
# per name (known issue 84; on macOS without the size rule, see the script).
"$root/ci-scripts/noqt/check_typeinfo.sh" "$build"

echo "--- tests"
(cd "$build" && ctest --output-on-failure --no-tests=error --timeout 300 \
    ${NEXTTOONZ_CTEST_JUNIT:+--output-junit "$NEXTTOONZ_CTEST_JUNIT"})

if [ "$gtest_src" != "-" ]; then
    if [ "$ios_skia" = "-" ]; then
        echo "the iPad simulator needs the iOS skia dir" >&2
        exit 2
    fi
    echo "--- the core tests in the iPad simulator"
    NEXTTOONZ_BOOST_INCLUDE=$(sed -n 's/^Boost_INCLUDE_DIR:PATH=//p' "$build/CMakeCache.txt") \
        "$root/tests/unit/tnzcore/run_ios_noqt.sh" simulator "$gtest_src" "$build/ios" "$ios_skia"
    # the iPad program holds the core, statically
    if found=$(starts_processes "$build/ios/nexttoonz_core_noqt_tests_simulator"); then
        echo "the iPad test program can start a process:" $found >&2
        exit 1
    fi
    echo "ok: the iPad test program starts no process"
fi
