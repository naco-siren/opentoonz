#!/bin/bash
# Runs nexttoonz_drag_bench (tests/unit/tnztools_gl/bench_drags.cpp), a case
# at a time and each in a process of its own: the scene handle of the
# application frees a scene some time after the next one is set. See README.md.
#
#   tools/bench/viewer_drags.sh <nexttoonz_drag_bench> <label> [case]...
#
# brush_, selection_: a tool is dragged. pan_, zoom_, turn_, frame_: the view
# moves, or the next frame is shown. tiles_: the picture in tiles, whose
# threads the calling one does not wait for; tiles_scenes_5k goes through all
# scenes of the reference project.
#
# On the Mac nobody works at: tools/brix/tests.py drags. (--list: the cases)
#
# Into <local>/runs/bench-viewer_drags/<date>_<label>/, results.txt first.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
all=(brush_{vector,toonz,full_colour}_5k
     selection_{vector,toonz,full_colour}_5k
     brush_{vector,toonz}_alone_5k
     brush_{vector,toonz}_half
     {pan,pan_close,zoom,turn,frame}_{5k,half,ipad}
     tiles_{5k,heavy_5k,scenes_5k,ipad}
     tiles_selection_{vector,toonz,colour}_{5k,many_5k}
     tiles_colour_{vector,heavy,toonz,vector_below,toonz_below,scenes}_5k)
[ "${1:-}" != --list ] || { printf '%s\n' "${all[@]}"; exit 0; }
[ $# -ge 2 ] || { sed -n '2,/^set/p' "$0" | sed '$d;s/^# \{0,1\}//'; exit 2; }
bench=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
common=$(git -C "$here" rev-parse --path-format=absolute --git-common-dir)
out=${NEXTTOONZ_LOCAL:-$(dirname "$common")/local}/runs/bench-viewer_drags/$(date +%Y-%m-%d_%H%M)_$2
mkdir -p "$out/pictures"
shift 2
cases=("$@")
[ $# -gt 0 ] || cases=("${all[@]}")
export NEXTTOONZ_TOOL_PICTURES=$out/pictures
export QT_MAC_DISABLE_FOREGROUND_APPLICATION_TRANSFORM=1
{ date; uptime; sysctl -n machdep.cpu.brand_string; } > "$out/results.txt"
for c in "${cases[@]}"; do
  if ! python3 "$here/../sandbox/run_app.py" --timeout 900 --guard-only -- \
      "$bench" "--gtest_filter=*/$c" > "$out/$c.log" 2>&1 ||
      ! grep -q "PASSED  . 1 test" "$out/$c.log"; then
    echo "$c failed: $out/$c.log" >&2
    exit 1
  fi
  grep -vE '^(varName|run_app|create context|Note:|\[)' "$out/$c.log" |
      tee -a "$out/results.txt"
done
uptime >> "$out/results.txt"
echo "$out/results.txt"
