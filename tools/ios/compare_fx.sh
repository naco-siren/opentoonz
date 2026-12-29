#!/bin/bash
# The iPad demo shell's frames of scenes with effects against the desktop's
# (step 19h of doc/nexttoonz_core_noqt.md): every frame of the four scenes
# of its "Fx" segment, at the camera's resolution. The desktop renders them
# through the engine API in the engine tests (FxFrames.*, with Qt and, when
# given, without); the shell, installed in an iPad simulator, with
# --dump-fx, through the same API. Each frame compared byte for byte; for
# those that differ, how many pixels and by how much, and what the iPad said
# it left out (OpenCV's effects: placeholders there). The shader effects are
# the CPU's on the iPad and without Qt, OpenGL's with Qt (step 9 of
# doc/nexttoonz_phase3_canvas.md): those frames are the iPad's against the
# desktop's without Qt.
#
#   tools/ios/compare_fx.sh <work dir> <engine tests with Qt> \
#       [<engine tests without Qt>]
#
# In place of a program, the folder of its pictures that tools/brix/tests.py has
# brought (<results>/out/dump/<suite>/fx): the tests do not run on this Mac.
#
# The shell must be built (tools/ios/run_demo.sh, or --build-only);
# NEXTTOONZ_IOS_DEMO_WORK says where (default build/ios-demo),
# NEXTTOONZ_IOS_SIMULATOR which simulator (default our own, "NextToonz iPad":
# simulator.sh; shut down after if it was off). Ends with 1 when a frame differs and the iPad said nothing about it.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
work=${1:?usage: $0 <work dir> <engine tests with Qt> [<without Qt>]}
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
  if [ -d "$1" ]; then cp "$1"/* "$2"/; return; fi
  local program=$1
  NEXTTOONZ_FX_DUMP=$2 QT_MAC_DISABLE_FOREGROUND_APPLICATION_TRANSFORM=1 \
    "$program" --gtest_filter='FxFrames.*' | tail -1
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
ios_on xcrun simctl terminate "$device" org.nexttoonz.demo 2>/dev/null || true
ios_on xcrun simctl launch "$device" org.nexttoonz.demo --dump-fx "$dump" \
    > /dev/null
for _ in $(seq 300); do
  ios_on test -f "$dump/done" && break
  sleep 1
done
ios_get "$dump" "$work/ipad"
[ -f "$work/ipad/done" ] || { echo "the shell did not finish" >&2; exit 1; }

echo "--- compared"
python3 - "$work" <<'PY'
import os, re, sys
work = sys.argv[1]
def swapped(data):  # B G R A as R G B A
    out = bytearray(data)
    out[0::4], out[2::4] = data[2::4], data[0::4]
    return bytes(out)
def compare(x, y):
    if x == y: return None
    if len(x) != len(y): return 'different sizes'
    n = m = 0
    for i in range(0, len(x), 4):
        if x[i:i+4] != y[i:i+4]:
            n += 1
            m = max(m, max(abs(x[i+k] - y[i+k]) for k in range(4)))
    return f'{n} pixels differ, by up to {m}'
def key(n):
    s, f = re.match(r'(.*)_(\d+)\.rgba$', n).groups()
    return s, int(f)
read = lambda p: open(p, 'rb').read()
names = sorted(os.listdir(os.path.join(work, 'desktop')), key=key)
unexplained = 0
for other, ext in (('ipad', '.bgra'), ('desktop_noqt', '.rgba')):
    folder = os.path.join(work, other)
    if not os.listdir(folder): continue
    same = 0
    print(f'desktop with Qt against {other}:')
    for n in names:
        stem = n[:-5]
        p = os.path.join(folder, stem + ext)
        if not os.path.exists(p):
            print(f'  {stem}: missing'); unexplained += 1; continue
        data = read(p)
        shader = stem.startswith('shader_fx')
        cpu = os.path.join(work, 'desktop_noqt', n)
        against = 'desktop'
        if shader and other == 'ipad' and os.path.exists(cpu):
            against = 'desktop_noqt'
        d = compare(read(os.path.join(work, against, n)),
                    swapped(data) if ext == '.bgra' else data)
        if d is None:
            same += 1
            continue
        said = os.path.join(folder, stem + '.txt')
        said = read(said).decode() if os.path.exists(said) else ''
        print(f'  {stem}: {d}' + (f'; said: {said}' if said else ''))
        if shader and against == 'desktop':
            print('    (a shader effect: OpenGL against the CPU)')
        elif other == 'ipad' and not said: unexplained += 1
    print(f'  same bytes: {same} of {len(names)} frames')
sys.exit(1 if unexplained else 0)
PY
