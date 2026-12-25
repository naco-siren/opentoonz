#!/usr/bin/env bash
# Installs the Homebrew packages a macOS CI job needs, those the runner does
# not have yet.
#
# Usage: brew_install.sh <formula>...
#
# For CI runners only: it puts an old homebrew-core into the machine's
# Homebrew. Do not run it on your own Mac.
#
# The formulae come from homebrew-core as it was at CORE_COMMIT, and the
# packages from Homebrew's own server (ghcr.io), checked by Homebrew against
# the checksums in those formulae. Without that the versions are those of the
# list of formulae frozen in the runner image, and change with the image:
#
# - x86_64: Homebrew has stopped making binary packages (September 2026).
#   Whatever was released since has to be compiled, and opencv@4 with Qt 6
#   and VTK behind it, boost or cmake take longer than a job may. The commit
#   is of the day before the runner image 20260824.0482, with which these
#   jobs last passed.
# - arm64: the image 20261215.0602 came with ffmpeg 9.1_1 and an opencv@4
#   (4.14.0_15) built for the ffmpeg before it: every program that loads
#   OpenCV stopped with "Symbol not found: _av_hwdevice_get_hwframe_constraints".
#   The commit is the one with opencv@4 built again (4.14.0_16), a few hours
#   after that image's list: the other packages are the same there.
#
# To move a commit: every formula the workflows name and what it depends on
# needs a binary package there for the runner's macOS (x86_64: sequoia, sonoma
# or older, so not later than August 2026; arm64: sequoia). When one has none
# the script stops before anything is compiled. For arm64 take one no older
# than the runner image's own packages, which are left as they are when newer.

set -euo pipefail

CORE_URL=https://github.com/Homebrew/homebrew-core
case "$(uname -m)" in
    x86_64) CORE_COMMIT=229d435d9fc7d166b417e94ce66db01d6b34cf97 ;; # 2026-08-23
    *)      CORE_COMMIT=7d04e118daec620e8a6e55a44151468046c9b16d ;; # 2026-12-15
esac

if [ "${CI:-}" != "true" ]; then
    echo "$0 is for CI runners: it would change this machine's Homebrew" >&2
    exit 2
fi

export HOMEBREW_NO_AUTO_UPDATE=1
export HOMEBREW_NO_ASK=1

missing=()
for pkg in "$@"; do
    if brew ls --versions "$pkg"; then
        continue
    fi
    missing+=("$pkg")
done
if [ ${#missing[@]} -eq 0 ]; then
    echo "nothing to install"
    exit 0
fi
echo "to install: ${missing[*]}"

core="$(brew --repository)/Library/Taps/homebrew/homebrew-core"
if [ "$(git -C "$core" rev-parse HEAD 2>/dev/null || true)" != "$CORE_COMMIT" ]; then
    # The Intel images made since 2026-12-07 have one, at a commit of theirs.
    git init --quiet "$core"
    git -C "$core" remote get-url origin >/dev/null 2>&1 ||
        git -C "$core" remote add origin "$CORE_URL"
    git -C "$core" fetch --quiet --depth 1 "$CORE_URL" "$CORE_COMMIT"
    git -C "$core" checkout --quiet --force --detach FETCH_HEAD
fi
export HOMEBREW_NO_INSTALL_FROM_API=1
# The runner's own packages may be newer: leave them, and do not rebuild
# what depends on the ones installed here.
export HOMEBREW_NO_INSTALL_UPGRADE=1
export HOMEBREW_NO_INSTALLED_DEPENDENTS_CHECK=1
export HOMEBREW_NO_INSTALL_CLEANUP=1

plan="$(brew install --formula --dry-run "${missing[@]}" 2>&1)" || {
    echo "$plan" >&2
    exit 1
}
echo "$plan"
if grep -q "would build from source" <<<"$plan"; then
    echo "no binary package for the formulae above at $CORE_COMMIT: not compiling them" >&2
    exit 1
fi

# A download from ghcr.io sometimes fails on the runners: try again then,
# up to three times (from upstream f58c46d84), but not on any other error.
log="$(mktemp)"
trap 'rm -f "$log"' EXIT
for attempt in 1 2 3; do
    if brew install --formula "${missing[@]}" 2>&1 | tee "$log"; then
        exit 0
    fi
    if [ "$attempt" = 3 ] ||
        ! grep -Eqi 'download failed|failed to download|curl: [(]|connection reset' "$log"; then
        exit 1
    fi
    echo "::warning::brew install failed to download (attempt $attempt), trying again"
    sleep $((attempt * 10))
done
