#!/bin/bash
# Linux checks of a commit on a Linux machine of our own ("the box"), as GitHub's Linux jobs do
# them, each in a container of the distribution the job names (README.md).
#
#   tools/box/run.sh <branch or commit> [quick|full|asan|gcc|clang|fedora]...
#
# quick (the default) is clang and asan, before every merge; full is all four,
# before a milestone. (clang for what asan does not have: an optimised build of
# everything, and the check that the core and the tools link no Qt, no OpenGL.) The commit is pushed to a bare repository on the box, never to
# origin; what is not committed is not tested. The results come to
# <local>/runs/box/<time>_<commit>/ (summary.txt first). The exit status is 0
# when every job passed, 3 when the box does not answer.
#
# The work on the box goes on when the connection breaks; the same command
# with NT_BOX_RUN=<time>_<commit> waits for it again.
#   NT_BOX_HOST   the box's name for ssh (default nuc6)
#   NT_JOBS, NT_LINKS, NT_TESTS   how much at a time there (by its threads and memory)
#   NT_FREE_GB, NT_LIMIT_GB       disk that has to be free there (25), and the most
#                                 all of this may take (60): else nothing starts

{  # read to the end before it starts: an edit during a long run does no harm
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
repo=$(git -C "$here" rev-parse --show-toplevel)
box=${NT_BOX_HOST:-nuc6}
[ $# -ge 1 ] || { sed -n '2,/^$/p' "$0" | sed 's/^# \{0,1\}//'; exit 2; }
commit=$(git -C "$repo" rev-parse --verify "$1^{commit}"); shift
configs=()
for c in "${@:-quick}"; do
  case $c in
    quick) configs+=(clang asan) ;;
    full) configs+=(asan gcc clang fedora) ;;
    asan|gcc|clang|fedora) configs+=("$c") ;;
    images) configs+=(--images asan gcc clang fedora) ;;  # only make the images (bootstrap.sh)
    *) echo "unknown group $c" >&2; exit 2 ;;
  esac
done
common=$(git -C "$repo" rev-parse --path-format=absolute --git-common-dir)
short=$(git -C "$repo" rev-parse --short=9 "$commit")
id=${NT_BOX_RUN:-$(date +%Y-%m-%d_%H%M%S)_$short}
out=${NEXTTOONZ_LOCAL:-$(dirname "$common")/local}/runs/box/$id
ssh_box() { ssh -o BatchMode=yes -o ConnectTimeout=10 -o ServerAliveInterval=30 "$box" "$@"; }

ssh_box true || { echo "$box does not answer: it may be switched off. In its place, the lima VM for asan:" >&2; echo "  limactl start nt-asan; tools/vm/README.md" >&2; exit 3; }
if [ -z "${NT_BOX_RUN:-}" ]; then
  # shellcheck disable=SC2016  # $HOME is the box's
  ssh_box 'set -e; command -v podman > /dev/null || { echo "no podman: run tools/box/bootstrap.sh first" >&2; exit 1; }
    mkdir -p ~/nexttoonz/tools ~/nexttoonz/runs; [ -d ~/nexttoonz/repo.git ] || git init -q --bare ~/nexttoonz/repo.git'
  # LFS off: its server is GitHub whatever the remote, and the jobs check out without it
  GIT_LFS_SKIP_PUSH=1 git -C "$repo" push -q --force "$box:nexttoonz/repo.git" "$commit:refs/heads/run/$short"
  ssh_box "cat > ~/nexttoonz/tools/$id.py" < "$here/job.py"
  ssh_box "mkdir -p ~/nexttoonz/runs/$id && cd ~/nexttoonz && NT_JOBS=${NT_JOBS:-} NT_LINKS=${NT_LINKS:-} NT_TESTS=${NT_TESTS:-} \
    NT_FREE_GB=${NT_FREE_GB:-} NT_LIMIT_GB=${NT_LIMIT_GB:-} \
    setsid nohup python3 tools/$id.py $id $commit ${configs[*]} > runs/$id/job.log 2>&1 < /dev/null &"
fi
echo "$short on $box: ${configs[*]}; results will be in $out"

mkdir -p "$out"
quiet=0
until ssh_box "[ -f ~/nexttoonz/runs/$id/rc ]"; do
  if state=$(ssh_box "pgrep -f 'tools/[2]${id#2}' > /dev/null && echo runs || { [ -f ~/nexttoonz/runs/$id/rc ] || echo gone; }"); then
    quiet=0
    [ "$state" != gone ] || { ssh_box "tail -20 ~/nexttoonz/runs/$id/job.log"; echo "the run on $box died" >&2; exit 1; }
  else
    quiet=$((quiet + 1))
  fi
  [ $quiet -lt 20 ] || { echo "$box stopped answering; wait for it again with NT_BOX_RUN=$id" >&2; exit 3; }
  sleep 15
done
ssh_box "rm -f ~/nexttoonz/tools/$id.py; tar -C ~/nexttoonz/runs/$id -cf - ." | tar -C "$out" -xf -
if [ -f "$out/summary.txt" ]; then cat "$out/summary.txt"; else tail -20 "$out/job.log"; fi
exit "$(cat "$out/rc")"
}
