#!/bin/bash
# Everything that is checked in the iPad simulator, in one go: the tests
# (tests/unit/tnzcore/run_ios_noqt.sh), the demo shell started and pictured
# (run_demo.sh), its frames against the desktop's (compare_camstand.sh,
# compare_fx.sh). Compiled here, at low priority; the simulator is on the Mac
# that simulator.sh names, waits there for the full hours and is up once.
#
#   tools/ios/run_all.sh <work dir> [<results of tools/brix/tests.py noqt qt>]
#
# Without the results the frames are not compared, and that counts as failed.
set -uo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
mkdir -p "${1:?usage: $0 <work dir> [<results of the tests>]}"
work=$(cd "$1" && pwd)
desktop=${2:-}
. "$root/tools/macos/quietly.sh"
gtest=$root/build/noqt/_deps/googletest-src
[ -d "$gtest" ] || gtest=$root/build/dev/_deps/googletest-src
failed=
step() {  # step <name> <command>...
  local name=$1 rc; shift
  "$@" > "$work/$name.log" 2>&1; rc=$?
  echo "$name: rc $rc"
  [ $rc = 0 ] || failed="$failed $name"
  return $rc
}

step build-tests env NEXTTOONZ_IOS_STEP=build "$root/tests/unit/tnzcore/run_ios_noqt.sh" simulator "$gtest" "$work/objects" - &&
  step build-demo "$root/tools/ios/run_demo.sh" --build-only ||
  { echo "failed:$failed; nothing was run"; exit 1; }

. "$root/tools/ios/simulator.sh"
trap ios_simulator_done EXIT
NT_IOS_MINUTES=${NT_IOS_MINUTES:-30} ios_simulator_boot || { echo "the iPad's part has NOT BEEN RUN"; exit 3; }
export NT_IOS_TURN=1
echo "$(date +%H:%M:%S) the simulator is up"
step tests env NEXTTOONZ_IOS_STEP=run "$root/tests/unit/tnzcore/run_ios_noqt.sh" simulator "$gtest" "$work/objects" -
grep -E "^\[  PASSED|^\[  FAILED" "$work/tests.log"
step demo "$root/tools/ios/run_demo.sh"
if [ -d "$desktop/out/dump/qt/camstand" ] && [ -d "$desktop/out/dump/noqt/camstand" ]; then
  dump=$desktop/out/dump
  step camstand "$root/tools/ios/compare_camstand.sh" "$work/camstand" "$dump/qt/camstand" "$dump/noqt/camstand"
  ! grep -E "differ|missing" "$work/camstand.log" || failed="$failed camstand"
  step fx "$root/tools/ios/compare_fx.sh" "$work/fx" "$dump/qt/fx" "$dump/noqt/fx"
  grep "same bytes:" "$work/fx.log"
else
  echo "camstand, fx: NOT COMPARED, no pictures of the desktop's"; failed="$failed compare"
fi
echo "$(date +%H:%M:%S) done"
[ -z "$failed" ] || { echo "failed:$failed"; exit 1; }
