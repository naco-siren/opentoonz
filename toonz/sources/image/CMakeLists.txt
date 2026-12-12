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
    ../include/tnzimage.h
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
    psd/tiio_psd_qt.cpp
    svg/tiio_svg.cpp
    tzl/tiio_tzl.cpp
    mesh/tiio_mesh.cpp
    exr/tiio_exr.cpp
    tzm/tiio_tzm.cpp
)


# Can't build this on FreeBSD: libtiff requires internal API access.
# Probably some one get luck to fix this.
if(NOT BUILD_TARGET_BSD)
    set(HEADERS ${HEADERS}
        tif/tiio_tif.h
        tzp/tiio_plt.h
        tzp/tiio_tzp.h
        tzp/toonztags.h
    )
    set(SOURCES ${SOURCES}
        tif/tiio_tif.cpp
        tzp/tiio_plt.cpp
        tzp/tiio_tzp.cpp
        tzp/toonzrle.cpp
        tzp/avl.c
    )
endif()


# mov and 3gp are read and written through ffmpeg (ffmpeg/); the QuickTime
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

# The sources that build without Qt (doc/nexttoonz_core_noqt.md): since
# step 20b every format but avi (Windows only); the *_qt.cpp files are the
# build with Qt's. With WITH_QT=OFF the image library is made of
# these alone.
set(IMAGE_NOQT_SOURCES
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
if(BUILD_TARGET_BSD)
    # (not built there, see SOURCES; tests/core/run_ios_noqt.sh reads the
    # list above a line a file, so they are taken out here)
    list(REMOVE_ITEM IMAGE_NOQT_SOURCES tif/tiio_tif.cpp tzp/tiio_plt.cpp
        tzp/tiio_tzp.cpp tzp/toonzrle.cpp tzp/avl.c)
endif()
foreach(_source ${IMAGE_NOQT_SOURCES})
    if(NOT _source IN_LIST SOURCES)
        message(FATAL_ERROR "IMAGE_NOQT_SOURCES: ${_source} is not in SOURCES")
    endif()
endforeach()

if(NOT WITH_QT)
    # what the build with Qt sets below: tinyexr's headers, and libtiff's
    # (on Apple the top-level CMakeLists.txt sets it, not as SYSTEM)
    include_directories(${SDKROOT}/tinyexr)
    if(NOT BUILD_ENV_APPLE)
        include_directories(SYSTEM ${TIFF_INCLUDE_DIR})
    endif()
    add_library(image SHARED ${IMAGE_NOQT_SOURCES})
    target_compile_definitions(image PRIVATE TNZIMAGE_DLL _USRDLL IMAGE_EXPORTS)
    if(BUILD_ENV_APPLE)
        set_target_properties(image PROPERTIES
            INSTALL_NAME_DIR "@executable_path"
            BUILD_WITH_INSTALL_NAME_DIR ON
        )
        # the psd layer names (psd/tiio_psd.cpp); glibc has iconv
        target_link_libraries(image iconv)
    endif()
    target_link_libraries(image tnzcore ${Z_LIB} ${TIFF_LIB} ${PNG_LIB})
    return()
endif()

add_library(image SHARED ${HEADERS} ${SOURCES})

if(WITH_TRANSLATION)
    # The formats through ffmpeg are built by ffmpegio since step 13d of
    # doc/nexttoonz_core_noqt.md, the sprite sheet since step 14d; their
    # strings stay in image's translations (image.ts), where they have always
    # been.
    add_translation(image ${HEADERS} ${SOURCES}
        sprite/tiio_sprite.h sprite/tiio_sprite.cpp
        ffmpeg/tiio_gif.h ffmpeg/tiio_webm.h ffmpeg/tiio_apng.h
        ffmpeg/tiio_mp4.h ffmpeg/tiio_ffmpeg.h ffmpeg/tiio_ff_mov.h
        ffmpeg/tiio_gif.cpp ffmpeg/tiio_webm.cpp ffmpeg/tiio_apng.cpp
        ffmpeg/tiio_mp4.cpp ffmpeg/tiio_ffmpeg.cpp ffmpeg/tiio_ff_mov.cpp)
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
_find_toonz_library(TNZLIBS "tnzcore")


if(BUILD_ENV_MSVC)
    set(EXTRA_LIBS
        ${TNZLIBS}
        vfw32.lib
    )
elseif(BUILD_ENV_APPLE)
    if(PLATFORM EQUAL 32)
        find_library(CORE_SERVICES_LIB CoreServices)
        set(OSX_10_6_SDK_PATH "")
        if(NOT OSX_10_6_SDK_PATH)
            message(FATAL_ERROR "Set variable 'OSX_10_6_SDK_PATH'")
        endif()
        find_library(QD_LIB
            NAMES QD
            PATHS OSX10_6_SDK_PATH
        )
        set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -F ${OSX_10_6_SDK_PATH}")
    endif()
    set(EXTRA_LIBS
        Qt5::Widgets
        ${TNZLIBS}
        # psd layer names without Qt (psd/tiio_psd.cpp); glibc has iconv
        iconv
        ${CARBON_LIB}
        ${CORE_SERVICES_LIB}
        ${QD_LIB}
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

# Qt only for psd/tiio_psd_qt.cpp and, on Windows, avi (step 20b of
# doc/nexttoonz_core_noqt.md: not Gui, Network, GLUT nor OpenGL, which
# nothing here uses)
target_link_libraries(image Qt5::Core ${Z_LIB} ${JPEG_LIB} ${TIFF_LIB} ${PNG_LIB} ${EXTRA_LIBS})
