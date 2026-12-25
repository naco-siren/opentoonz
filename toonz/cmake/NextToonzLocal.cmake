# What a build on a developer's machine needs from outside the repository is
# in the machine-local root's cache, local/cache (tools/setup/bootstrap.sh;
# doc/nexttoonz_layout.md, 4.8 and step 5). This fills in, from there, what
# the configure did not give:
#
#   Python3_EXECUTABLE        cache/venv/bin/python (numpy and Pillow, for the
#                             golden tests)
#   OpenCV_DIR                cache/opencv/4.10-static-x64 (x86_64 macOS)
#   NEXTTOONZ_SKIA_PACK_DIR   cache/skia-pack/<release>/<arch> (macOS), the
#                             release bootstrap.sh pins; not when
#                             unofficial-skia_DIR says to take Skia from vcpkg
#
# so that `cmake --preset dev` needs no arguments, in the main checkout and in
# every worktree. The local root is $NEXTTOONZ_LOCAL, or local/ next to git's
# common directory. Where there is none (CI) nothing happens, and whatever is
# given on the command line or is in the cache already always wins.

set(_nt_local "$ENV{NEXTTOONZ_LOCAL}")
if(NOT _nt_local)
    find_package(Git QUIET)
    if(GIT_FOUND)
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" -C "${NEXTTOONZ_ROOT}" rev-parse --path-format=absolute --git-common-dir
            OUTPUT_VARIABLE _nt_common OUTPUT_STRIP_TRAILING_WHITESPACE
            RESULT_VARIABLE _nt_rc ERROR_QUIET)
        if(_nt_rc EQUAL 0 AND _nt_common)
            get_filename_component(_nt_local "${_nt_common}/../local" ABSOLUTE)
        endif()
    endif()
endif()
set(_nt_cache "${_nt_local}/cache")

if(_nt_local AND IS_DIRECTORY "${_nt_cache}")
    set(_nt_filled)

    if(NOT DEFINED Python3_EXECUTABLE AND EXISTS "${_nt_cache}/venv/bin/python")
        set(Python3_EXECUTABLE "${_nt_cache}/venv/bin/python" CACHE FILEPATH
            "Python for the test scripts (from ${_nt_cache})")
        list(APPEND _nt_filled Python3_EXECUTABLE)
    endif()

    if(APPLE AND CMAKE_HOST_SYSTEM_PROCESSOR STREQUAL "x86_64"
       AND NOT DEFINED OpenCV_DIR
       AND EXISTS "${_nt_cache}/opencv/4.10-static-x64/lib/cmake/opencv4")
        set(OpenCV_DIR "${_nt_cache}/opencv/4.10-static-x64/lib/cmake/opencv4" CACHE PATH
            "OpenCV (from ${_nt_cache})")
        list(APPEND _nt_filled OpenCV_DIR)
    endif()

    if(APPLE AND NOT NEXTTOONZ_SKIA_PACK_DIR AND NOT DEFINED unofficial-skia_DIR)
        file(STRINGS "${NEXTTOONZ_ROOT}/tools/setup/bootstrap.sh" _nt_release
             REGEX "^skia_release=" LIMIT_COUNT 1)
        string(REGEX REPLACE "^skia_release=" "" _nt_release "${_nt_release}")
        if(CMAKE_HOST_SYSTEM_PROCESSOR STREQUAL "arm64")
            set(_nt_arch arm64)
        else()
            set(_nt_arch x64)
        endif()
        # bootstrap.sh's layout, then the one made by hand before layout step 0
        foreach(_nt_dir "${_nt_cache}/skia-pack/${_nt_release}/${_nt_arch}"
                        "${_nt_cache}/skia-pack/${_nt_release}/macos-Release-${_nt_arch}")
            file(GLOB _nt_lib "${_nt_dir}/out/*/libskia.a")
            if(_nt_release AND _nt_lib)
                set(NEXTTOONZ_SKIA_PACK_DIR "${_nt_dir}" CACHE PATH
                    "An unpacked JetBrains skia-pack release (from ${_nt_cache})")
                list(APPEND _nt_filled NEXTTOONZ_SKIA_PACK_DIR)
                break()
            endif()
        endforeach()
    endif()

    if(_nt_filled)
        list(JOIN _nt_filled ", " _nt_filled)
        message(STATUS "From ${_nt_cache}: ${_nt_filled}")
    endif()
endif()
