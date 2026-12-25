#!/usr/bin/env bash
# Cherry-picks upstream OpenToonz commits onto the current branch across the
# layout's moves (doc/nexttoonz_layout.md 5.7): with no rename limit and a 25%
# rename threshold, as merge.sh merges, so a change to a file that moved lands
# at its new place.
#
# Measured on 2026-12-25 with upstream fixes that are already merged (each
# reverted, then picked back; the result equal to HEAD): changes to moved files
# land in core/ by themselves; a file upstream adds to a folder that moved
# whole (toonzlib/) is put in core/ with a "file location" conflict to confirm;
# a header upstream adds to a folder that was split (toonz/sources/include,
# include/toonz) stays at the old path. That last kind is listed at the end:
# if a core library includes it, move it to core/<lib>/include/ (the core does
# not see toonz/sources/include, so the build says so); tools/layout/owners.py
# says who owns the files around it.
#
# Usage: tools/upstream/pick.sh [--dry-run] <commit>...
#   --dry-run  no change to the work tree or the branch: git merge-tree with
#              the same settings, one commit at a time on HEAD, and the same
#              summary
# Without --dry-run: git cherry-pick -x, stopping at the first conflict as
# cherry-pick does (finish with git cherry-pick --continue or --abort).

set -euo pipefail
dry=0
if [ "${1:-}" = --dry-run ]; then dry=1; shift; fi
[ $# -gt 0 ] || { sed -n '2,23p' "$0" | sed 's/^# \{0,1\}//'; exit 2; }
cd "$(git rev-parse --show-toplevel)"

settings=(-c merge.renameLimit=0)
renames=(-X find-renames=25%)

# Added paths that no new-layout folder would hold
stray() {
    grep -E '^(toonz/sources/include/|toonz/sources/(common|tnzcore|tnzbase|tnzext|toonzlib|image|sound|colorfx|stdfx|fxplugins|engine|tnzcanvas|tnzskia|tests)/)' || true
}

status=0
for c in "$@"; do
    c=$(git rev-parse --verify "$c^{commit}")
    echo "== $(git log -1 --format='%h %s' "$c")"
    if [ $dry = 1 ]; then
        set +e
        out=$(git "${settings[@]}" merge-tree --write-tree "${renames[@]}" --name-only \
                  --merge-base="$c^" HEAD "$c")
        rc=$?
        set -e
        tree=$(printf '%s\n' "$out" | head -1)
        printf '%s\n' "$out" | sed -n '/^$/,$p' | grep -E '^CONFLICT' || true
        [ $rc = 0 ] && echo "clean" || { echo "conflicts"; status=1; }
        echo "changes:"
        git diff --name-status HEAD "$tree" | sed 's/^/  /'
        added=$(git diff --name-only --diff-filter=A HEAD "$tree" | stray)
    else
        if ! git "${settings[@]}" cherry-pick -x "${renames[@]}" "$c"; then
            echo "stopped at $c: resolve, then git cherry-pick --continue (or --abort)"
            git status --short | sed 's/^/  /'
            added=$(git diff --name-only --cached --diff-filter=A | stray)
            [ -z "$added" ] || { echo "added at an old-layout path (see the header of $0):"; echo "$added" | sed 's/^/  /'; }
            exit 1
        fi
        added=$(git diff --name-only --diff-filter=A HEAD~1 HEAD | stray)
    fi
    if [ -n "$added" ]; then
        echo "added at an old-layout path (see the header of $0):"
        echo "$added" | sed 's/^/  /'
    fi
done
exit $status
