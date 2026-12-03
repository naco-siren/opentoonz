#!/bin/bash
# Runs inside the VM: ci-scripts/noqt/check_typeinfo.sh (no class of the
# same name in two libraries, known issue 84) on the asan build and, when
# there is one, the build without Qt.
# usage: typeinfo.sh                 NT_NOQT_BUILD: default $NT_CLONE/toonz/build-noqt
set -uo pipefail
here=$(cd "$(dirname "$0")" && pwd)
. "$here/env.sh"
NT_NOQT_BUILD=${NT_NOQT_BUILD:-$NT_CLONE/toonz/build-noqt}
NT_NOQT_BUILD=${NT_NOQT_BUILD/#\~/$HOME}
rc=0
for b in "$NT_BUILD" "$NT_NOQT_BUILD"; do
    [ -d "$b" ] || { echo "$b: no build there, skipped"; continue; }
    echo "--- $b"
    "$NT_CLONE/ci-scripts/noqt/check_typeinfo.sh" "$b" || rc=1
done
exit $rc
