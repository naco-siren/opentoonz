#!/bin/bash
# Builds the part of the core that is off Qt, with the core tests that need
# no more, for iPadOS and, for the simulator, runs them (see ../ios_gtest.sh).
# The file lists are read from the CMake lists the WITH_QT=OFF build uses
# (TNZCORE_NOQT_SOURCES in tnzcore/CMakeLists.txt, IMAGE_NOQT_SOURCES in
# image/CMakeLists.txt and NEXTTOONZ_CORE_NOQT_TEST_SOURCES in
# tests/CMakeLists.txt), so this builds what that build does. Since step 8d
# of doc/nexttoonz_core_noqt.md that includes the vector images, drawn by
# Skia: tnzcanvas, tnzskia, colorfx, the pli reader and LZ4 come along.
# Since step 12f tnzext too (its SOURCES in tnzext/CMakeLists.txt), with
# SuperLU 4.1 compiled from thirdparty (the lists of superlu41/CMakeLists.txt)
# and BLAS from Accelerate, as on macOS.
# Since step 13a LZO, as minilzo from thirdparty; since 13e the sound library.
# Since step 14e the image formats, with libjpeg (libjpeg-turbo 2.0.6, no
# SIMD), libpng 1.6.21 and libtiff 4.0.3 compiled from thirdparty (decision
# Q14-D: nothing downloaded); libtiff's configuration headers are those the
# desktop build's configure made there (the CI job builds libtiff first).
#
#   run_ios_noqt.sh <simulator|device> <googletest source dir> <work dir> \
#       <skia dir>
#
# <skia dir> is an unpacked JetBrains skia-pack archive for the matching
# target (iosSim-Release-x64 on an Intel Mac, iosSim-Release-arm64 on Apple
# Silicon, ios-Release-arm64 for a real iPad; ci-scripts/skia/skia_pack.sh).
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
sources=$here/../..
mode=$1
gtest=$2
work=$3
skia=$4
lib=$(ls "$skia"/out/*/libskia.a)
# Boost's headers (header only here): where the build found them, given by
# noqt_test.sh, or Homebrew's. Searched last, as the folder may hold others.
boost=${NEXTTOONZ_BOOST_INCLUDE:-$(brew --prefix boost 2>/dev/null)/include}

# The entries of a set(<name> ...) block of a CMakeLists.txt, one per line.
cmake_list() {
  sed -n "/^set($2\$/,/^)/p" "$1" | sed '1d;$d' | sed 's/^ *//'
}

files=()
while read -r f; do files+=("$sources/tnzcore/$f"); done \
  < <(cmake_list "$sources/tnzcore/CMakeLists.txt" TNZCORE_NOQT_SOURCES)
while read -r f; do files+=("$sources/image/$f"); done \
  < <(cmake_list "$sources/image/CMakeLists.txt" IMAGE_NOQT_SOURCES)
while read -r f; do files+=("$sources/tnzbase/$f"); done \
  < <(cmake_list "$sources/tnzbase/CMakeLists.txt" TNZBASE_NOQT_SOURCES)
while read -r f; do files+=("$sources/tnzext/$f"); done \
  < <(cmake_list "$sources/tnzext/CMakeLists.txt" SOURCES)
while read -r f; do files+=("$sources/sound/$f"); done \
  < <(cmake_list "$sources/sound/CMakeLists.txt" SOURCES)
while read -r f; do files+=("${f/\$\{CMAKE_CURRENT_SOURCE_DIR\}/$sources/tests}"); done \
  < <(cmake_list "$sources/tests/CMakeLists.txt" NEXTTOONZ_CORE_NOQT_TEST_SOURCES)
files+=("$sources"/colorfx/colorfx.cpp "$sources"/colorfx/colorfxutils.cpp
        "$sources"/colorfx/rasterstyles.cpp "$sources"/colorfx/regionstyles.cpp
        "$sources"/colorfx/strokestyles.cpp
        "$sources"/colorfx/flowlinestrokestyle.cpp
        "$sources"/tnzcanvas/*.cpp "$sources"/tnzskia/*.cpp)

# LZ4 (the image cache's codec) from the tree, compiled as C.
case "$mode" in
  simulator) sdk=iphonesimulator; arch=$(uname -m); min=-mios-simulator-version-min=15.0 ;;
  device)    sdk=iphoneos;        arch=arm64;       min=-miphoneos-version-min=15.0 ;;
esac
lz4=$sources/../../thirdparty/Lz4/Lz4_131/lib
mkdir -p "$work/$mode/lz4"
for c in lz4 lz4frame lz4hc xxhash; do
  xcrun --sdk "$sdk" clang -arch "$arch" "$min" -O2 -c "$lz4/$c.c" \
      -o "$work/$mode/lz4/$c.o"
done

# LZO since step 13a (tnzcore's tcodec.cpp, in the process): minilzo from
# the tree, LZO 2.03's lzo1x_1 in one file; tcodec.cpp includes minilzo.h
# under NEXTTOONZ_MINILZO.
minilzo=$sources/../../thirdparty/lzo/2.03/minilzo
lzoinc=$sources/../../thirdparty/lzo/2.03/include/lzo
mkdir -p "$work/$mode/lzo"
xcrun --sdk "$sdk" clang -arch "$arch" "$min" -O2 -w -I"$minilzo" -I"$lzoinc" \
    -c "$minilzo/minilzo.c" -o "$work/$mode/lzo/minilzo.o"

third=$sources/../../thirdparty

# libjpeg-turbo 2.0.6 (tnzcore's jpg, libtiff's JPEG compression) from the
# tree: its CMake build does not configure for iOS from this trimmed copy, so
# its sources are compiled here with the configuration it writes, without
# SIMD (jsimd_none.c).
jpegsrc=$third/libjpeg-turbo/libjpeg-turbo-2.0.6
jpeginc=$work/$mode/jpeg/include
mkdir -p "$work/$mode/jpeg" "$jpeginc"
cat > "$jpeginc/jconfig.h" <<'EOF'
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
cat > "$jpeginc/jconfigint.h" <<'EOF'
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
  xcrun --sdk "$sdk" clang -arch "$arch" "$min" -O2 -w -I"$jpeginc" \
      -I"$jpegsrc" -c "$jpegsrc/$c.c" -o "$work/$mode/jpeg/$c.o"
done

# libpng 1.6.21 from the tree, with its prebuilt configuration and without
# the ARM NEON code (its sources are in arm/, not compiled here).
pngsrc=$third/libpng-1.6.21
mkdir -p "$work/$mode/png"
cp "$pngsrc/scripts/pnglibconf.h.prebuilt" "$work/$mode/png/pnglibconf.h"
for c in png pngerror pngget pngmem pngpread pngread pngrio pngrtran \
         pngrutil pngset pngtrans pngwio pngwrite pngwtran pngwutil; do
  # (math.h first: on Apple's SDKs libpng 1.6.21 asks for the classic Mac
  # OS <fp.h> otherwise)
  xcrun --sdk "$sdk" clang -arch "$arch" "$min" -O2 -w -DPNG_ARM_NEON_OPT=0 \
      -include math.h \
      -I"$work/$mode/png" -I"$pngsrc" -c "$pngsrc/$c.c" \
      -o "$work/$mode/png/$c.o"
done

# libtiff 4.0.3 from the tree (patched: TIFFReadRGBATile_64 and friends),
# configured by the desktop build (tif_config.h, tiffconf.h are not in git).
tiffsrc=$third/tiff-4.0.3/libtiff
if [ ! -f "$tiffsrc/tif_config.h" ] || [ ! -f "$tiffsrc/tiffconf.h" ]; then
  echo "run ./configure in thirdparty/tiff-4.0.3 first (as the desktop build does)" >&2
  exit 1
fi
mkdir -p "$work/$mode/tiff"
for c in "$tiffsrc"/tif_*.c; do
  case "$(basename "$c")" in
    tif_win32.c|tif_jpeg_12.c) continue ;;
  esac
  xcrun --sdk "$sdk" clang -arch "$arch" "$min" -O2 -w -I"$tiffsrc" \
      -I"$jpeginc" -I"$jpegsrc" -c "$c" \
      -o "$work/$mode/tiff/$(basename "${c%.c}").o"
done

# The C files of the lists above (since step 14e: the image library's
# compatibility, quantel and tzp code, tnzcore's tfile_io.c and filebmp.c),
# compiled as C: ios_gtest.sh compiles what it is given as C++.
rm -rf "$work/$mode/c"  # (the objects are linked by a wildcard)
mkdir -p "$work/$mode/c"
cxxfiles=()
for f in "${files[@]}"; do
  case "$f" in
    # the image library's copy of tnzcore's tfile_io.c (the same on Apple):
    # one program here, so one copy
    "$sources/image/compatibility/tfile_io.c") ;;
    *.c)
      o=$(echo "${f#$sources/}" | tr '/' '_')
      xcrun --sdk "$sdk" clang -arch "$arch" "$min" -O2 -w \
          -DMACOSX -Di386 -D__MACOS__ -DTNZ_LITTLE_ENDIAN=1 -Dx64 \
          -I"$sources/include" -I"$tiffsrc" -I"$jpeginc" -I"$jpegsrc" \
          -c "$f" -o "$work/$mode/c/${o%.c}.o" ;;
    *) cxxfiles+=("$f") ;;
  esac
done
files=("${cxxfiles[@]}")

# SuperLU 4.1 (tnzext's solver) from the tree, compiled as C: the files of
# superlu41/CMakeLists.txt, several to a line there.
slu=$sources/../../thirdparty/superlu/SuperLU_4.1/SRC
mkdir -p "$work/$mode/superlu"
for list in SLU41_ALLAUX SLU41_DLUSRC; do
  while read -r line; do
    for c in $line; do
      # as superlu41/CMakeLists.txt builds it: pre-C99 code, gnu90
      xcrun --sdk "$sdk" clang -arch "$arch" "$min" -O2 -w -std=gnu90 \
          -DPRNTlevel=0 -DNDEBUG -I"$slu" \
          -c "$slu/$c" -o "$work/$mode/superlu/${c%.c}.o"
    done
  done < <(cmake_list "$sources/superlu41/CMakeLists.txt" "$list")
done

# The macros of the Apple desktop build (toonz/sources/CMakeLists.txt):
# tnztypes.h picks the integer types by platform, and tmachine.h the order
# of a pixel's channels (BGRM, by i386), which is what Skia draws in.
# Every library is compiled into one program, so each library's *_EXPORTS
# is on; tnzext's (plasticskeleton.h) also brings in the definitions of
# tcg's mesh templates, which nothing else instantiates.
exec "$here/../ios_gtest.sh" "$mode" "$gtest" "$work" nexttoonz_core_noqt_tests -- \
    -DMACOSX -Di386 -D__MACOS__ -DTNZ_LITTLE_ENDIAN=1 -Dx64 \
    -DTNZCORE_EXPORTS -DTCOLOR_EXPORTS -DTGEOMETRY_EXPORTS -DTVECTORIMAGE_EXPORTS -DTSOUND_EXPORTS -DTSYSTEM_EXPORTS -DTNZEXT_EXPORTS -DSOUND_EXPORTS \
    -DIMAGE_EXPORTS -DTNZIMAGE_DLL \
    -DTNZCANVAS_STATIC -DTNZSKIA_STATIC -DSK_RELEASE -DSK_GANESH -DSK_METAL \
    -DNEXTTOONZ_WITH_SKIA \
    -DNEXTTOONZ_MINILZO \
    -DNEXTTOONZ_FIXTURE_DIR="\"$sources/tests/fixtures/reference_project\"" \
    -DNEXTTOONZ_CORE_DATA_DIR="\"$sources/tests/core/data\"" \
    -I"$sources/include" -I"$sources/common/flash" -I"$lz4" -I"$skia" \
    -I"$slu" -I"$minilzo" -I"$lzoinc" -I"$sources/sound" \
    -I"$jpeginc" -I"$jpegsrc" -I"$work/$mode/png" -I"$pngsrc" -I"$tiffsrc" \
    -I"$third/tinyexr" \
    -idirafter "$boost" \
    "${files[@]}" "$work/$mode"/lz4/*.o "$work/$mode"/lzo/*.o "$work/$mode"/superlu/*.o \
    "$work/$mode"/jpeg/*.o "$work/$mode"/png/*.o "$work/$mode"/tiff/*.o \
    "$work/$mode"/c/*.o \
    "$lib" -lz -liconv \
    -framework CoreFoundation -framework CoreGraphics -framework CoreText \
    -framework Foundation -framework Metal -framework UIKit \
    -framework Accelerate
