#!/bin/bash
# Two classes of the same name in two libraries (doc/nexttoonz_core_noqt.md,
# 8.65, known issue 84): every shared library of a build directory that
# exports the type information (_ZTI) or virtual table (_ZTV) of a class.
# A class without a key function (all of it in a header) has a weak copy in
# every library that uses it, all the same, and the dynamic linker makes one
# of them; that is fine. It fails when a name has a strong definition (a key
# function: the class is defined in that library) and another library
# defines it too, or, on Linux, when the copies differ in size: then they are
# two different classes, and which one a program uses depends on the order
# of its libraries (tnzcore's and toonzlib's ImageBuilder, issue 84).
#
#   check_typeinfo.sh <build dir>
#
# macOS's nm tells strong from weak but gives no sizes, so there the size
# rule is not checked.
set -euo pipefail

build=$1
list=$(mktemp)
trap 'rm -f "$list"' EXIT

if [ "$(uname)" = Darwin ]; then
  find "$build" -name 'lib*.dylib' -not -path '*/_deps/*' -not -path '*.app/*' |
  sort | while read -r lib; do
    # "<address> (<section>) [weak ]external __ZTI..." -> "name lib bind -"
    nm -m "$lib" 2>/dev/null |
      awk -v L="$(basename "$lib")" '
        $NF ~ /^__ZT[IV]/ && $(NF-1) == "external" {
          print substr($NF, 2), L, ($(NF-2) == "weak" ? "WEAK" : "GLOBAL"), "-"
        }'
  done
else
  find "$build" -name 'lib*.so' -not -path '*/_deps/*' | sort | while read -r lib; do
    readelf -sW --dyn-syms "$lib" 2>/dev/null |
      awk -v L="$(basename "$lib")" '
        $7 != "UND" && $8 ~ /^_ZT[IV]/ { print $8, L, $5, $3 }'
  done
fi | sort -u > "$list"

problems=$(awk '
  { libs[$1] = libs[$1] " " $2 ":" $3 (($4 == "-") ? "" : "/" $4)
    n[$1]++
    if ($3 == "GLOBAL") strong[$1] = 1
    if ($4 != "-") { if (!($1 in size)) size[$1] = $4; else if (size[$1] != $4) differ[$1] = 1 } }
  END {
    for (s in n)
      if (n[s] > 1 && (s in strong || s in differ)) print s ":" libs[s]
  }' "$list" | sort)

if [ -n "$problems" ]; then
  echo "classes of the same name in more than one library (known issue 84):" >&2
  echo "$problems" | while read -r line; do
    name=${line%%:*}
    echo "  $(echo "$name" | c++filt) ->${line#*:}" >&2
  done
  exit 1
fi
echo "ok: $(awk '{print $1}' "$list" | sort -u | wc -l | tr -d ' ') type infos and virtual tables, no class in two libraries"
