#!/bin/bash
# The core links neither Qt nor OpenGL, in the default build too (steps 17.1f
# and 20g of doc/nexttoonz_core_noqt.md, decisions Q17-B and Q20): not Qt, not
# the desktop's OpenGL, GLU or GLEW, and none of the libraries above the core,
# which have them (tnzqt, tnzscanner, tnzglview, toonzglview, tnzglcanvas,
# tnzstdfxgl and up). What it needs of them the programs install
# (TnzQt::installServices(), TGLView::install()...).
#
#   ci-scripts/check_core_links.sh <build dir>
#   ci-scripts/check_core_links.sh --product <program or library>...
#
# The second form is for the products of the native shells, which are the core
# and the shell in one: the iPad demo today (tools/ios/run_demo.sh calls it),
# the AppKit and the UIKit programs when they are there (step 11 of
# doc/nexttoonz_phase3_canvas.md). OpenGL ES counts as OpenGL.
#
# The tools (tnztools) are of the core since the split of
# doc/nexttoonz_native_shell_tools.md. What of them is made of Qt (tnztoolsqt:
# the option bars, the type tool) draws without OpenGL too, so it links nothing
# that has it and uses nothing of the desktop OpenGL drawing (step 7 of
# doc/nexttoonz_phase3_canvas.md).
#
# Windows's tnzcore, toonzlib and image still link Qt (known issue 103).
set -eu

# What a program or library links itself: otool -L on macOS (without its own
# name), the NEEDED entries on Linux (ldd would also list what others bring).
links() {
    if [ "$(uname)" = Darwin ]; then
        local own
        own=$(otool -D "$1" | tail -n +2)
        otool -L "$1" | tail -n +2 | grep -vF "${own:-no name of its own}" || true
    else
        readelf -d "$1" | grep NEEDED || true
    fi
}

# And what it leaves to others: a shared library on Linux links with
# undefined symbols. Qt's classes (a Q and a capital; not our own names that
# only have one in them) and OpenGL's functions.
undefined() {
    { nm -D -u "$1" 2>/dev/null || nm -u "$1"; } |
        sed -E 's/^ *U +//; s/^ +//; s/@.*$//; s/^__Z/_Z/' | c++filt
}

frameworks='Qt[A-Za-z]*\.framework|libQt|OpenGL(ES)?\.framework|GLUT\.framework|libGL\.|libGLU|libGLEW|libGLX|libglut|libOpenGL'
symbols='^(non-virtual thunk to |vtable for |typeinfo for |typeinfo name for )?Q[A-Z][A-Za-z]*(::|$)|^q(t_|Register|Warning|Debug|Fatal)|^_?(gl[A-Z]|glu[A-Z]|glew)'
bad=0

if [ "$1" = --product ]; then
    shift
    for file in "$@"; do
        [ -f "$file" ] || { echo "no $file" >&2; exit 1; }
        if links "$file" | grep -E "$frameworks"; then
            echo "$file links Qt or OpenGL (above)" >&2
            bad=1
        fi
        if undefined "$file" | grep -E "$symbols"; then
            echo "$file uses Qt or OpenGL (above)" >&2
            bad=1
        fi
    done
    [ "$bad" = 0 ] || exit 1
    echo "ok: $# native products, no Qt, no OpenGL"
    exit 0
fi

build=$1
core="tnzcore tnzcanvas tnzskia tnzbase tnzext toonzlib image sound colorfx
      tnzstdfx nexttoonzengine tnzfxplugins tnztools"
above='tnzqt|tnzscanner|tnzglview|toonzglview|tnzglcanvas|tnzstdfxgl|toonzqt|toonzscript|tnztoolsqt|tfarm|ffmpegio'
checked=0
for name in $core; do
    lib=$(find "$build" \( -name "lib$name.dylib" -o -name "lib$name.so" \) \
        -type f | head -1)
    if [ -z "$lib" ]; then
        # tnzskia is built with WITH_SKIA only
        [ "$name" = tnzskia ] && continue
        echo "no lib$name in $build" >&2
        bad=1
        continue
    fi
    if links "$lib" | grep -E "$frameworks|lib($above)\."; then
        echo "lib$name links Qt, OpenGL or a library above the core (above)" >&2
        bad=1
    fi
    if undefined "$lib" | grep -E "$symbols"; then
        echo "lib$name uses Qt or OpenGL (above)" >&2
        bad=1
    fi
    checked=$((checked + 1))
done

# (not in a build of the core alone)
tools=$(find "$build" \( -name "libtnztoolsqt.dylib" -o -name "libtnztoolsqt.so" \) \
    -type f | head -1)
gl='OpenGL(ES)?\.framework|GLUT\.framework|libQt5OpenGL|libGL\.|libGLU|libGLEW|libGLX|libglut|libOpenGL|lib(tnzglview|toonzglview|tnzglcanvas|tnzstdfxgl)\.'
if [ -n "$tools" ]; then
    if links "$tools" | grep -E "$gl"; then
        echo "libtnztoolsqt links OpenGL (above)" >&2
        bad=1
    fi
    if undefined "$tools" |
        grep -E '^_?(t?gl[A-Z]|glu[A-Z]|glew)|(^| )(QGL|QOpenGL|TOfflineGL|TGl|TGL)'; then
        echo "libtnztoolsqt uses OpenGL (above)" >&2
        bad=1
    fi
fi
[ "$bad" = 0 ] || exit 1
echo "ok: $checked core libraries, no Qt, no OpenGL${tools:+; the Qt side of the tools, no OpenGL}"
