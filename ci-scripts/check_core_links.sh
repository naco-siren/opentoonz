#!/bin/bash
# The core links neither Qt nor OpenGL, in the default build too (steps 17.1f
# and 20g of doc/nexttoonz_core_noqt.md, decisions Q17-B and Q20): not Qt, not
# the desktop's OpenGL, GLU or GLEW, and none of the libraries above the core,
# which have them (tnzqt, tnzscanner, tnzglview, toonzglview, tnzglcanvas,
# tnzstdfxgl and up). What it needs of them the programs install
# (TnzQt::installServices(), TGLView::install()...).
#
#   ci-scripts/check_core_links.sh <build dir>
#
# Windows's tnzcore, toonzlib and image still link Qt (known issue 103).
set -eu
build=$1
core="tnzcore tnzcanvas tnzskia tnzbase tnzext toonzlib image sound colorfx
      tnzstdfx nexttoonzengine tnzfxplugins"
above='tnzqt|tnzscanner|tnzglview|toonzglview|tnzglcanvas|tnzstdfxgl|toonzqt|toonzscript|tnztools|tfarm|ffmpegio'
bad=0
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
    # What it links itself: otool -L on macOS (without its own name), the
    # NEEDED entries on Linux (ldd would also list what others bring).
    if [ "$(uname)" = Darwin ]; then
        links=$(otool -L "$lib" | tail -n +3)
    else
        links=$(readelf -d "$lib" | grep NEEDED || true)
    fi
    if echo "$links" | grep -E "Qt[A-Za-z]*\.framework|libQt|OpenGL\.framework|libGL\.|libGLU|libGLEW|libGLX|libOpenGL|lib($above)\."; then
        echo "lib$name links Qt, OpenGL or a library above the core (above)" >&2
        bad=1
    fi
    # And what it leaves to others: a shared library on Linux links with
    # undefined symbols. Qt's classes (a Q and a capital; not our own names
    # that only have one in them) and OpenGL's functions.
    undefined=$( { nm -D -u "$lib" 2>/dev/null || nm -u "$lib"; } |
        sed -E 's/^ *U +//; s/^ +//; s/@.*$//; s/^__Z/_Z/' | c++filt)
    if echo "$undefined" | grep -E '^(non-virtual thunk to |vtable for |typeinfo for |typeinfo name for )?Q[A-Z][A-Za-z]*(::|$)|^q(t_|Register|Warning|Debug|Fatal)|^_?(gl[A-Z]|glu[A-Z]|glew)'; then
        echo "lib$name uses Qt or OpenGL (above)" >&2
        bad=1
    fi
    checked=$((checked + 1))
done
[ "$bad" = 0 ] || exit 1
echo "ok: $checked core libraries, no Qt, no OpenGL"
