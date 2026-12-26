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

ios_device=
ios_booted_here=

# The UDID and the state of the simulator with this name or UDID; nothing if
# there is none that can run.
_ios_simulator_find() {
  xcrun simctl list devices available -j | python3 -c '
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
  type=$(xcrun simctl list devicetypes -j | python3 -c '
import json, sys
ipads = [t for t in json.load(sys.stdin)["devicetypes"] if t["name"].startswith("iPad")]
ipads.sort(key=lambda t: not t["name"].startswith("iPad (10th generation)"))
print(ipads[0]["identifier"] if ipads else "")')
  [ -n "$type" ] || { echo "this Xcode has no iPad simulator" >&2; return 1; }
  xcrun simctl create "$1" "$type"
}

ios_simulator_boot() {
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
    xcrun simctl boot "$ios_device" || return 1
    ios_booted_here=1
  fi
  xcrun simctl bootstatus "$ios_device" > /dev/null || return 1
}

ios_simulator_done() {
  [ -n "$ios_booted_here" ] || return 0
  ios_booted_here=
  xcrun simctl shutdown "$ios_device"
}
