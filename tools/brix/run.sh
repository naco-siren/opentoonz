#!/bin/bash
# What opens windows is tried on the Mac with the oldest macOS we say we run on
# ("brix", macOS 12), where nobody works. It is built here and carried there with what it needs
# (README.md); nothing is compiled or installed on it.
#
#   tools/brix/run.sh [start] [cases] [times] [qt] [both] [steps <file>...]
#                                           (none of them: the first two)
#   tools/brix/run.sh try                   for somebody who sits there
#
# start  starts it on a scene, takes a picture of the screen, ends it
# cases  the steps of tools/appdrive for it, compared with their records and,
#        pixel by pixel, with an earlier run (NT_EARLIER)
# times  how long a pan, a zoom, a stroke and a change of frame take there;
#        waits there for 01:00, when all of that Mac may be used
# qt     every case of tools/appdrive/cases in the Qt application, compared with
#        its record (drive.py --check): ten minutes
# both   the steps of cases_native/ in the Qt application and in the native one,
#        side by side, a pixel to a point (native.py)
# steps  the last word, before files of steps (from the root of the checkout):
#        these alone, in the native one; NT_WINDOW is its size (1280x800)
#
# try    starts it on that screen and leaves it alone until it is quit, two
#        hours at most. What is drawn is of a copy, which goes with it
#
# Every try there goes through this script (the tests through tests.py, the
# iPad through ../ios/simulator.sh): one batch at a time, and before each start
# of a program it is asked whether the load allows it (turn.py).
#
# What build/noqt (and for qt and both, build/dev) has now is taken, and
# tools/, stuff/ and the reference project as they are in this checkout, less
# what git does not know of the last two.
# Results: <local>/runs/brix/<time>_<commit>/, and in result.txt what was run.
# The exit status is 0 when nothing failed, 3 when brix does not answer: then
# nothing has been run, and it is not run here instead. It is 3 as well when no
# display is attached to it: start, cases, times and both are NOT RUN then, for
# windows are cut to a smaller screen and differ from the records. (Those of qt
# do not: seen on 2026-12-30)
#   NT_NO_DISPLAY=1   runs them all the same
#   NT_IDLE_SECONDS   for a Mac that somebody uses: nothing is started unless
#                  the mouse and the keyboard have been left alone for so long,
#                  else the exit status is 3 as well
#   NT_BRIX_HOST   its name for ssh (default brix)
#   NT_FREE_GB, NT_LIMIT_GB   disk that has to be free there (25), and the most
#                             that ~/nexttoonz may take (20): else nothing starts
#   NT_EARLIER     the results to compare with, a folder that has cases/ in it;
#                  else the latest before this one. (Nothing is run here: its
#                  windows would be in the way of who works at this Mac)
#   NT_ONLY        for both and qt: only the cases of cases_native/ or cases/
#                  that have this in their names
#   NT_KEEP=1      leaves what was sent there where it is, to be used by hand

{  # read to the end before it starts: an edit during a long run does no harm
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
repo=$(git -C "$here" rev-parse --show-toplevel)
brix=${NT_BRIX_HOST:-brix}
words=() files=()
while [ $# -gt 0 ]; do
  case $1 in
    start|cases|times|qt|both|try) words+=("$1") ;;
    steps) words+=(steps); shift
           [ $# -gt 0 ] || { echo "steps: which?" >&2; exit 2; }
           files=(--window "${NT_WINDOW:-1280x800}" --steps "$@"); break ;;
    *) sed -n '2,/^$/p' "$0" | sed 's/^# \{0,1\}//'; exit 2 ;;
  esac
  shift
done
if [ ${#words[@]} -gt 0 ]; then set -- "${words[@]}"; else set -- start cases; fi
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
    { echo \"$brix: \$free GB free, ~/nexttoonz takes \$used GB: not started\" >&2; exit 1; }"

earlier=${NT_EARLIER:-$(ls -td "$local_root"/runs/brix/*/ 2>/dev/null | while read -r d; do
  if [ -d "$d/cases/steps" ]; then echo "$d"; break; fi; done || true)}  # (ls, when it had more to say)
mkdir -p "$out"
pack=$(mktemp -d)
trap 'rm -rf "$pack"; [ -n "${NT_KEEP:-}" ] || there "rm -rf ~/nexttoonz/runs/$id"' EXIT
python3 "$repo/tools/package_macos.py" native "$pack" > "$out/package.txt"
python3 "$repo/tools/appdrive/native.py" --only-driver "$pack" "$app" > /dev/null
case " $* " in
  *" qt "*|*" both "*)
    "$python" "$repo/tools/package_macos.py" qt "$pack" > "$out/package-qt.txt"
    python3 "$repo/tools/appdrive/drive.py" --only-driver "$pack" > /dev/null 2>&1 ;;
esac
(cd "$repo" && { git ls-files -z -co --exclude-standard tools; git ls-files -z stuff tests/fixtures/reference_project; } |
  COPYFILE_DISABLE=1 tar --null -T - -cf -) | tar -C "$pack" -xf -
tar -C "$pack" -cf - . | there "mkdir ~/nexttoonz/runs/$id && tar -C ~/nexttoonz/runs/$id -xf -"
echo "$short on $brix: $*; results in $out"

rc=0
there "cd ~/nexttoonz/runs/$id && NT_IDLE_SECONDS=${NT_IDLE_SECONDS:-} NT_NO_DISPLAY=${NT_NO_DISPLAY:-} NT_ONLY=${NT_ONLY:-} /usr/bin/python3 tools/brix/there.py $* ${files[*]:-}" || rc=$?
[ $rc != 3 ] || echo "$brix: not all of it has been RUN, see above" >&2
there "mkdir -p ~/nexttoonz/runs/$id/out && tar -C ~/nexttoonz/runs/$id/out -cf - ." | tar -C "$out" -xf -
case " $* " in
  *" cases "*)
    if [ ! -d "$out/cases/steps" ]; then
      echo "cases: nothing to compare"
    elif [ -n "$earlier" ]; then
      echo "compared with $earlier"
      "$python" "$repo/tools/brix/compare.py" "$earlier/cases" "$out/cases" | tee "$out/compare.txt" || rc=1
    else
      echo "no earlier run to compare the pictures with"
    fi ;;
esac
# (tools/full_run.sh says at its end whether appdrive has been run)
{ for w in "$@"; do echo "$w"; done; echo "rc $rc"; } > "$out/result.txt"
[ -z "$(git -C "$repo" status --porcelain -uno)" ] || echo "with changes that are not committed" >> "$out/result.txt"
exit $rc
}
