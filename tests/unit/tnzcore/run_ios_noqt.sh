#!/bin/bash
# Builds the part of the core that is off Qt, with the core tests that need
# no more, for iPadOS and, for the simulator, runs them (see ../../ios/ios_gtest.sh).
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
# Silicon, ios-Release-arm64 for a real iPad; ci-scripts/skia/skia_pack.sh),
# or "-" for the one in the machine-local cache (tools/setup/skia_pack_dir.sh).
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
. "$here/../../../tools/macos/quietly.sh"
sources=$(cd "$here/../../../toonz/sources" && pwd)
testsroot=$(cd "$here/../.." && pwd)
mode=$1
gtest=$2
work=$3
skia=$4

# First everything is compiled, then the simulator's Mac is ours until all is
# run: its folder is one for all worktrees.
if [ "$mode" = simulator ] && [ -z "${NEXTTOONZ_IOS_STEP:-}" ]; then
  NEXTTOONZ_IOS_STEP=build "$0" "$@"
  . "$testsroot/../tools/ios/simulator.sh"
  trap ios_simulator_done EXIT
  ios_simulator_boot
  NEXTTOONZ_IOS_STEP=run NT_IOS_TURN=1 "$0" "$@"
  exit
fi

if [ "$skia" = - ]; then
  skia=$("$testsroot/../tools/setup/skia_pack_dir.sh" "$(
      [ "$mode" = device ] && echo ios-arm64 ||
      { [ "$(uname -m)" = x86_64 ] && echo iosSim-x64 || echo iosSim-arm64; })")
fi

. "$here/ios_core.sh" "$mode" "$work" "$skia"

# where the tests find their data when they run
ios_data=$(cd "$testsroot/.." && pwd)
if [ "$mode" = simulator ]; then
  . "$testsroot/../tools/ios/simulator.sh"
  ios_data_root
fi

tests=()
while read -r f; do tests+=("${f/\$\{CMAKE_CURRENT_SOURCE_DIR\}/$testsroot}"); done \
  < <(ios_cmake_list "$testsroot/CMakeLists.txt" NEXTTOONZ_CORE_NOQT_TEST_SOURCES)

"$here/../../ios/ios_gtest.sh" "$mode" "$gtest" "$work" nexttoonz_core_noqt_tests -- \
    "${ios_core_flags[@]}" \
    -DNEXTTOONZ_FIXTURE_DIR="\"$ios_data/tests/fixtures/reference_project\"" \
    -DNEXTTOONZ_CORE_DATA_DIR="\"$ios_data/tests/unit/tnzcore/data\"" \
    -DNEXTTOONZ_STUFF_DIR="\"$ios_data/stuff\"" \
    "${tests[@]}" "${ios_core_objects[@]}" "${ios_core_libs[@]}"

# Since step 19h stdfx's tests and the engine's, as the WITH_QT=OFF build has
# them (tests/unit/fx_noqt, tests/unit/engine), each with its own main(): on an Intel
# Mac the simulator is held to the same pinned pixels as macOS.
tests=$testsroot
export NEXTTOONZ_GTEST_OWN_MAIN=1
"$here/../../ios/ios_gtest.sh" "$mode" "$gtest" "$work" nexttoonz_fx_noqt_tests -- \
    "${ios_core_flags[@]}" -DNEXTTOONZ_FX_TESTS -I"$tests/unit/toonzlib" \
    -DNEXTTOONZ_FIXTURE_DIR="\"$ios_data/tests/fixtures/reference_project\"" \
    -DNEXTTOONZ_STUFF_DIR="\"$ios_data/stuff\"" \
    -DNEXTTOONZ_TOONZLIB_DATA_DIR="\"$ios_data/tests/unit/fx/data\"" \
    "$tests/unit/toonzlib_noqt/toonzlib_noqt_test_main.cpp" \
    "$tests/unit/fx/test_fx_pins.cpp" "$tests/unit/fx/test_fx_placeholders.cpp" \
    "$tests/unit/fx_noqt/test_without_service_noqt.cpp" \
    "${ios_core_objects[@]}" "${ios_core_libs[@]}"
# The tools (tests/unit/tnztools), held to the same record of what they draw.
"$here/../../ios/ios_gtest.sh" "$mode" "$gtest" "$work" nexttoonz_tools_tests -- \
    "${ios_core_flags[@]}" -I"$tests/unit/toonzlib" -I"$ios_core/tnztools" \
    -DNEXTTOONZ_FIXTURE_DIR="\"$ios_data/tests/fixtures/reference_project\"" \
    -DNEXTTOONZ_STUFF_DIR="\"$ios_data/stuff\"" \
    -DNEXTTOONZ_TOONZLIB_DATA_DIR="\"$ios_data/tests/unit/tnztools/data\"" \
    "$tests/unit/toonzlib_noqt/toonzlib_noqt_test_main.cpp" \
    "$tests"/unit/tnztools/{test_tool_records,test_tool_services,test_tool_raster,test_mypaint_strokes,test_type_tool}.cpp \
    "${ios_core_objects[@]}" "${ios_core_libs[@]}"
"$here/../../ios/ios_gtest.sh" "$mode" "$gtest" "$work" nexttoonz_engine_tests -- \
    "${ios_core_flags[@]}" \
    -DNEXTTOONZ_FIXTURE_DIR="\"$ios_data/tests/fixtures/reference_project\"" \
    -DNEXTTOONZ_STUFF_DIR="\"$ios_data/stuff\"" \
    -DNEXTTOONZ_GOLDEN_DIR="\"$ios_data/tests/golden/expected\"" \
    -DNEXTTOONZ_ENGINE_DATA_DIR="\"$ios_data/tests/unit/engine/data\"" \
    "$tests"/unit/engine/{engine_test_main,test_engine,test_renderjob,test_renderbuffers,test_scenefile,test_convertjob,test_cleanupjob,test_fx_frames}.cpp \
    "${ios_core_objects[@]}" "${ios_core_libs[@]}"
# The viewer's picture, in tiles and as the demo shell keeps it.
"$here/../../ios/ios_gtest.sh" "$mode" "$gtest" "$work" nexttoonz_viewer_tests -- \
    "${ios_core_flags[@]}" -I"$tests/unit/toonzlib" \
    -DNEXTTOONZ_FIXTURE_DIR="\"$ios_data/tests/fixtures/reference_project\"" \
    -DNEXTTOONZ_STUFF_DIR="\"$ios_data/stuff\"" \
    -DNEXTTOONZ_TOONZLIB_DATA_DIR="\"$ios_data/tests/unit/toonzlib/data\"" \
    "$tests/unit/toonzlib_noqt/toonzlib_noqt_test_main.cpp" \
    "$tests"/unit/toonzlib/{test_viewer_tiles,test_viewer_kept,test_tool_layer}.cpp \
    "${ios_core_objects[@]}" "${ios_core_libs[@]}"
# What the native shells have in common (tests/unit/shell).
"$here/../../ios/ios_gtest.sh" "$mode" "$gtest" "$work" nexttoonz_shell_tests -- \
    "${ios_core_flags[@]}" -fobjc-arc -I"$sources/tnzapple" -framework ImageIO \
    -DNEXTTOONZ_FIXTURE_DIR="\"$ios_data/tests/fixtures/reference_project\"" \
    -DNEXTTOONZ_STUFF_DIR="\"$ios_data/stuff\"" \
    "$tests"/unit/shell/{shell_test_main,test_shell_document,test_shell_viewport,test_shell_tool_options}.cpp \
    "$tests/unit/shell/test_shell_movie.mm" "$sources/tnzapple/ttextservice_apple.cpp" \
    "${ios_core_objects[@]}" "${ios_core_libs[@]}"

# What an iPad shell links, less the shell: no Qt, no OpenGL, no OpenGL ES
# (step 11 of doc/nexttoonz_phase3_canvas.md).
"$testsroot/../ci-scripts/check_core_links.sh" --product \
    "$work"/nexttoonz_{core_noqt,fx_noqt,engine,tools,viewer,shell}_tests_"$mode"
