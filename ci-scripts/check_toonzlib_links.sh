#!/bin/bash
# toonzlib links no OpenGL (step 17.1f of doc/nexttoonz_core_noqt.md,
# decision Q17-B): not tnzglview (tnzcore's and colorfx's OpenGL), not
# toonzglview (toonzlib's own OpenGL, above it), not OpenGL, GLU or GLEW.
# What it drew with OpenGL is installed by the programs (toonz/toonzglview.h);
# a link coming back would undo that.
#
#   ci-scripts/check_toonzlib_links.sh <build dir>
set -eu
build=$1
lib=$(find "$build" \( -name 'libtoonzlib.dylib' -o -name 'libtoonzlib.so' \) \
    -type f | head -1)
if [ -z "$lib" ]; then
    echo "no libtoonzlib in $build" >&2
    exit 1
fi
# What it links itself: otool -L on macOS, the NEEDED entries on Linux (ldd
# would also list what Qt's libraries bring, libGL among them).
if [ "$(uname)" = Darwin ]; then
    links=$(otool -L "$lib" | tail -n +2)
else
    links=$(readelf -d "$lib" | grep NEEDED)
fi
if echo "$links" | grep -E 'tnzglview|toonzglview|OpenGL\.framework|libGL\.|libGLU|libGLEW|libGLX|libOpenGL'; then
    echo "$lib links OpenGL (above)" >&2
    exit 1
fi
echo "ok: $lib links no OpenGL"
