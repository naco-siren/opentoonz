#!/bin/bash
# Builds a GoogleTest binary for iPadOS with Xcode's clang and, for the
# simulator, runs it there. The tree has no CMake build for iPadOS yet; this
# is how the parts that already build for it are tested.
#
#   ios_gtest.sh <simulator|device> <googletest source dir> <work dir> <name> \
#       -- <compiler arguments: flags, sources, libraries>
#
# "simulator" builds for the architecture of this Mac and runs the binary
# with `xcrun simctl spawn` on the simulator named by NEXTTOONZ_IOS_SIMULATOR
# (a name or UDID), by default our own, "NextToonz iPad", made if it is not
# there, on the Mac that NEXTTOONZ_IOS_HOST names, by default not this one
# (../../tools/ios/simulator.sh): a path that a test has compiled in is to
# begin with the $ios_data of ios_data_root there. "device" builds for arm64 and
# stops after linking: running on a real iPad needs an app bundle and code
# signing. If the script had to boot the simulator, it shuts it down again;
# one that was already running is left as it was.
#
# <googletest source dir> can be _deps/googletest-src of a build directory
# that fetched GoogleTest.
#
# NEXTTOONZ_IOS_STEP: "build" stops after linking, "run" runs what that has
# built (tools/ios/run_all.sh: the simulator has its hours).
#
# With NEXTTOONZ_GTEST_OWN_MAIN set the sources have a main() of their own
# and GoogleTest's is left out.
set -euo pipefail

mode=$1
gtest=$2
work=$3
name=$4
shift 4
[ "${1:-}" = "--" ] && shift

case "$mode" in
  simulator) sdk=iphonesimulator; arch=$(uname -m); min=-mios-simulator-version-min=15.0 ;;
  device)    sdk=iphoneos;        arch=arm64;       min=-miphoneos-version-min=15.0 ;;
  *) echo "first argument must be simulator or device" >&2; exit 2 ;;
esac

objects=$work/$mode
mkdir -p "$objects"
cxx=(xcrun --sdk "$sdk" clang++ -arch "$arch" "$min" -std=c++17 -O2 -DNDEBUG)

binary=$work/${name}_$mode
if [ "${NEXTTOONZ_IOS_STEP:-}" != run ]; then
if [ ! -f "$objects/gtest-all.o" ]; then
  "${cxx[@]}" -I"$gtest/googletest/include" -I"$gtest/googletest" \
      -c "$gtest/googletest/src/gtest-all.cc" -o "$objects/gtest-all.o"
  "${cxx[@]}" -I"$gtest/googletest/include" \
      -c "$gtest/googletest/src/gtest_main.cc" -o "$objects/gtest_main.o"
fi

"${cxx[@]}" -I"$gtest/googletest/include" "$@" \
    "$objects/gtest-all.o" \
    $([ -n "${NEXTTOONZ_GTEST_OWN_MAIN:-}" ] || echo "$objects/gtest_main.o") \
    -o "$binary"
echo "built $binary"
[ "${NEXTTOONZ_IOS_STEP:-}" != build ] || exit 0
fi

if [ "$mode" = simulator ]; then
  # our own simulator, shut down afterwards only if it was off
  . "$(dirname "$0")/../../tools/ios/simulator.sh"
  trap ios_simulator_done EXIT
  ios_put "$binary"
  ios_simulator_boot
  status=0
  ios_on xcrun simctl spawn "$ios_device" "$ios_put_at" || status=$?
  exit $status
fi
