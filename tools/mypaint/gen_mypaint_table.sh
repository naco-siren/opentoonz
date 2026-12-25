#!/bin/bash
# Writes the MyPaint settings table of the builds without libmypaint (the
# iPad; decision Q18-F of doc/nexttoonz_core_noqt.md, provisionally (b):
# libmypaint is not downloaded for the iPad) from the libmypaint installed
# here, which pkg-config finds (Homebrew's on macOS):
#
#   toonz/sources/include/toonz/mypaint_table_enums.h   the enums
#   toonz/sources/include/toonz/mypaint_table.inc       the rows
#
# Run it again when the desktop's libmypaint changes; the desktop test
# MyPaintTable.* (tests/unit/toonzlib/test_mypaint_table.cpp) fails until then.
#
#   tools/mypaint/gen_mypaint_table.sh <work dir>
set -euo pipefail
work=${1:?usage: $0 <work dir>}
here=$(cd "$(dirname "$0")" && pwd)
out=$here/../../toonz/sources/include/toonz
version=$(pkg-config --modversion libmypaint)
mkdir -p "$work"
cc -std=c99 -o "$work/gen_mypaint_table" "$here/gen_mypaint_table.c" \
    $(pkg-config --cflags --libs libmypaint)
"$work/gen_mypaint_table" enums "$version" > "$out/mypaint_table_enums.h"
"$work/gen_mypaint_table" rows "$version" > "$out/mypaint_table.inc"
echo "libmypaint $version: $out/mypaint_table_enums.h, $out/mypaint_table.inc"
