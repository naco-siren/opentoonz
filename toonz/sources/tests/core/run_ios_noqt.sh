#!/bin/bash
# Builds the part of the core that is off Qt, with the core tests that need
# no more, for iPadOS and, for the simulator, runs them (see ../ios_gtest.sh).
# The core itself, with its third-party code from the tree, is compiled by
# ios_core.sh (since step 14.1 of doc/nexttoonz_core_noqt.md, shared with
# the iPad demo shell, tools/ios/run_demo.sh); the tests are the
# NEXTTOONZ_CORE_NOQT_TEST_SOURCES of tests/CMakeLists.txt, as the
# WITH_QT=OFF build has them.
#
#   run_ios_noqt.sh <simulator|device> <googletest source dir> <work dir> \
#       <skia dir>
#
# <skia dir> is an unpacked JetBrains skia-pack archive for the matching
# target (iosSim-Release-x64 on an Intel Mac, iosSim-Release-arm64 on Apple
# Silicon, ios-Release-arm64 for a real iPad; ci-scripts/skia/skia_pack.sh).
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
sources=$(cd "$here/../.." && pwd)
mode=$1
gtest=$2
work=$3
skia=$4

. "$here/ios_core.sh" "$mode" "$work" "$skia"

tests=()
while read -r f; do tests+=("${f/\$\{CMAKE_CURRENT_SOURCE_DIR\}/$sources/tests}"); done \
  < <(ios_cmake_list "$sources/tests/CMakeLists.txt" NEXTTOONZ_CORE_NOQT_TEST_SOURCES)

exec "$here/../ios_gtest.sh" "$mode" "$gtest" "$work" nexttoonz_core_noqt_tests -- \
    "${ios_core_flags[@]}" \
    -DNEXTTOONZ_FIXTURE_DIR="\"$sources/tests/fixtures/reference_project\"" \
    -DNEXTTOONZ_CORE_DATA_DIR="\"$sources/tests/core/data\"" \
    -DNEXTTOONZ_STUFF_DIR="\"$sources/../../stuff\"" \
    "${tests[@]}" "${ios_core_objects[@]}" "${ios_core_libs[@]}"
