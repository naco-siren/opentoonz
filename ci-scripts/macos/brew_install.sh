#!/usr/bin/env bash
# Installs the Homebrew packages a macOS CI job needs, those the runner does
# not have yet.
#
# Usage: brew_install.sh <formula>...
#
# For CI runners only: on x86_64 it puts an old homebrew-core into the
# machine's Homebrew. Do not run it on your own Mac.
#
# On arm64 this is a plain "brew install". On x86_64 Homebrew has stopped
# making binary packages (September 2026): whatever was released since has to
# be compiled, and opencv@4 with Qt 6 and VTK behind it, boost or cmake take
# longer than a job may. The packages made before are still served, so there
# the formulae come from homebrew-core as it was at CORE_COMMIT, the day
# before the runner image 20260824.0482, with which these jobs last passed:
# the same versions, from Homebrew's own server (ghcr.io), checked by Homebrew
# against the checksums in those formulae.
#
# A newer CORE_COMMIT only works if every formula below and what it depends
# on has an Intel package there (sequoia, sonoma or older). When one has none
# the script stops before anything is compiled.

set -euo pipefail

CORE_COMMIT=229d435d9fc7d166b417e94ce66db01d6b34cf97 # 2026-08-23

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

if [ "$(uname -m)" = "x86_64" ]; then
    core="$(brew --repository)/Library/Taps/homebrew/homebrew-core"
    if [ "$(git -C "$core" rev-parse HEAD 2>/dev/null || true)" != "$CORE_COMMIT" ]; then
        if [ -e "$core" ]; then
            echo "$core is there already, at another commit" >&2
            exit 1
        fi
        git init --quiet "$core"
        git -C "$core" remote add origin https://github.com/Homebrew/homebrew-core
        git -C "$core" fetch --quiet --depth 1 origin "$CORE_COMMIT"
        git -C "$core" checkout --quiet --detach FETCH_HEAD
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
        echo "no Intel package for the formulae above at $CORE_COMMIT: not compiling them" >&2
        exit 1
    fi
fi

brew install --formula "${missing[@]}"
