#!/bin/bash
# The full run on macOS. This Mac compiles, at low priority, and checks what
# the compiler has made; whatever runs our programs is done on the Mac nobody
# works at (tools/brix/README.md), the heavy part from 01:00 to 08:00 only.
#
#   tools/full_run.sh [--no-build] [--no-ipad] [--no-linux]
#
# Here, in this checkout's build/ (the presets of CMakePresets.json: cmake
# --preset <name> makes them):
#   noqt, noqt-tsan, dev   compiled
#   links     what a native shell links has no OpenGL; the core and the tools
#             link no Qt, no OpenGL (ci-scripts/check_core_links.sh)
#   names     no C++ name of ours is one of macOS too (tools/macos/system_names.py)
#   sources   ctest's checks of the source tree, which run none of our programs
# There:
#   windows   tools/brix/run.sh cases both qt: every appdrive case against its
#             record, the native program against its own and against the Qt one
#   tests     tools/brix/tests.py noqt tsan qt: the three ctest suites, TSan with
#             halt_on_error=1
#   ipad      tools/ios/run_all.sh
# On the Linux machine (tools/box/README.md), while the rest goes on:
#   linux     tools/box/run.sh: the commit, not what is changed here since, with
#             the jobs that go before a merge (clang, asan)
#
# When one of them does not answer, its parts are NOT RUN: they are not run here
# instead. The exit status is 0 when everything was run and passed, 1 when
# something failed, 3 when nothing did but something was not run.
# Logs go to <local>/runs/full/<date>_<commit>/, and what comes from there to
# <local>/runs/brix/. It may be left to wait for the night.

{  # read to the end before it starts: an edit during a long run does no harm
set -o pipefail  # not -u: bash 3.2 (macOS) takes an empty "$@" for unbound
build=1 ipad=1 linux=1
for a in "$@"; do
  case $a in
    --no-build) build=0 ;;
    --no-ipad) ipad=0 ;;
    --no-linux) linux=0 ;;
    *) sed -n '2,/^$/p' "$0" | sed 's/^# \{0,1\}//'; [ "$a" = -h ] || [ "$a" = --help ]; exit $((2 * $?)) ;;
  esac
done

repo=$(cd "$(dirname "$0")/.." && pwd)
. "$repo/tools/macos/quietly.sh"
common=$(git -C "$repo" rev-parse --path-format=absolute --git-common-dir)
local_root=${NEXTTOONZ_LOCAL:-$(dirname "$common")/local}
commit=$(git -C "$repo" rev-parse --short=9 HEAD)
out=$local_root/runs/full/$(date +%Y-%m-%d_%H%M)_$commit
mkdir -p "$out"
echo "full run of $commit, logs in $out"

failed="" notrun=""
part() {  # part <name> <lines of its log to show> <command>...
  local name=$1 lines=$2 rc; shift 2
  "$@" > "$out/$name.log" 2>&1; rc=$?
  ended "$name" "$lines" $rc
}
ended() {  # ended <name> <lines of its log to show> <exit status>
  local name=$1 lines=$2 rc=$3
  echo "$(date +%H:%M) $name: rc $rc"
  [ "$lines" = 0 ] || tail -n "$lines" "$out/$name.log" | sed 's/^/  /'
  case $rc in 0) ;; 3) notrun="$notrun $name" ;; *) failed="$failed $name" ;; esac
  return $rc
}

for b in noqt noqt-tsan dev; do
  if [ ! -d "$repo/build/$b" ]; then echo "no build/$b"; failed="$failed build-$b"
  elif [ $build = 1 ]; then part "build-$b" 0 cmake --build "$repo/build/$b" || tail -n 20 "$out/build-$b.log"
  fi
done
[ -z "$failed" ] || { echo "failed:$failed; nothing was tested"; exit 1; }

linux_pid=
if [ $linux = 1 ]; then
  "$repo/tools/box/run.sh" "$commit" > "$out/linux.log" 2>&1 &
  linux_pid=$!
fi

# What the native shells link: the AppKit program, and the program of the
# tools' tests, which stands for the shells that are not there (step 11 of
# doc/nexttoonz_phase3_canvas.md).
part product-links 1 "$repo/ci-scripts/check_core_links.sh" --product \
    "$repo/build/noqt/toonz/sources/appkit/NextToonzNative.app" \
    "$repo/build/noqt/toonz/sources/tests/unit/tnztools/nexttoonz_tools_tests"
part links 1 "$repo/ci-scripts/check_core_links.sh" "$repo/build/dev"
part system-names 1 "$repo/tools/macos/system_names.py" "$repo/build/dev"
for b in noqt dev; do  # (what tools/brix/tests.py leaves out)
  part "sources-$b" 0 ctest --test-dir "$repo/build/$b" --output-on-failure -R '^(hooks|layout)\.|\.sources_are_self_contained$'
done

part windows 8 "$repo/tools/brix/run.sh" cases both qt
part tests 12 "$repo/tools/brix/tests.py" noqt tsan qt
results=$(sed -n 's/^results in //p' "$out/tests.log" | tail -1)
[ $ipad = 0 ] || part ipad 12 "$repo/tools/ios/run_all.sh" "$out/ipad" "$results"
[ $ipad = 1 ] || notrun="$notrun ipad"
if [ -n "$linux_pid" ]; then wait "$linux_pid"; ended linux 20 $?; else notrun="$notrun linux"; fi

[ -z "$notrun" ] || echo "NOT RUN:$notrun"
if [ -n "$failed" ]; then echo "failed:$failed"; exit 1; fi
if [ -n "$notrun" ]; then exit 3; fi
echo "all passed"
exit 0
}
