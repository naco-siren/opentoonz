# What a build on a developer's machine needs from outside the repository is
# in the machine-local root's cache, local/cache (tools/setup/bootstrap.sh;
# doc/nexttoonz_layout.md, 4.8, 4.9 and step 5). This fills in, from there,
# what the configure did not give:
#
#   Python3_EXECUTABLE        cache/venv/bin/python (numpy and Pillow, for the
#                             golden tests)
#   OpenCV_DIR                cache/opencv/<x.y>-static-x64 (x86_64 macOS)
#   NEXTTOONZ_SKIA_PACK_DIR   cache/skia-pack/<release>/<arch> (macOS); not
#                             when unofficial-skia_DIR says to take Skia from
#                             vcpkg
#
# so that `cmake --preset dev` needs no arguments, in the main checkout and in
# every worktree. The versions (the skia-pack release, OpenCV's) are read
# from tools/setup/versions.env, the list bootstrap.sh fills the cache from;
# they are written nowhere else.
#
# The local root is $NEXTTOONZ_LOCAL, or local/ next to git's common
# directory. Whatever is given on the command line or is in the cache already
# always wins. Every variable filled in is printed, with its value, and so is
# a configure that fills in nothing, so a configure log tells which copy a
# build took. -DNEXTTOONZ_USE_LOCAL=OFF turns it off; without a local root
# (CI) it does nothing, and says so.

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
    set(_nt_have_local ON)
else()
    set(_nt_have_local OFF)
endif()

option(NEXTTOONZ_USE_LOCAL
    "Fill in paths of this machine from local/cache where there is one (toonz/cmake/NextToonzLocal.cmake)"
    ON)

if(NOT NEXTTOONZ_USE_LOCAL)
    message(STATUS "NextToonzLocal: not used (NEXTTOONZ_USE_LOCAL=OFF): nothing filled in from a local cache")
elseif(NOT _nt_have_local)
    message(STATUS "NextToonzLocal: not used: no local cache (${_nt_cache}): nothing filled in")
else()
    # name=value lines of tools/setup/versions.env
    file(STRINGS "${NEXTTOONZ_ROOT}/tools/setup/versions.env" _nt_versions
         REGEX "^[a-z_0-9A-Z]+=")
    foreach(_nt_line ${_nt_versions})
        string(REGEX MATCH "^([a-z_0-9A-Z]+)=\"?([^\"]*)\"?$" _nt_m "${_nt_line}")
        set(_nt_v_${CMAKE_MATCH_1} "${CMAKE_MATCH_2}")
    endforeach()
    if(NOT _nt_v_skia_release OR NOT _nt_v_opencv_version)
        message(FATAL_ERROR "NextToonzLocal: tools/setup/versions.env has no skia_release or opencv_version")
    endif()
    string(REGEX MATCH "^[0-9]+\\.[0-9]+" _nt_opencv_xy "${_nt_v_opencv_version}")

    set(_nt_filled 0)
    macro(_nt_fill var value type doc)
        set(${var} "${value}" CACHE ${type} "${doc} (from ${_nt_cache})")
        message(STATUS "NextToonzLocal: ${var} = ${value} (from local/cache)")
        math(EXPR _nt_filled "${_nt_filled} + 1")
    endmacro()

    if(NOT DEFINED Python3_EXECUTABLE AND EXISTS "${_nt_cache}/venv/bin/python")
        _nt_fill(Python3_EXECUTABLE "${_nt_cache}/venv/bin/python" FILEPATH
                 "Python for the test scripts")
    endif()

    set(_nt_opencv "${_nt_cache}/opencv/${_nt_opencv_xy}-static-x64/lib/cmake/opencv4")
    if(APPLE AND CMAKE_HOST_SYSTEM_PROCESSOR STREQUAL "x86_64"
       AND NOT DEFINED OpenCV_DIR AND EXISTS "${_nt_opencv}")
        _nt_fill(OpenCV_DIR "${_nt_opencv}" PATH "OpenCV ${_nt_v_opencv_version}")
    endif()

    if(APPLE AND NOT NEXTTOONZ_SKIA_PACK_DIR AND NOT DEFINED unofficial-skia_DIR)
        if(CMAKE_HOST_SYSTEM_PROCESSOR STREQUAL "arm64")
            set(_nt_arch arm64)
        else()
            set(_nt_arch x64)
        endif()
        # skia_pack.sh's layout, then the one made by hand before layout step 0
        # (the same two as tools/setup/skia_pack_dir.sh)
        foreach(_nt_dir "${_nt_cache}/skia-pack/${_nt_v_skia_release}/${_nt_arch}/Skia-${_nt_v_skia_release}-macos-Release-${_nt_arch}"
                        "${_nt_cache}/skia-pack/${_nt_v_skia_release}/macos-Release-${_nt_arch}")
            file(GLOB _nt_lib "${_nt_dir}/out/*/libskia.a")
            if(_nt_lib)
                _nt_fill(NEXTTOONZ_SKIA_PACK_DIR "${_nt_dir}" PATH
                         "An unpacked JetBrains skia-pack release (${_nt_v_skia_release})")
                break()
            endif()
        endforeach()
    endif()

    # What an earlier configure filled in stays in the cache: say so, so that
    # every configure log shows which copies the build uses.
    set(_nt_kept 0)
    if(_nt_filled EQUAL 0)
        foreach(_nt_var Python3_EXECUTABLE OpenCV_DIR NEXTTOONZ_SKIA_PACK_DIR)
            if(DEFINED ${_nt_var} AND "${${_nt_var}}" MATCHES "^${_nt_cache}/")
                message(STATUS "NextToonzLocal: ${_nt_var} = ${${_nt_var}} (from local/cache, by an earlier configure)")
                math(EXPR _nt_kept "${_nt_kept} + 1")
            endif()
        endforeach()
        if(_nt_kept EQUAL 0)
            message(STATUS "NextToonzLocal: nothing filled in from ${_nt_cache} (given on the command line, or not there)")
        endif()
    endif()
endif()
