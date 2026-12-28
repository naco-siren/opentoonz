#!/bin/bash
# What opens windows is tried on the Mac with the oldest macOS we say we run on
# ("brix", macOS 12), where nobody works. It is built here and carried there with what it needs
# (README.md); nothing is compiled or installed on it.
#
#   tools/brix/run.sh [start] [cases] [times] [qt] [both]
#                                           (none of them: the first three)
#
# start  starts it on a scene, takes a picture of the screen, ends it
# cases  the steps of tools/appdrive for it, compared with their records and,
#        pixel by pixel, with an earlier run (NT_EARLIER)
# times  how long a pan, a zoom, a stroke and a change of frame take there
#
# qt     every case of tools/appdrive/cases in the Qt application, compared with
#        its record (drive.py --check): ten minutes
# both   the steps of cases_native/ in the Qt application and in the native one,
#        side by side, a pixel to a point (native.py)
#
# What build/noqt (and for the last two build/dev) has now is taken, and tools/, stuff/ and the reference
# project as they are committed. Results: <local>/runs/brix/<time>_<commit>/.
# The exit status is 0 when nothing failed, 3 when brix does not answer or
# somebody is sitting at it.
#   NT_BRIX_HOST   its name for ssh (default brix)
#   NT_FREE_GB, NT_LIMIT_GB   disk that has to be free there (25), and the most
#                             that ~/nexttoonz may take (20): else nothing starts
#   NT_EARLIER     the results to compare with, a folder that has cases/ in it;
#                  else the latest before this one. (Nothing is run here: its
#                  windows would be in the way of who works at this Mac)
#   NT_ANYWAY=1    also when the mouse or a key was used in the last 5 minutes

{  # read to the end before it starts: an edit during a long run does no harm
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
repo=$(git -C "$here" rev-parse --show-toplevel)
brix=${NT_BRIX_HOST:-brix}
for w in "$@"; do
  case $w in
    start|cases|times|qt|both) ;;
    *) sed -n '2,/^$/p' "$0" | sed 's/^# \{0,1\}//'; exit 2 ;;
  esac
done
[ $# -gt 0 ] || set -- start cases times
common=$(git -C "$repo" rev-parse --path-format=absolute --git-common-dir)
local_root=${NEXTTOONZ_LOCAL:-$(dirname "$common")/local}
python=$local_root/cache/venv/bin/python
short=$(git -C "$repo" rev-parse --short=9 HEAD)
id=$(date +%Y-%m-%d_%H%M%S)_$short
out=$local_root/runs/brix/$id
app=$repo/build/noqt/toonz/sources/appkit/NextToonzNative.app
there() { ssh -o BatchMode=yes -o ConnectTimeout=10 -o ServerAliveInterval=30 -o LogLevel=ERROR "$brix" "$@"; }

[ -d "$app" ] || { echo "no $app: tools/appkit/run.sh --build-only" >&2; exit 1; }
there true || { echo "$brix does not answer" >&2; exit 3; }
there "free=\$(df -g ~ | awk 'END { print \$4 }'); mkdir -p ~/nexttoonz/runs; used=\$(du -sg ~/nexttoonz | cut -f1)
  [ \$free -ge ${NT_FREE_GB:-25} ] && [ \$used -le ${NT_LIMIT_GB:-20} ] ||
    { echo \"$brix: \$free GB free, ~/nexttoonz takes \$used GB: not started\" >&2; exit 1; }
  idle=\$(( \$(ioreg -c IOHIDSystem -r -d 1 | awk '/\"HIDIdleTime\"/ { print \$NF; exit }') / 1000000000 ))
  [ -n '${NT_ANYWAY:-}' ] || [ \$idle -ge 300 ] ||
    { echo \"$brix: the mouse or a key was used \$idle s ago; NT_ANYWAY=1 starts it nevertheless\" >&2; exit 3; }"

earlier=${NT_EARLIER:-$(ls -td "$local_root"/runs/brix/*/ 2>/dev/null | while read -r d; do
  if [ -d "$d/cases/steps" ]; then echo "$d"; break; fi; done)}
mkdir -p "$out"
pack=$(mktemp -d)
trap 'rm -rf "$pack"; there "rm -rf ~/nexttoonz/runs/$id"' EXIT
python3 "$repo/tools/package_macos.py" native "$pack" > "$out/package.txt"
python3 "$repo/tools/appdrive/native.py" --only-driver "$pack" "$app" > /dev/null
case " $* " in
  *" qt "*|*" both "*)
    "$python" "$repo/tools/package_macos.py" qt "$pack" > "$out/package-qt.txt"
    python3 "$repo/tools/appdrive/drive.py" --only-driver "$pack" > /dev/null 2>&1 ;;
esac
git -C "$repo" archive --format=tar HEAD tools stuff tests/fixtures/reference_project | tar -C "$pack" -xf -
tar -C "$pack" -cf - . | there "mkdir ~/nexttoonz/runs/$id && tar -C ~/nexttoonz/runs/$id -xf -"
echo "$short on $brix: $*; results in $out"

rc=0
there "cd ~/nexttoonz/runs/$id && /usr/bin/python3 tools/brix/there.py $*" || rc=$?
there "tar -C ~/nexttoonz/runs/$id/out -cf - ." | tar -C "$out" -xf -
case " $* " in
  *" cases "*)
    if [ -n "$earlier" ]; then
      echo "compared with $earlier"
      "$python" "$repo/tools/brix/compare.py" "$earlier/cases" "$out/cases" | tee "$out/compare.txt" || rc=1
    else
      echo "no earlier run to compare the pictures with"
    fi ;;
esac
exit $rc
}
