#!/usr/bin/env bash
# Prints the directory of the unpacked skia-pack for <arch> in the
# machine-local cache that every worktree shares: the packages
# toonz/cmake/NextToonzLocal.cmake finds for macOS, and those for the iPad
# and its simulator. Ends with 1, and the command that fetches the package
# into that place on stderr, when it is not there. Downloads nothing.
#
# Usage: skia_pack_dir.sh <x64|arm64|iosSim-x64|iosSim-arm64|ios-arm64>
#
# The local root is $NEXTTOONZ_LOCAL, or local/ next to git's common
# directory; the release is tools/setup/versions.env's.
set -euo pipefail

arch=${1:-}
case "$arch" in
    x64|arm64)                name=macos-Release-$arch ;;
    iosSim-x64|iosSim-arm64)  name=iosSim-Release-${arch#iosSim-} ;;
    ios-arm64)                name=ios-Release-arm64 ;;
    *) echo "usage: $0 <x64|arm64|iosSim-x64|iosSim-arm64|ios-arm64>" >&2; exit 2 ;;
esac
root=$(cd "$(dirname "$0")/../.." && pwd)
. "$root/tools/setup/versions.env"
local_root=${NEXTTOONZ_LOCAL:-}
if [ -z "$local_root" ]; then
    # a checkout without git (an archive) has its own local/
    common=$(git -C "$root" rev-parse --path-format=absolute --git-common-dir 2>/dev/null) || common=$root/.git
    local_root=$(dirname "$common")/local
fi
release_dir=$local_root/cache/skia-pack/$skia_release

# skia_pack.sh's layout, then the one made by hand before layout step 0
for d in "$release_dir/$arch/Skia-$skia_release-$name" "$release_dir/$name"; do
    if ls "$d"/out/*/libskia.a >/dev/null 2>&1; then
        echo "$d"
        exit 0
    fi
done
{
    echo "no Skia package for $arch in $release_dir"
    echo "this command fetches it there (a download from GitHub, 30 to 60 MB):"
    printf '  %q %q %q\n' "$root/ci-scripts/skia/skia_pack.sh" "$arch" "$release_dir/$arch"
} >&2
exit 1
