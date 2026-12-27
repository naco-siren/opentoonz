#!/usr/bin/env bash
# The sources of libmypaint, which the iPad's program compiles in
# (tests/unit/tnzcore/ios_core.sh). Prints their directory on the last line.
#
#   libmypaint_src.sh                   where they are in the machine-local
#                                       cache; downloads nothing, ends with 1
#                                       and says how to get them when they are
#                                       not there
#   libmypaint_src.sh --fetch [<dir>]   fetches the release's archive (0.5 MB,
#                                       from GitHub) into <dir>, by default
#                                       that place in the cache, unless it is
#                                       there, and unpacks it
#
# The version and the SHA-256 are pinned in tools/setup/versions.env. The
# archive is checked every time, fetched or not, and unpacked again when the
# pin has changed. Nothing of it is run: neither its configure script nor its
# generator; ios_core.sh lists the C files it compiles and has a config.h of
# its own. The cache is $NEXTTOONZ_LOCAL/cache, or local/cache next to git's
# common directory, which every worktree shares.
set -euo pipefail

root=$(cd "$(dirname "$0")/../.." && pwd)
. "$root/tools/setup/versions.env"
local_root=${NEXTTOONZ_LOCAL:-}
if [ -z "$local_root" ]; then
    # a checkout without git (an archive) has its own local/
    common=$(git -C "$root" rev-parse --path-format=absolute --git-common-dir 2>/dev/null) || common=$root/.git
    local_root=$(dirname "$common")/local
fi
name=libmypaint-$libmypaint_version
# the C files of thirdparty/libmypaint/embedded/CMakeLists.txt with the
# headers they include
files="helpers.c mypaint-brush.c mypaint-brush-settings.c mypaint-mapping.c
       mypaint-rectangle.c mypaint-surface.c rng-double.c
       brushsettings-gen.h helpers.h mypaint-brush.h mypaint-brush-settings.h
       mypaint-brush-settings-gen.h mypaint-config.h mypaint-glib-compat.h
       mypaint-mapping.h mypaint-rectangle.h mypaint-surface.h rng-double.h"
dir=$local_root/cache/libmypaint
fetch=0
case "${1:-}" in
    "") ;;
    --fetch) fetch=1; dir=${2:-$dir} ;;
    *) echo "usage: $0 [--fetch [<directory>]]" >&2; exit 2 ;;
esac
if [ $fetch = 0 ] && [ -n "${NEXTTOONZ_LIBMYPAINT_ARCHIVE_DIR:-}" ]; then
    dir=$NEXTTOONZ_LIBMYPAINT_ARCHIVE_DIR  # (CI's, which has no such cache)
fi
archive=$dir/$name.tar.xz

if [ ! -f "$archive" ]; then
    if [ $fetch = 0 ]; then
        {
            echo "no $name in $dir"
            echo "this command fetches it there (a download from GitHub, 0.5 MB):"
            printf '  %q --fetch\n' "$root/tools/mypaint/libmypaint_src.sh"
        } >&2
        exit 1
    fi
    mkdir -p "$dir"
    curl -fsSL --retry 3 -o "$archive.part" \
        "https://github.com/mypaint/libmypaint/releases/download/v$libmypaint_version/$name.tar.xz"
    mv "$archive.part" "$archive"
fi
if ! echo "$libmypaint_sha256  $archive" | shasum -a 256 -c - >&2; then
    echo "$archive is not the pinned one; it is left there to be looked at, nothing is unpacked" >&2
    exit 1
fi

unpacked=$dir/$name-src
stamp=$(echo "$libmypaint_sha256" $files)
if [ "$(cat "$unpacked/.stamp" 2>/dev/null)" != "$stamp" ]; then
    new=$unpacked.$$
    mkdir "$new"
    # What is compiled and its licence; not configure and its config.h, which
    # an #include in these files would find before ours.
    tar -xJf "$archive" -C "$new" "$name/COPYING" "$name/glib/mypaint-brush.c" \
        "$name/fastapprox" $(for f in $files; do echo "$name/$f"; done)
    echo "$stamp" > "$new/.stamp"
    rm -rf "$unpacked"
    mv "$new" "$unpacked"
fi
[ -f "$unpacked/$name/mypaint-brush.c" ]
echo "$unpacked/$name"
