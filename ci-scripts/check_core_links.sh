#!/bin/bash
# The core links neither Qt nor OpenGL, in the default build too (steps 17.1f
# and 20g of doc/nexttoonz_core_noqt.md, decisions Q17-B and Q20): not Qt, not
# the desktop's OpenGL, GLU or GLEW, and none of the libraries above the core,
# which have them (tnzqt, tnzscanner, tnzglview, toonzglview, tnzglcanvas,
# tnzstdfxgl and up). What it needs of them the programs install
# (TnzQt::installServices(), TGLView::install()...).
#
#   ci-scripts/check_core_links.sh <build dir>
#   ci-scripts/check_core_links.sh --product <program, library or .app>...
#
# The second form is for the products of the native shells, which are the core
# and the shell in one: the iPad demo today (tools/ios/run_demo.sh calls it),
# the AppKit program (NextToonzNative.app), the UIKit one when it is there
# (step 11 of doc/nexttoonz_phase3_canvas.md). OpenGL ES counts as OpenGL. Of a .app every
# program and library in it is checked; of a program also the libraries it
# links by a path relative to itself or a build's own, and theirs. Until the
# shells are there the test programs of the core and the tools stand for them
# (nexttoonz_tools_tests, on macOS and the iPad): what a shell links, less the
# shell.
#
# The tools (tnztools) are of the core since the split of
# doc/nexttoonz_native_shell_tools.md. What of them is made of Qt (tnztoolsqt:
# the option bars, the type tool) draws without OpenGL too, so it links nothing
# that has it and uses nothing of the desktop OpenGL drawing (step 7 of
# doc/nexttoonz_phase3_canvas.md).
#
# And nothing we give away holds the LZO library, which is under the GPL: the
# .tlv files are read and written by core/tnzcore/trasterimage/tlzo.cpp
# (doc/nexttoonz_macos_min.md, section 5). Every library and program of a build
# is looked at for its functions, linked or inside.
#
# Windows's tnzcore, toonzlib and image still link Qt (known issue 103).
set -eu

# What a program or library links itself: otool -L on macOS (without its own
# name), the NEEDED entries on Linux (ldd would also list what others bring).
links() {
    if [ "$(uname)" = Darwin ]; then
        local own
        own=$(otool -D "$1" | tail -n +2)
        otool -L "$1" | tail -n +2 | grep -vF "${own:-no name of its own}" || true
    else
        readelf -d "$1" | grep NEEDED || true
    fi
}

# And what it leaves to others: a shared library on Linux links with
# undefined symbols. Qt's classes (a Q and a capital; not our own names that
# only have one in them) and OpenGL's functions.
undefined() {
    { nm -D -u "$1" 2>/dev/null || nm -u "$1"; } |
        sed -E 's/^ *U +//; s/^ +//; s/@.*$//; s/^__Z/_Z/' | c++filt
}

# The LZO library: loaded, or its functions inside (their names stay in what
# is not stripped; its copyright text does in any case)
lzo() {
    links "$1" | grep -E 'liblzo|minilzo' ||
        { nm "$1" 2>/dev/null; nm -D "$1" 2>/dev/null; } | grep -E '[ _](__)?lzo(1[a-z]?|2a)?[0-9a-z]*_[a-z0-9_]+$' ||
        LC_ALL=C grep -a -o -E 'LZO (real-time )?data compression library' "$1"
}

frameworks='Qt[A-Za-z]*\.framework|libQt|OpenGL(ES)?\.framework|GLUT\.framework|libGL\.|libGLU|libGLEW|libGLX|libglut|libOpenGL'
symbols='^(non-virtual thunk to |vtable for |typeinfo for |typeinfo name for )?Q[A-Z][A-Za-z]*(::|$)|^q(t_|Register|Warning|Debug|Fatal)|^_?(gl[A-Z]|glu[A-Z]|glew)'
bad=0

# Of a program on macOS, itself and the libraries of ours it brings, each once:
# those named by @rpath, @executable_path or @loader_path, found by their names
# next to it or in the folders its rpaths name.
closure() {
    [ "$(uname)" = Darwin ] || { echo "$1"; return; }
    local todo=("$1") seen=" $1 " file name dir found where
    where="$(dirname "$1")
$(otool -l "$1" | sed -n 's/^ *path \(.*\) (offset.*/\1/p')"
    while [ ${#todo[@]} -gt 0 ]; do
        file=${todo[0]}
        todo=("${todo[@]:1}")
        echo "$file"
        while read -r name; do
            found=
            while read -r dir; do
                dir=${dir/@executable_path/$(dirname "$1")}
                dir=${dir/@loader_path/$(dirname "$file")}
                [ -f "$dir/${name##*/}" ] && { found=$dir/${name##*/}; break; }
            done <<< "$where"
            [ -n "$found" ] || { echo "$file: no $name" >&2; return 1; }
            case "$seen" in *" $found "*) continue ;; esac
            seen="$seen$found "
            todo+=("$found")
        done < <(otool -L "$file" | tail -n +2 | sed -E 's/^[[:space:]]+//; s/ \(.*//' |
                     grep '^@' | grep -vxF "$(otool -D "$file" | tail -n +2)")
    done
}

if [ "$1" = --product ]; then
    shift
    files=()
    for product in "$@"; do
        [ -e "$product" ] || { echo "no $product" >&2; exit 1; }
        if [ -d "$product" ]; then
            list=$(find "$product" -type f -exec sh -c \
                'file -b "$1" | grep -q "Mach-O" && echo "$1"' _ {} \;)
        else
            list=$(closure "$product")
        fi
        [ -n "$list" ] || { echo "no program in $product" >&2; exit 1; }
        while read -r file; do files+=("$file"); done <<< "$list"
    done
    for file in "${files[@]}"; do
        if links "$file" | grep -E "$frameworks"; then
            echo "$file links Qt or OpenGL (above)" >&2
            bad=1
        fi
        if undefined "$file" | grep -E "$symbols"; then
            echo "$file uses Qt or OpenGL (above)" >&2
            bad=1
        fi
        if lzo "$file"; then
            echo "$file has the LZO library (above)" >&2
            bad=1
        fi
    done
    [ "$bad" = 0 ] || exit 1
    echo "ok: $# native products (${#files[@]} programs and libraries), no Qt, no OpenGL, no LZO"
    exit 0
fi

build=$1
core="tnzcore tnzcanvas tnzskia tnzbase tnzext toonzlib image sound colorfx
      tnzstdfx nexttoonzengine tnzfxplugins tnztools"
above='tnzqt|tnzscanner|tnzglview|toonzglview|tnzglcanvas|tnzstdfxgl|toonzqt|toonzscript|tnztoolsqt|tfarm|ffmpegio'
checked=0
for name in $core; do
    lib=$(find "$build" \( -name "lib$name.dylib" -o -name "lib$name.so" \) \
        -type f | head -1)
    if [ -z "$lib" ]; then
        # tnzskia is built with WITH_SKIA only
        [ "$name" = tnzskia ] && continue
        echo "no lib$name in $build" >&2
        bad=1
        continue
    fi
    if links "$lib" | grep -E "$frameworks|lib($above)\."; then
        echo "lib$name links Qt, OpenGL or a library above the core (above)" >&2
        bad=1
    fi
    if undefined "$lib" | grep -E "$symbols"; then
        echo "lib$name uses Qt or OpenGL (above)" >&2
        bad=1
    fi
    checked=$((checked + 1))
done

# (not in a build of the core alone)
tools=$(find "$build" \( -name "libtnztoolsqt.dylib" -o -name "libtnztoolsqt.so" \) \
    -type f | head -1)
gl='OpenGL(ES)?\.framework|GLUT\.framework|libQt5OpenGL|libGL\.|libGLU|libGLEW|libGLX|libglut|libOpenGL|lib(tnzglview|toonzglview|tnzglcanvas|tnzstdfxgl)\.'
if [ -n "$tools" ]; then
    if links "$tools" | grep -E "$gl"; then
        echo "libtnztoolsqt links OpenGL (above)" >&2
        bad=1
    fi
    if undefined "$tools" |
        grep -E '^_?(t?gl[A-Z]|glu[A-Z]|glew)|(^| )(QGL|QOpenGL|TOfflineGL|TGl|TGL)'; then
        echo "libtnztoolsqt uses OpenGL (above)" >&2
        bad=1
    fi
fi

all=0
while read -r file; do
    if lzo "$file"; then
        echo "$file has the LZO library (above)" >&2
        bad=1
    fi
    all=$((all + 1))
done < <(find "$build" -type f \( -name '*.dylib' -o -name '*.so' -o -name '*.so.*' -o -perm -u+x \) \
    ! -path '*/CMakeFiles/*' -exec sh -c \
    'file -b "$1" | grep -qE "Mach-O|ELF" && echo "$1"' _ {} \;)

[ "$bad" = 0 ] || exit 1
echo "ok: $checked core libraries, no Qt, no OpenGL${tools:+; the Qt side of the tools, no OpenGL}; $all programs and libraries, no LZO"
