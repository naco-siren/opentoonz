# The iPad simulator of the scripts here and of tests/ios/ios_gtest.sh: one of
# our own. Sourced, not run.
#
# Other programs and sessions on the same Mac have simulators too, so no script
# takes "the booted one" or "the first iPad". NEXTTOONZ_IOS_SIMULATOR names the
# one to use, by name or UDID; by default it is "NextToonz iPad". One that is
# missing is made (a UDID cannot be: that is an error), an iPad (10th
# generation), or the first kind of iPad that this Xcode has, with its newest
# iOS.
#
#   ios_simulator_boot   finds or makes it, starts it if it is off, waits until
#                        it is up, and sets $ios_device, its UDID, and
#                        $ios_booted_here, 1 if it was off
#   ios_simulator_done   shuts it down if ios_simulator_boot started it
#
# Both return 1 and say why on stderr when they fail. Written for bash 3.2.
#
# It is not on this Mac but on the one nobody works at: NEXTTOONZ_IOS_HOST, its
# name for ssh (default brix, see ../brix/README.md; "local": this Mac, which
# is the default on GitHub, where CI is set). Nothing is compiled there. What
# the scripts need of it:
#
#   ios_on <command>...  runs it there
#   ios_put <file or folder>
#                        carries it there and sets $ios_put_at, where it is
#   ios_get <folder there> <folder here>
#   ios_data_root        carries the tests' data and stuff/ there, as they are
#                        in this checkout, and sets $ios_data: what stands for
#                        the root of the checkout in a path that a test has
#                        compiled in. Only while it is one's turn; with
#                        NEXTTOONZ_IOS_STEP=build it only sets $ios_data
#   ios_there            sets $ios_folder, a folder there to write in
#
# ios_simulator_boot waits for its turn there: one batch of ours at a time, and
# the simulator, which keeps the whole machine busy for a while when it starts,
# from 01:00 to 08:00 only (../brix/turn.py). NT_IOS_TURN=1: who calls has it.
#
# Of the disk there ~/nexttoonz/ios is taken and nothing else. It is one for
# all worktrees: one run at a time. With less than NT_FREE_GB (25) free, or
# more than NT_LIMIT_GB (20) in ~/nexttoonz, nothing is carried there.

if [ -z "${NEXTTOONZ_IOS_HOST:-}" ]; then
  if [ -n "${CI:-}" ]; then NEXTTOONZ_IOS_HOST=local; else NEXTTOONZ_IOS_HOST=brix; fi
fi
ios_folder=

ios_on() {
  if [ "$NEXTTOONZ_IOS_HOST" = local ]; then "$@"; return; fi
  ssh -o BatchMode=yes -o ConnectTimeout=10 -o ServerAliveInterval=30 \
      -o LogLevel=ERROR "$NEXTTOONZ_IOS_HOST" "$(printf '%q ' "$@")"
}

ios_there() {
  [ -z "$ios_folder" ] || return 0
  if [ "$NEXTTOONZ_IOS_HOST" = local ]; then
    ios_folder=$(mktemp -d) || return 1
    return
  fi
  ios_folder=$(ios_on sh -c 'mkdir -p ~/nexttoonz/ios &&
    free=$(df -g ~ | awk "END { print \$4 }") &&
    used=$(du -sg ~/nexttoonz | cut -f1) &&
    if [ $free -ge '"${NT_FREE_GB:-25}"' ] && [ $used -le '"${NT_LIMIT_GB:-20}"' ]
    then cd ~/nexttoonz/ios && pwd
    else echo "$free GB free, ~/nexttoonz takes $used GB: not started" >&2; exit 1
    fi') || { ios_folder=; echo "no iPad simulator on $NEXTTOONZ_IOS_HOST" >&2; return 1; }
}

ios_put() {
  ios_put_at=$1
  [ "$NEXTTOONZ_IOS_HOST" != local ] || return 0
  ios_there || return 1
  ios_put_at=$ios_folder/$(basename "$1")
  ios_on rm -rf "$ios_put_at" || return 1
  COPYFILE_DISABLE=1 tar -C "$(dirname "$1")" -cf - "$(basename "$1")" |
    ios_on tar -C "$ios_folder" -xf -
}

ios_get() {
  mkdir -p "$2" && ios_on tar -C "$1" -cf - . | tar -C "$2" -xf -
}

ios_data_root() {
  local root
  root=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
  ios_data=$root
  [ "$NEXTTOONZ_IOS_HOST" != local ] || return 0
  ios_there || return 1
  ios_data=$ios_folder/checkout
  # (only its name to compile with: somebody's tests may be reading it)
  [ "${NEXTTOONZ_IOS_STEP:-}" != build ] || return 0
  ios_on rm -rf "$ios_data" && ios_on mkdir "$ios_data" || return 1
  (cd "$root" && git ls-files -z tests stuff |
     COPYFILE_DISABLE=1 tar --null -T - -cf -) | ios_on tar -C "$ios_data" -xf -
}

ios_device=
ios_booted_here=

# The UDID and the state of the simulator with this name or UDID; nothing if
# there is none that can run.
_ios_simulator_find() {
  ios_on xcrun simctl list devices available -j | python3 -c '
import json, sys
wanted = sys.argv[1]
for devices in json.load(sys.stdin)["devices"].values():
    for d in devices:
        if wanted in (d["name"], d["udid"]):
            print(d["udid"], d["state"])
            sys.exit()' "$1"
}

_ios_simulator_make() {
  local type
  type=$(ios_on xcrun simctl list devicetypes -j | python3 -c '
import json, sys
ipads = [t for t in json.load(sys.stdin)["devicetypes"] if t["name"].startswith("iPad")]
ipads.sort(key=lambda t: not t["name"].startswith("iPad (10th generation)"))
print(ipads[0]["identifier"] if ipads else "")')
  [ -n "$type" ] || { echo "this Xcode has no iPad simulator" >&2; return 1; }
  ios_on xcrun simctl create "$1" "$type"
}

_ios_turn_pid=
_ios_turn() {
  [ "$NEXTTOONZ_IOS_HOST" != local ] && [ -z "${NT_IOS_TURN:-}" ] || return 0
  ios_there || return 1
  ios_on tee "$ios_folder/turn.py" < "$(dirname "${BASH_SOURCE[0]}")/../brix/turn.py" > /dev/null || return 1
  local pipe
  pipe=$(mktemp -d) && mkfifo "$pipe/in" "$pipe/out" || return 1
  ios_on python3 "$ios_folder/turn.py" hold heavy ipad "${NT_IOS_MINUTES:-15}" < "$pipe/in" > "$pipe/out" &
  _ios_turn_pid=$!
  exec 8> "$pipe/in" 9< "$pipe/out"  # (it ends when 8 is closed)
  rm -r "$pipe"
  local line=
  while read -r line <&9; do
    [ "$line" != GO ] || break
    echo "$line"
  done
  [ "$line" = GO ] || { echo "no turn on $NEXTTOONZ_IOS_HOST" >&2; return 1; }
}
_ios_turn_done() {
  [ -n "$_ios_turn_pid" ] || return 0
  exec 8>&- 9<&-
  wait "$_ios_turn_pid" || true
  _ios_turn_pid=
}

ios_simulator_boot() {
  _ios_turn || return 1
  local wanted=${NEXTTOONZ_IOS_SIMULATOR:-NextToonz iPad} found state
  found=$(_ios_simulator_find "$wanted") || return 1
  if [ -z "$found" ]; then
    if [[ $wanted =~ ^[0-9A-Fa-f]{8}(-[0-9A-Fa-f]{4}){3}-[0-9A-Fa-f]{12}$ ]]; then
      echo "NEXTTOONZ_IOS_SIMULATOR: no simulator $wanted" >&2
      return 1
    fi
    ios_device=$(_ios_simulator_make "$wanted") || return 1
    state=Shutdown
    echo "made the simulator \"$wanted\" ($ios_device)"
  else
    ios_device=${found%% *}
    state=${found#* }
  fi
  if [ "$state" = Shutdown ]; then
    ios_on xcrun simctl boot "$ios_device" || return 1
    ios_booted_here=1
  fi
  ios_on xcrun simctl bootstatus "$ios_device" > /dev/null || return 1
}

ios_simulator_done() {
  if [ -n "$ios_booted_here" ]; then
    ios_booted_here=
    ios_on xcrun simctl shutdown "$ios_device"
  fi
  _ios_turn_done
}
