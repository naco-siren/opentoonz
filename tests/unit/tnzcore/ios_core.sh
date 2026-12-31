# The part of the core that is off Qt, compiled for iPadOS (sourced, not
# run): by run_ios_noqt.sh for the core tests and by tools/ios/run_demo.sh
# for the iPad demo shell (step 14.1 of doc/nexttoonz_core_noqt.md).
#
#   . ios_core.sh <simulator|device> <work dir> <skia dir>
#
# Builds, under <work dir>/<mode>/, the third-party code from the tree (LZ4,
# SuperLU 4.1, libjpeg-turbo, libpng, libtiff) and the core's own
# sources as objects, and sets for the caller:
#   ios_sdk ios_arch ios_min   the SDK, architecture and deployment flag
#   ios_cxx                    the C++ compiler command (array)
#   ios_core_flags             the core's defines and include directories
#                              (array), for code that uses its headers
#   ios_core_objects           every object of the core (array)
#   ios_core_libs              what to link them with (array)
#
# The file lists are read from each library's CMakeLists.txt (SOURCES, the
# one list of every build since step 20g), so this builds what the desktop
# does, but its additions on Windows and for OpenCV: the vector images drawn by Skia
# (tnzcanvas, tnzskia, colorfx, since step 8d), tnzext (12f), the
# sound library (13e) and the image formats with libjpeg, libpng and libtiff
# (14e; decision Q14-D: from the tree, nothing downloaded), toonzlib (18e),
# stdfx without its OpenCV fxs and the engine API (19h), the tools.
#
# Objects are compiled again when their source, or any header of the tree,
# is newer than they are; several at a time.
#
# libmypaint's sources come from the machine-local cache
# (tools/mypaint/libmypaint_src.sh, which says how to get them there).
#
# <skia dir> is an unpacked JetBrains skia-pack archive for the matching
# target (iosSim-Release-x64 on an Intel Mac, iosSim-Release-arm64 on Apple
# Silicon, ios-Release-arm64 for a real iPad; ci-scripts/skia/skia_pack.sh).

ios_mode=$1
ios_work=$2
ios_skia=$3

ios_here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
ios_sources=$(cd "$ios_here/../../../toonz/sources" && pwd)
# the core libraries (doc/nexttoonz_layout.md, step 9)
ios_core=$(cd "$ios_here/../../../core" && pwd)
ios_third=$(cd "$ios_sources/../../thirdparty" && pwd)
ios_skia_lib=$(ls "$ios_skia"/out/*/libskia.a)
# Boost's headers (header only here): where the build found them, given by
# noqt_test.sh, or Homebrew's. Searched last, as the folder may hold others.
ios_boost=${NEXTTOONZ_BOOST_INCLUDE:-$(brew --prefix boost 2>/dev/null)/include}

case "$ios_mode" in
  simulator) ios_sdk=iphonesimulator; ios_arch=$(uname -m); ios_min=-mios-simulator-version-min=15.0 ;;
  device)    ios_sdk=iphoneos;        ios_arch=arm64;       ios_min=-miphoneos-version-min=15.0 ;;
  *) echo "the mode must be simulator or device" >&2; return 2 ;;
esac
ios_out=$ios_work/$ios_mode
mkdir -p "$ios_out"
ios_jobs=$(sysctl -n hw.ncpu 2>/dev/null || echo 4)

ios_cc=(xcrun --sdk "$ios_sdk" clang -arch "$ios_arch" "$ios_min" -O2 -w)
ios_cxx=(xcrun --sdk "$ios_sdk" clang++ -arch "$ios_arch" "$ios_min" -std=c++17 -O2 -DNDEBUG)

# The entries of a set(<name> ...) block of a CMakeLists.txt, one per line.
ios_cmake_list() {
  sed -n "/^ *set($2\$/,/^ *)/p" "$1" | sed '1d;$d' | sed 's/^ *//'
}

# The newest header of the tree: an object older than it is compiled again.
if [ -f "$ios_out/.stamp" ]; then
  ios_newest_header=$(find "$ios_core" -name '*.h' -newer "$ios_out/.stamp" \
      -print -quit)
else
  ios_newest_header=all
fi

# ios_compile <cc|cxx> <object dir> <flags file> <sources...>: the sources
# whose object is missing or out of date, several at a time.
ios_compile() {
  local lang=$1 dir=$2 flags=$3
  shift 3
  mkdir -p "$dir"
  # the compiler, with the flags file, as a script of its own for xargs
  local script=$dir.compile.sh
  {
    echo '#!/bin/sh'
    printf 'exec'
    if [ "$lang" = cc ]; then printf ' %q' "${ios_cc[@]}"; else printf ' %q' "${ios_cxx[@]}"; fi
    printf ' %q -c "$1" -o "$2"\n' "@$flags"
  } > "$script"
  chmod +x "$script"
  local list=$dir.todo
  : > "$list"
  local src obj
  for src in "$@"; do
    obj=$dir/$(echo "${src#$ios_core/}" | tr '/' '_')
    obj=${obj%.*}.o
    if [ ! -f "$obj" ] || [ "$src" -nt "$obj" ] || [ -n "$ios_newest_header" ]; then
      printf '%s\n%s\n' "$src" "$obj" >> "$list"
    fi
  done
  # (each pair of lines is a source and its object)
  xargs -P "$ios_jobs" -n 2 "$script" < "$list" || return 1
  rm -f "$list"
}

# The tree's third-party code; compiled once (it does not change).
ios_once() {  # ios_once <object> <compiler command...>
  local obj=$1
  shift
  [ -f "$obj" ] || "$@" -o "$obj"
}

# LZ4 (the image cache's codec), as C.
ios_lz4=$ios_third/Lz4/Lz4_131/lib
mkdir -p "$ios_out/lz4"
for c in lz4 lz4frame lz4hc xxhash; do
  ios_once "$ios_out/lz4/$c.o" "${ios_cc[@]}" -c "$ios_lz4/$c.c"
done

# SuperLU 4.1 (tnzext's solver), as C: the files of superlu41/CMakeLists.txt,
# several to a line there, as it builds them (pre-C99 code, gnu90).
ios_slu=$ios_third/superlu/SuperLU_4.1/SRC
mkdir -p "$ios_out/superlu"
for list in SLU41_ALLAUX SLU41_DLUSRC; do
  while read -r line; do
    for c in $line; do
      ios_once "$ios_out/superlu/${c%.c}.o" "${ios_cc[@]}" -std=gnu90 \
          -DPRNTlevel=0 -DNDEBUG -I"$ios_slu" -c "$ios_slu/$c"
    done
  done < <(ios_cmake_list "$ios_sources/superlu41/CMakeLists.txt" "$list")
done

# libjpeg-turbo 2.0.6 (tnzcore's jpg, libtiff's JPEG compression): its CMake
# build does not configure for iOS from this trimmed copy, so its sources are
# compiled here with the configuration it writes, without SIMD
# (jsimd_none.c).
ios_jpegsrc=$ios_third/libjpeg-turbo/libjpeg-turbo-2.0.6
ios_jpeginc=$ios_out/jpeg/include
mkdir -p "$ios_out/jpeg" "$ios_jpeginc"
cat > "$ios_jpeginc/jconfig.h" <<'EOF'
#define JPEG_LIB_VERSION 62
#define LIBJPEG_TURBO_VERSION 2.0.6
#define LIBJPEG_TURBO_VERSION_NUMBER 2000006
#define C_ARITH_CODING_SUPPORTED 1
#define D_ARITH_CODING_SUPPORTED 1
#define MEM_SRCDST_SUPPORTED 1
#define BITS_IN_JSAMPLE 8
#define HAVE_LOCALE_H 1
#define HAVE_STDDEF_H 1
#define HAVE_STDLIB_H 1
#define NEED_SYS_TYPES_H 1
#define HAVE_UNSIGNED_CHAR 1
#define HAVE_UNSIGNED_SHORT 1
EOF
cat > "$ios_jpeginc/jconfigint.h" <<'EOF'
#define BUILD "nexttoonz"
#undef inline
#define INLINE __inline__ __attribute__((always_inline))
#define THREAD_LOCAL
#define PACKAGE_NAME "libjpeg-turbo"
#define VERSION "2.0.6"
#define SIZEOF_SIZE_T 8
#define HAVE_BUILTIN_CTZL
EOF
for c in jcapimin jcapistd jccoefct jccolor jcdctmgr jchuff jcicc jcinit \
         jcmainct jcmarker jcmaster jcomapi jcparam jcphuff jcprepct jcsample \
         jctrans jdapimin jdapistd jdatadst jdatasrc jdcoefct jdcolor jddctmgr \
         jdhuff jdicc jdinput jdmainct jdmarker jdmaster jdmerge jdphuff \
         jdpostct jdsample jdtrans jerror jfdctflt jfdctfst jfdctint jidctflt \
         jidctfst jidctint jidctred jquant1 jquant2 jutils jmemmgr jmemnobs \
         jaricom jcarith jdarith jsimd_none; do
  ios_once "$ios_out/jpeg/$c.o" "${ios_cc[@]}" -I"$ios_jpeginc" \
      -I"$ios_jpegsrc" -c "$ios_jpegsrc/$c.c"
done

# libpng 1.6.21, with its prebuilt configuration and without the ARM NEON
# code (in arm/, not compiled); math.h first, or on Apple's SDKs it asks for
# the classic Mac OS <fp.h>.
ios_pngsrc=$ios_third/libpng-1.6.21
mkdir -p "$ios_out/png"
cp "$ios_pngsrc/scripts/pnglibconf.h.prebuilt" "$ios_out/png/pnglibconf.h"
for c in png pngerror pngget pngmem pngpread pngread pngrio pngrtran \
         pngrutil pngset pngtrans pngwio pngwrite pngwtran pngwutil; do
  ios_once "$ios_out/png/$c.o" "${ios_cc[@]}" -DPNG_ARM_NEON_OPT=0 \
      -include math.h -I"$ios_out/png" -I"$ios_pngsrc" -c "$ios_pngsrc/$c.c"
done

# libtiff 4.0.3 (patched: TIFFReadRGBATile_64 and friends), configured by
# the desktop build (tif_config.h, tiffconf.h are not in git).
ios_tiffsrc=$ios_third/tiff-4.0.3/libtiff
if [ ! -f "$ios_tiffsrc/tif_config.h" ] || [ ! -f "$ios_tiffsrc/tiffconf.h" ]; then
  echo "libtiff is not configured: run ./configure --disable-lzma --disable-jbig in thirdparty/tiff-4.0.3 first, as the desktop build does" >&2
  return 1
fi
mkdir -p "$ios_out/tiff"
# configured again since they were compiled: all of them again
find "$ios_out/tiff" -name '*.o' ! -newer "$ios_tiffsrc/tif_config.h" -delete
find "$ios_out/tiff" -name '*.o' ! -newer "$ios_tiffsrc/tiffconf.h" -delete
for c in "$ios_tiffsrc"/tif_*.c; do
  case "$(basename "$c")" in
    tif_win32.c|tif_jpeg_12.c) continue ;;
  esac
  ios_once "$ios_out/tiff/$(basename "${c%.c}").o" "${ios_cc[@]}" \
      -I"$ios_tiffsrc" -I"$ios_jpeginc" -I"$ios_jpegsrc" -c "$c"
done

# libmypaint (the full-colour brush, MyPaint styles): the brush engine, as
# thirdparty/libmypaint/embedded/CMakeLists.txt has it, without json-c, glib
# and gettext, with the compile options given there.
ios_embedded=$ios_third/libmypaint/embedded
ios_mypaint=$("$ios_here/../../../tools/mypaint/libmypaint_src.sh" | tail -n 1)
[ -f "$ios_mypaint/mypaint-brush.c" ] || return 1
mkdir -p "$ios_out/mypaint"
for c in $(ios_cmake_list "$ios_embedded/CMakeLists.txt" SOURCES); do
  ios_once "$ios_out/mypaint/${c%.c}.o" "${ios_cc[@]}" -DNDEBUG \
      -ffp-contract=off -I"$ios_embedded" -c "$ios_mypaint/$c"
done

# The core's own sources.
ios_core_files=()
while read -r f; do ios_core_files+=("$ios_core/tnzcore/$f"); done \
  < <(ios_cmake_list "$ios_core/tnzcore/CMakeLists.txt" SOURCES)
while read -r f; do ios_core_files+=("$ios_core/image/$f"); done \
  < <(ios_cmake_list "$ios_core/image/CMakeLists.txt" SOURCES)
while read -r f; do ios_core_files+=("$ios_core/tnzbase/$f"); done \
  < <(ios_cmake_list "$ios_core/tnzbase/CMakeLists.txt" SOURCES)
while read -r f; do ios_core_files+=("$ios_core/tnzext/$f"); done \
  < <(ios_cmake_list "$ios_core/tnzext/CMakeLists.txt" SOURCES)
while read -r f; do ios_core_files+=("$ios_core/sound/$f"); done \
  < <(ios_cmake_list "$ios_core/sound/CMakeLists.txt" SOURCES)
ios_core_files+=("$ios_core"/colorfx/colorfx.cpp "$ios_core"/colorfx/colorfxutils.cpp
                 "$ios_core"/colorfx/rasterstyles.cpp "$ios_core"/colorfx/regionstyles.cpp
                 "$ios_core"/colorfx/strokestyles.cpp
                 "$ios_core"/colorfx/flowlinestrokestyle.cpp
                 "$ios_core"/canvas/*.cpp "$ios_core"/canvas-skia/*.cpp)
# toonzlib since step 18e
while read -r f; do ios_core_files+=("$ios_core/toonzlib/$f"); done \
  < <(ios_cmake_list "$ios_core/toonzlib/CMakeLists.txt" SOURCES)
# the tools, since they are off Qt (doc/nexttoonz_native_shell_tools.md)
while read -r f; do ios_core_files+=("$ios_core/tnztools/$f"); done \
  < <(ios_cmake_list "$ios_core/tnztools/CMakeLists.txt" SOURCES)

# stdfx since step 19h: its effects without OpenCV (SOURCES),
# with kiss_fft from the tree; and the engine API, which renders with them
# (decision Q19-F (a)).
ios_kiss=$ios_third/kiss_fft
while read -r f; do
  case "$f" in
    '${SDKROOT}'/*) ios_core_files+=("$ios_third/${f#'${SDKROOT}'/}") ;;
    *) ios_core_files+=("$ios_core/stdfx/$f") ;;
  esac
done < <(ios_cmake_list "$ios_core/stdfx/CMakeLists.txt" SOURCES)
while read -r f; do ios_core_files+=("$ios_core/engine/$f"); done \
  < <(ios_cmake_list "$ios_core/engine/CMakeLists.txt" SOURCES)
# and what the native shells have in common
while read -r f; do ios_core_files+=("$ios_core/shell/$f"); done \
  < <(ios_cmake_list "$ios_core/shell/CMakeLists.txt" SOURCES)

# The macros of the Apple desktop build (toonz/sources/CMakeLists.txt):
# tnztypes.h picks the integer types by platform, and tmachine.h the order
# of a pixel's channels (BGRM, by i386), which is what Skia draws in.
# Everything is linked into one program, so each library's *_EXPORTS is on;
# tnzext's (plasticskeleton.h) also brings in the definitions of tcg's mesh
# templates, which nothing else instantiates.
ios_core_flags=(
    -DMACOSX -Di386 -D__MACOS__ -DTNZ_LITTLE_ENDIAN=1 -Dx64
    -DTNZCORE_EXPORTS -DTCOLOR_EXPORTS -DTGEOMETRY_EXPORTS -DTVECTORIMAGE_EXPORTS
    -DTSOUND_EXPORTS -DTSYSTEM_EXPORTS -DTNZEXT_EXPORTS -DSOUND_EXPORTS
    -DIMAGE_EXPORTS -DTNZIMAGE_DLL -DTNZBASE_EXPORTS -DTOONZLIB_EXPORTS
    -DTNZSTDFX_EXPORTS -DNT_ENGINE_BUILD -DTNZTOOLS_EXPORTS -DTNZSHELL_EXPORTS
    -DNEXTTOONZ_EMBEDDED_LIBMYPAINT -DNEXTTOONZ_WITH_TOONZLIB_STYLES
    -DTNZCANVAS_STATIC -DTNZSKIA_STATIC -DSK_RELEASE -DSK_GANESH -DSK_METAL
    -DNEXTTOONZ_WITH_SKIA
    -I"$ios_core/tcg/include" -I"$ios_core/canvas/include"
    -I"$ios_core/canvas-skia/include" -I"$ios_core/tnzcore/include"
    -I"$ios_core/tnzbase/include" -I"$ios_core/tnzext/include"
    -I"$ios_core/image/include" -I"$ios_core/sound/include"
    -I"$ios_core/colorfx/include" -I"$ios_core/toonzlib/include"
    -I"$ios_core/stdfx/include" -I"$ios_core/fxplugins/include"
    -I"$ios_core/engine/include" -I"$ios_core/shell/include"
    -I"$ios_core/tnztools/include"
    -I"$ios_core/tnztools/include/tools" -I"$ios_lz4"
    -I"$ios_skia" -I"$ios_slu"
    -I"$ios_core/stdfx" -I"$ios_kiss" -I"$ios_core/engine"
    -I"$ios_core/sound" -I"$ios_jpeginc" -I"$ios_jpegsrc" -I"$ios_out/png"
    -I"$ios_pngsrc" -I"$ios_tiffsrc" -I"$ios_third/tinyexr"
    -isystem "$ios_mypaint" -idirafter "$ios_boost"
)
# the flags as a response file, for the compiler runs of ios_compile
ios_flags_file=$ios_out/core.flags
: > "$ios_flags_file"
for f in "${ios_core_flags[@]}"; do printf '"%s"\n' "$f" >> "$ios_flags_file"; done

# Their C files (the image library's compatibility, quantel and tzp code,
# tnzcore's tfile_io.c and filebmp.c) as C, the rest as C++. The image
# library's tfile_io.c is a copy of tnzcore's (the same on Apple): one
# program here, so one copy.
ios_c_files=()
ios_cxx_files=()
for f in "${ios_core_files[@]}"; do
  case "$f" in
    "$ios_core/image/compatibility/tfile_io.c") ;;
    *.c) ios_c_files+=("$f") ;;
    *) ios_cxx_files+=("$f") ;;
  esac
done
ios_compile cc "$ios_out/c" "$ios_flags_file" "${ios_c_files[@]}" || return 1
ios_compile cxx "$ios_out/core" "$ios_flags_file" "${ios_cxx_files[@]}" || return 1
# and what is written with the system's frameworks, Objective-C++
cp "$ios_flags_file" "$ios_out/apple.flags"
echo '-fobjc-arc' >> "$ios_out/apple.flags"
ios_apple_files=("$ios_core"/shell/shellmovie_apple.mm
                 "$ios_core"/shell/shellsound_apple.mm)
ios_compile cxx "$ios_out/apple" "$ios_out/apple.flags" "${ios_apple_files[@]}" || return 1
touch "$ios_out/.stamp"

ios_core_objects=()
for f in "${ios_c_files[@]}"; do
  o=$(echo "${f#$ios_core/}" | tr '/' '_'); ios_core_objects+=("$ios_out/c/${o%.*}.o")
done
for f in "${ios_cxx_files[@]}"; do
  o=$(echo "${f#$ios_core/}" | tr '/' '_'); ios_core_objects+=("$ios_out/core/${o%.*}.o")
done
for f in "${ios_apple_files[@]}"; do
  o=$(echo "${f#$ios_core/}" | tr '/' '_'); ios_core_objects+=("$ios_out/apple/${o%.*}.o")
done
ios_core_objects+=("$ios_out"/lz4/*.o "$ios_out"/superlu/*.o
                   "$ios_out"/jpeg/*.o "$ios_out"/png/*.o "$ios_out"/tiff/*.o
                   "$ios_out"/mypaint/*.o)

ios_core_libs=(
    "$ios_skia_lib" -lz -liconv
    -framework CoreFoundation -framework CoreGraphics -framework CoreText
    -framework Foundation -framework Metal -framework UIKit
    -framework Accelerate -framework AVFoundation -framework CoreMedia
    -framework CoreVideo
)
