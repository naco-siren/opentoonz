set(HEADERS
    sgi/tiio_sgi.h
    pli/pli_io.h
    pli/tiio_pli.h
    tga/tiio_tga.h
    compatibility/inforegion.h
    compatibility/tfile_io.h
    compatibility/tnz4.h
    quantel/filequantel.h
    quantel/filequantelP.h
    quantel/tiio_quantel.h
    png/tiio_png.h
    psd/tiio_psd.h
    svg/tiio_svg.h
    tzl/tiio_tzl.h
    include/tnzimage.h
    mesh/tiio_mesh.h
    exr/tinyexr_otmod.h
    exr/tiio_exr.h
    tzm/tiio_tzm.h
)

set(SOURCES
    tiio.cpp
    sgi/filesgi.cpp
    pli/pli_io.cpp
    pli/tags.cpp
    pli/tiio_pli.cpp
    tga/tiio_tga.cpp
    compatibility/inforegion.c
    compatibility/tfile_io.c
    compatibility/tnz4.c
    compatibility/tnz4_cpp.cpp
    quantel/filequantel.c
    quantel/tiio_quantel.cpp
    png/tiio_png.cpp
    psd/tiio_psd.cpp
    svg/tiio_svg.cpp
    tzl/tiio_tzl.cpp
    mesh/tiio_mesh.cpp
    exr/tiio_exr.cpp
    tzm/tiio_tzm.cpp
    tif/tiio_tif.cpp
    tzp/tiio_plt.cpp
    tzp/tiio_tzp.cpp
    tzp/toonzrle.cpp
    tzp/avl.c
)


# Can't build this on FreeBSD: libtiff requires internal API access.
# Probably some one get luck to fix this.
# (The iPad build reads the list above a line a file, tests/unit/tnzcore/ios_core.sh,
# so they are taken out here.)
if(NOT BUILD_TARGET_BSD)
    set(HEADERS ${HEADERS}
        tif/tiio_tif.h
        tzp/tiio_plt.h
        tzp/tiio_tzp.h
        tzp/toonztags.h
    )
else()
    list(REMOVE_ITEM SOURCES tif/tiio_tif.cpp tzp/tiio_plt.cpp
        tzp/tiio_tzp.cpp tzp/toonzrle.cpp tzp/avl.c)
endif()


# mov and 3gp are read and written through ffmpeg (${NEXTTOONZ_ROOT}/toonz/sources/ffmpegio/image/ffmpeg/); the QuickTime
# readers and writers and their proxies to t32bitsrv were deleted in step
# 13b of doc/nexttoonz_core_noqt.md.
if(BUILD_TARGET_WIN)
    set(HEADERS ${HEADERS}
        avi/tiio_avi.h
    )
    set(SOURCES ${SOURCES}
        avi/tiio_avi.cpp
    )
endif()

# One library, with Qt in the build or without (WITH_QT=OFF), since step 20g
# of doc/nexttoonz_core_noqt.md.
add_library(image SHARED ${HEADERS} ${SOURCES})

if(WITH_TRANSLATION)
    # The formats through ffmpeg are built by ffmpegio since step 13d of
    # doc/nexttoonz_core_noqt.md, the sprite sheet since step 14d; their
    # strings stay in image's translations (image.ts), where they have always
    # been.
    add_translation(image ${HEADERS} ${SOURCES}
        ${NEXTTOONZ_ROOT}/toonz/sources/ffmpegio/image/sprite/tiio_sprite.h ${NEXTTOONZ_ROOT}/toonz/sources/ffmpegio/image/sprite/tiio_sprite.cpp
        ${NEXTTOONZ_ROOT}/toonz/sources/ffmpegio/image/ffmpeg/tiio_gif.h ${NEXTTOONZ_ROOT}/toonz/sources/ffmpegio/image/ffmpeg/tiio_webm.h ${NEXTTOONZ_ROOT}/toonz/sources/ffmpegio/image/ffmpeg/tiio_apng.h
        ${NEXTTOONZ_ROOT}/toonz/sources/ffmpegio/image/ffmpeg/tiio_mp4.h ${NEXTTOONZ_ROOT}/toonz/sources/ffmpegio/image/ffmpeg/tiio_ffmpeg.h ${NEXTTOONZ_ROOT}/toonz/sources/ffmpegio/image/ffmpeg/tiio_ff_mov.h
        ${NEXTTOONZ_ROOT}/toonz/sources/ffmpegio/image/ffmpeg/tiio_gif.cpp ${NEXTTOONZ_ROOT}/toonz/sources/ffmpegio/image/ffmpeg/tiio_webm.cpp ${NEXTTOONZ_ROOT}/toonz/sources/ffmpegio/image/ffmpeg/tiio_apng.cpp
        ${NEXTTOONZ_ROOT}/toonz/sources/ffmpegio/image/ffmpeg/tiio_mp4.cpp ${NEXTTOONZ_ROOT}/toonz/sources/ffmpegio/image/ffmpeg/tiio_ffmpeg.cpp ${NEXTTOONZ_ROOT}/toonz/sources/ffmpegio/image/ffmpeg/tiio_ff_mov.cpp)
    add_compile_translations_command(image image)
endif()

add_definitions(
    -DTNZIMAGE_DLL
    -D_USRDLL
    -DIMAGE_EXPORTS
)

if(BUILD_ENV_APPLE)
    set(CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS} -Wl,-install_name,@executable_path/libimage.dylib")
    add_dependencies(image tnzcore)
endif()

message("subdir: image")
message("Bin: " ${CMAKE_CURRENT_BINARY_DIR})

# Not SYSTEM on Apple: see the note on TIFF_INCLUDE_DIR in the top-level
# CMakeLists.txt.
if(NOT BUILD_ENV_APPLE)
    include_directories(
        SYSTEM
        ${TIFF_INCLUDE_DIR}
    )
endif()

if(NOT BUILD_TARGET_BSD)
    include_directories(
        ${SDKROOT}/LibJPEG/jpeg-9
    )
endif()


if(BUILD_ENV_MSVC)
    include_directories(
        SYSTEM
        ${SDKROOT}/libpng-1.6.21
    )
endif()

include_directories(
    ${SDKROOT}/tinyexr
)


# tnzcore only since step 14c of doc/nexttoonz_core_noqt.md: the psd reader
# no longer reads Preferences (toonzlib), and nothing used tnzbase.
set(TNZLIBS tnzcore)


if(BUILD_ENV_MSVC)
    set(EXTRA_LIBS
        ${TNZLIBS}
        vfw32.lib
    )
elseif(BUILD_ENV_APPLE)
    set(EXTRA_LIBS
        ${TNZLIBS}
        # psd layer names without Qt (psd/tiio_psd.cpp); glibc has iconv
        iconv
    )
elseif(BUILD_ENV_UNIXLIKE)
    # Generic Unix
    set(EXTRA_LIBS
        ${TNZLIBS}
    )

    if(BUILD_TARGET_WIN)
        set(EXTRA_LIBS ${EXTRA_LIBS} -lvfw32)
    endif()
endif()

# No Qt since step 20e of doc/nexttoonz_core_noqt.md, but on Windows, for avi
if(BUILD_TARGET_WIN)
    target_link_libraries(image Qt5::Core)
endif()
target_link_libraries(image ${Z_LIB} ${JPEG_LIB} ${TIFF_LIB} ${PNG_LIB} ${EXTRA_LIBS})
