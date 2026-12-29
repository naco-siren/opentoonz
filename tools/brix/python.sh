#!/bin/bash
# numpy and Pillow for the tests in Python, on the Mac that runs them: the
# wheels that tools/setup/versions.env names, checked against their SHA-256
# there, unpacked into ~/nexttoonz/python/<hash of the list>. Nothing is
# installed. tools/brix/tests.py calls it; what is there already is left.
# Prints the folder; ends with 1 when a file could not be had or is another.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
. "$here/../setup/versions.env"
name=$(printf %s "$brix_wheels" | shasum -a 256 | cut -c1-12)
ssh -o BatchMode=yes -o ConnectTimeout=10 -o LogLevel=ERROR "${NT_BRIX_HOST:-brix}" bash -s "$name" <<EOF
set -euo pipefail
to=~/nexttoonz/python/\$1
if [ ! -d "\$to" ]; then
  mkdir -p ~/nexttoonz/python
  new=\$(mktemp -d ~/nexttoonz/python/new.XXXXXX)
  trap 'rm -rf "\$new"' EXIT
  mkdir "\$new/wheels" "\$new/all"
  while read -r url sum; do
    [ -n "\$url" ] || continue
    curl -fsS --retry 3 --max-time 600 -o "\$new/wheels/\${url##*/}" "\$url"
    echo "\$sum  \$new/wheels/\${url##*/}" | shasum -a 256 -c - >&2
    unzip -q "\$new/wheels/\${url##*/}" -d "\$new/all"
  done <<'WHEELS'
$brix_wheels
WHEELS
  PYTHONPATH=\$new/all /opt/local/bin/python3.14 -c 'import numpy, PIL.Image; numpy.zeros(3).sum()'
  mv "\$new/all" "\$to"
fi
echo "\$to"
EOF
