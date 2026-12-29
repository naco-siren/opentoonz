#!/bin/bash
# The local full run on macOS: the three ctest suites. With --appdrive, every
# appdrive case checked against its record as well: that opens windows, which
# take the focus, for about half an hour. Not on a Mac somebody works at.
#
#   tools/full_run.sh [--no-build] [--appdrive | --only-appdrive]
#
# Builds and tests, in this checkout's build/ (the presets of CMakePresets.json:
# cmake --preset <name> makes them):
#   noqt              ctest, and that what a native shell links has no OpenGL
#   noqt-tsan         ctest under TSan (halt_on_error=1)
#   dev               ctest (with Qt), ci-scripts/check_core_links.sh (the
#                     core and the tools link no Qt, no OpenGL),
#                     tools/macos/system_names.py (no C++ name of ours is one
#                     of macOS too); if asked, tools/appdrive/drive.py --check:
#                     every case of tools/appdrive/cases, no "CACHE" line, each
#                     log byte for byte its record in tools/appdrive/records;
#                     and tools/appdrive/native.py: the AppKit program against
#                     its records, and against the Qt one
# A build directory that is not there is reported and counts as a failure.
# Logs go to <local>/runs/full/<date>_<commit>/; the exit status is 0 only when
# everything passed. The appdrive part takes about half an hour, one case at a
# time (its sandbox path is fixed): nothing else may run appdrive meanwhile.
# To keep the tests off the settings in use, run the suites under the write
# protection, without a time limit, and appdrive (which has its own) after:
#   tools/sandbox/run_app.py --timeout 0 --guard-only -- tools/full_run.sh
#   tools/full_run.sh --only-appdrive      (what the dev preset has built)

set -o pipefail  # not -u: bash 3.2 (macOS) takes an empty "$@" for unbound
build=1 appdrive=0 suites=1
for a in "$@"; do
  case $a in
    --no-build) build=0 ;;
    --appdrive) appdrive=1 ;;
    --skip-appdrive) appdrive=0 ;;
    --only-appdrive) appdrive=1 suites=0 ;;
    -h|--help) sed -n '2,27p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
    *) echo "unknown option $a" >&2; exit 2 ;;
  esac
done

repo=$(cd "$(dirname "$0")/.." && pwd)
common=$(git -C "$repo" rev-parse --path-format=absolute --git-common-dir)
local_root=${NEXTTOONZ_LOCAL:-$(dirname "$common")/local}
py=$local_root/cache/venv/bin/python
commit=$(git -C "$repo" rev-parse --short HEAD)
out=$local_root/runs/full/$(date +%Y-%m-%d_%H%M)_$commit
mkdir -p "$out"
echo "full run of $commit, logs in $out"

failed=""
summary() { grep -E "tests passed|\*\*\*(Failed|Timeout|Exception)|\((Failed|Timeout)\)" "$1" | head -20; }

# The brushes' very pixels (test_mypaint_strokes.cpp), recorded on an Intel Mac
if [ "$(uname -m)" = x86_64 ]; then export NEXTTOONZ_MYPAINT_EXACT=1; fi

# What a test is at when its time is nearly up: the stacks, before ctest ends it
watch_for_hangs() {  # watch_for_hangs <build dir> <file name, without an end>
  # (no ps: the write protection does not let it run; so a pid is counted)
  local pid was="" now
  while sleep 20; do
    now=""
    for pid in $(pgrep -f "^$1/.*--gtest_filter="); do
      now="$now $pid "
      # seen every 20 s for 13 minutes, and again 20 s later
      case $(grep -o " $pid " <<< "$was" | wc -l | tr -d ' ') in
        "${NT_HANGS_AFTER:-39}") sample "$pid" 5 -file "$2-$pid.txt" > /dev/null 2>&1 ;;
        "$((${NT_HANGS_AFTER:-39} + 1))") sample "$pid" 5 -file "$2-$pid-later.txt" > /dev/null 2>&1 ;;
      esac
    done
    # what has ended is forgotten: its number may be given to another one
    was=$(for pid in $now; do grep -o " $pid " <<< "$was"; echo " $pid "; done)
  done
}

suite() {  # suite <build dir> <name> <env...>
  local dir=$repo/build/$1 name=$2; shift 2
  if [ ! -d "$dir" ]; then echo "$name: no $dir"; failed="$failed $name"; return; fi
  if [ $build = 1 ]; then
    cmake --build "$dir" > "$out/$name-build.log" 2>&1 || { echo "$name: build failed, see $out/$name-build.log"; failed="$failed $name"; return; }
  fi
  watch_for_hangs "$dir" "$out/$name-sample" & local watcher=$!
  (cd "$dir" && env "$@" ctest -j 4 --timeout 900 > "$out/$name.log" 2>&1)
  local rc=$?
  kill $watcher 2>/dev/null; wait $watcher 2>/dev/null
  echo "$name: ctest rc $rc"; summary "$out/$name.log"
  [ $rc = 0 ] || failed="$failed $name"
}

if [ $suites = 1 ]; then
suite noqt noqt
suite noqt-tsan tsan TSAN_OPTIONS=halt_on_error=1
suite dev qt QT_MAC_DISABLE_FOREGROUND_APPLICATION_TRANSFORM=1

# What the native shells link: the AppKit program, and the program of the
# tools' tests, which stands for the shells that are not there (step 11 of
# doc/nexttoonz_phase3_canvas.md).
if [ -d "$repo/build/noqt" ]; then
  "$repo/ci-scripts/check_core_links.sh" --product \
      "$repo/build/noqt/toonz/sources/appkit/NextToonzNative.app" \
      "$repo/build/noqt/toonz/sources/tests/unit/tnztools/nexttoonz_tools_tests" > "$out/product-links.log" 2>&1
  rc=$?
  echo "product links: rc $rc"; tail -5 "$out/product-links.log"
  [ $rc = 0 ] || failed="$failed product-links"
fi

if [ -d "$repo/build/dev" ]; then
  "$repo/ci-scripts/check_core_links.sh" "$repo/build/dev" > "$out/links.log" 2>&1
  rc=$?
  echo "links: rc $rc"; tail -5 "$out/links.log"
  [ $rc = 0 ] || failed="$failed links"

  "$repo/tools/macos/system_names.py" "$repo/build/dev" > "$out/system-names.log" 2>&1
  rc=$?
  echo "names of macOS: rc $rc"; tail -5 "$out/system-names.log"
  [ $rc = 0 ] || failed="$failed system-names"
fi
fi  # the suites

if [ $appdrive = 1 ]; then
  app=$repo/build/dev/toonz/sources/toonz/NextToonz.app
  if [ ! -d "$app" ] || [ ! -x "$py" ]; then
    echo "appdrive: no $app or no $py"; failed="$failed appdrive"
  else
    "$py" "$repo/tools/appdrive/drive.py" --check "$app" "$out/appdrive" > "$out/appdrive.log" 2>&1
    rc=$?
    echo "appdrive: rc $rc"; grep -v ": [0-9]* steps, done$" "$out/appdrive.log" | tail -30
    [ $rc = 0 ] || failed="$failed appdrive"
    native=$repo/build/dev/toonz/sources/appkit/NextToonzNative.app
    { "$py" "$repo/tools/appdrive/native.py" --check "$native" "$out/native" &&
      "$py" "$repo/tools/appdrive/native.py" --ratio 1 "$app" "$native" "$out/native-1x" &&
      "$py" "$repo/tools/appdrive/native.py" --ratio 2 "$app" "$native" "$out/native-2x"; } > "$out/native.log" 2>&1
    rc=$?
    echo "native: rc $rc"; grep -E "differs|DIFFERENT|with a problem$" "$out/native.log" | tail -10
    [ $rc = 0 ] || failed="$failed native"
  fi
fi

# What opens windows is not run here, and not forgotten either: a merge wants it
if [ $appdrive = 0 ]; then
  runs=$local_root/runs/brix nine=$(git -C "$repo" rev-parse --short=9 HEAD)
  for part in qt cases both; do
    said="NOT RUN on this commit"
    for r in "$runs"/*_"$nine"/result.txt; do
      [ -f "$r" ] && grep -qx "$part" "$r" || continue
      said="$(tail -n +1 "$r" | grep -v -x -e start -e cases -e times -e steps -e qt -e both | paste -sd, -) ($(dirname "$r"))"
    done
    echo "appdrive on the Mac for windows, tools/brix/run.sh $part: $said"
  done
fi

if [ -z "$failed" ]; then echo "all passed"; exit 0; fi
echo "failed:$failed"; exit 1
