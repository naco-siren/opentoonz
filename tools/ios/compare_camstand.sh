#!/bin/bash
# The iPad demo shell's camera-stand frames against the desktop's (step 18f
# of doc/nexttoonz_core_noqt.md): the three basic scenes, frames 0, count/2
# and count - 1, at 640 x 360. The desktop draws them in the toonzlib tests
# (CamstandFrames.*, with Qt and, when given, without); the shell, installed
# in an iPad simulator, with --dump-camstand. And the viewer's pictures of the
# same scenes (step 3 of doc/nexttoonz_phase3_canvas.md): ViewerPictures.*
# there, --dump-viewer here. Each file compared byte for byte; for those that differ, how many pixels and by how much.
#
#   tools/ios/compare_camstand.sh <work dir> <toonzlib tests with Qt> \
#       [<toonzlib tests without Qt>]
#
# In place of a program, the folder of its pictures that tools/brix/tests.py has
# brought (<results>/out/dump/<suite>/camstand): the tests do not run on this Mac.
#
# The shell must be built (tools/ios/run_demo.sh, or --build-only with
# NEXTTOONZ_IOS_DEMO_WORK); NEXTTOONZ_IOS_DEMO_WORK says where (default
# build/ios-demo), NEXTTOONZ_IOS_SIMULATOR which simulator (default our own,
# "NextToonz iPad": simulator.sh; shut down after if it was off).
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
work=${1:?usage: $0 <work dir> <toonzlib tests with Qt> [<without Qt>]}
withqt=$2
noqt=${3:-}
app=${NEXTTOONZ_IOS_DEMO_WORK:-$root/build/ios-demo}/NextToonzDemo.app
[ -d "$app" ] || {
  echo "no demo shell in $app; this builds it:" >&2
  printf '  %q --build-only\n' "$root/tools/ios/run_demo.sh" >&2
  exit 1
}
mkdir -p "$work"
work=$(cd "$work" && pwd)
rm -rf "$work/desktop" "$work/desktop_noqt" "$work/ipad"
mkdir -p "$work/desktop" "$work/desktop_noqt" "$work/ipad"

desktop() {  # desktop <the tests, or a folder with what they have written> <to>
  # (only what the shell draws: other tests have left theirs there)
  if [ -d "$1" ]; then cp "$1"/*_{640x360,fit,in,out}.bgra "$2"/; return; fi
  local program=$1
  NEXTTOONZ_CAMSTAND_DUMP=$2 NEXTTOONZ_VIEWER_DUMP=$2 QT_MAC_DISABLE_FOREGROUND_APPLICATION_TRANSFORM=1 \
    "$program" --gtest_filter='BasicScenes/CamstandFrames.*:*ViewerPictures.*' | tail -1
}
echo "--- the desktop, with Qt"
desktop "$withqt" "$work/desktop"
if [ -n "$noqt" ]; then
  echo "--- the desktop, without Qt"
  desktop "$noqt" "$work/desktop_noqt"
fi

echo "--- the iPad simulator"
. "$root/tools/ios/simulator.sh"
trap ios_simulator_done EXIT
ios_simulator_boot
device=$ios_device
ios_put "$app"
ios_there
dump=$ios_folder/dump
ios_on rm -rf "$dump"
ios_on mkdir "$dump"
ios_on xcrun simctl install "$device" "$ios_put_at"
expected=0
for what in camstand viewer; do  # nine files each
  expected=$((expected + 9))
  ios_on xcrun simctl terminate "$device" org.nexttoonz.demo 2>/dev/null || true
  ios_on xcrun simctl launch "$device" org.nexttoonz.demo "--dump-$what" "$dump" \
      > /dev/null
  for _ in $(seq 120); do
    [ "$(ios_on ls "$dump" | wc -l)" -ge "$expected" ] && break
    sleep 1
  done
  sleep 1
done
ios_get "$dump" "$work/ipad"

echo "--- compared"
python3 - "$work" <<'PY'
import os, sys
work = sys.argv[1]
def compare(a, b):
    x, y = open(a, 'rb').read(), open(b, 'rb').read()
    if x == y: return 'same bytes'
    if len(x) != len(y): return 'different sizes'
    n = m = 0
    for i in range(0, len(x), 4):
        if x[i:i+4] != y[i:i+4]:
            n += 1
            m = max(m, max(abs(x[i+k] - y[i+k]) for k in range(4)))
    return f'{n} pixels differ, by up to {m}'
names = sorted(os.listdir(os.path.join(work, 'desktop')))
for other in ('ipad', 'desktop_noqt'):
    folder = os.path.join(work, other)
    if not os.listdir(folder): continue
    print(f'desktop with Qt against {other}:')
    for n in names:
        p = os.path.join(folder, n)
        print(f'  {n}: ' + (compare(os.path.join(work, 'desktop', n), p)
                            if os.path.exists(p) else 'missing'))
PY
