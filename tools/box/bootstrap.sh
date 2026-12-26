#!/bin/bash
# Makes a fresh Ubuntu Server ready for tools/box/run.sh, up to the container
# images. Once per machine; harmless to repeat.
#
#   tools/box/bootstrap.sh [ssh name]      (default: $NT_BOX_HOST, else nuc6)
#
# Needs a login by ssh key and sudo there. It installs git, podman and PyYAML
# from Ubuntu's own packages and lets the user's processes outlive the login;
# everything else is in ~/nexttoonz and in podman's own store (the images).

set -euo pipefail
export NT_BOX_HOST=${1:-${NT_BOX_HOST:-nuc6}}
ssh -o BatchMode=yes -o ConnectTimeout=10 "$NT_BOX_HOST" true || { echo "$NT_BOX_HOST does not answer" >&2; exit 3; }
ssh "$NT_BOX_HOST" 'bash -s' <<'REMOTE'
set -euo pipefail
export DEBIAN_FRONTEND=noninteractive
user=$(id -un)
sudo apt-get update -qq
sudo apt-get install -y -qq git podman uidmap passt fuse-overlayfs python3-yaml util-linux > /dev/null
grep -q "^$user:" /etc/subuid || sudo usermod --add-subuids 100000-165535 --add-subgids 100000-165535 "$user"
sudo loginctl enable-linger "$user"
mkdir -p ~/nexttoonz/tools ~/nexttoonz/runs
[ -d ~/nexttoonz/repo.git ] || git init -q --bare ~/nexttoonz/repo.git
echo "packages and repository ready; $(df -h --output=avail "$HOME" | tail -1 | tr -d ' ') free"
REMOTE
exec "$(dirname "$0")/run.sh" HEAD images
