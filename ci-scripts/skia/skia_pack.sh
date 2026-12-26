#!/usr/bin/env bash
# Fetches the prebuilt Skia of JetBrains skia-pack for macOS (or the iPad
# and its simulator), checks its SHA-256 and unpacks it. Configure the tree with -DWITH_SKIA=ON
# -DNEXTTOONZ_SKIA_PACK_DIR=<the directory this prints on its last line>.
#
# This is the way macOS gets Skia (doc/nexttoonz_phase1_skia.md, sections 1
# and 7): no build, static libskia.a with RTTI, no OpenGL. The golden
# baselines of the vector scenes were rendered with the x64 package below.
#
# Usage: skia_pack.sh <arm64|x64|iosSim-x64|iosSim-arm64|ios-arm64> <directory>
#   iosSim-x64 is for the iPad simulator on an Intel Mac (the demo shell,
#   tools/ios/run_demo.sh, and tests/unit/tnzcore/run_ios_noqt.sh), iosSim-arm64
#   for the one on Apple Silicon, ios-arm64 for a real iPad.
#   On a developer's machine <directory> is
#   local/cache/skia-pack/<release>/<arch>, where every worktree finds it
#   (tools/setup/skia_pack_dir.sh, which prints the whole command).
#   The zip is kept in <directory> and downloaded only when missing, so CI
#   caches <directory> (keyed on this file and tools/setup/versions.env). The zip is checked against the
#   pinned SHA-256 every time, cached or not.

set -euo pipefail

if [ $# -ne 2 ]; then
    echo "usage: $0 <arm64|x64|iosSim-x64|iosSim-arm64|ios-arm64> <directory>" >&2
    exit 2
fi
arch="$1"
dir="$2"

# The release and the digests of its assets are pinned in
# tools/setup/versions.env, with the other versions.
. "$(cd "$(dirname "$0")/../../tools/setup" && pwd)/versions.env"
release=$skia_release
case "$arch" in
    x64)   sha256=$skia_sha256_x64
           name="Skia-$release-macos-Release-x64" ;;
    arm64) sha256=$skia_sha256_arm64
           name="Skia-$release-macos-Release-arm64" ;;
    iosSim-x64)
           sha256=$skia_sha256_iosSim_x64
           name="Skia-$release-iosSim-Release-x64" ;;
    iosSim-arm64)
           sha256=$skia_sha256_iosSim_arm64
           name="Skia-$release-iosSim-Release-arm64" ;;
    ios-arm64)
           sha256=$skia_sha256_ios_arm64
           name="Skia-$release-ios-Release-arm64" ;;
    *) echo "unknown arch '$arch' (arm64, x64, iosSim-x64, iosSim-arm64 or ios-arm64)" >&2; exit 2 ;;
esac
url="https://github.com/JetBrains/skia-pack/releases/download/$release/$name.zip"

mkdir -p "$dir"
zip="$dir/$name.zip"
if [ ! -f "$zip" ]; then
    curl -fsSL --retry 3 -o "$zip.part" "$url"
    mv "$zip.part" "$zip"
fi
echo "$sha256  $zip" | shasum -a 256 -c -

unpacked="$dir/$name"
if [ ! -f "$unpacked/.unpacked" ]; then
    rm -rf "$unpacked"
    # Only libskia.a is linked; the other twenty-odd libraries of the
    # package (icu, harfbuzz, skottie...) are left in the zip.
    unzip -q "$zip" -x 'out/*' -d "$unpacked"
    unzip -q "$zip" 'out/*/libskia.a' -d "$unpacked"
    touch "$unpacked/.unpacked"
fi
ls "$unpacked"/out/*/libskia.a >/dev/null
echo "$unpacked"
