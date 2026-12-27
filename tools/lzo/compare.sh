#!/bin/bash
# Our LZO streams against the LZO library's (a developer's machine only: the
# library is under the GPL; the program is not part of any build or package).
#
#   tools/lzo/compare.sh [seconds]
#
# Needs the library: Homebrew's lzo, or liblzo2-dev.
set -e
root=$(cd "$(dirname "$0")/../.." && pwd)
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
system=LINUX
[ "$(uname)" != Darwin ] || system=MACOSX
prefix=$(brew --prefix lzo 2>/dev/null || true)
"${CXX:-c++}" -std=c++17 -O2 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -D$system \
  -I"$root/core/tnzcore/include" ${prefix:+-I"$prefix/include" -L"$prefix/lib"} \
  "$root/tools/lzo/compare_lzo.cpp" "$root/core/tnzcore/trasterimage/tlzo.cpp" -llzo2 -o "$out/compare_lzo"
cd "$out"
"$out/compare_lzo" "${1:-20}" || { [ ! -f failed.bin ] || cp failed.bin "${TMPDIR:-/tmp}/lzo_failed.bin"; exit 1; }
