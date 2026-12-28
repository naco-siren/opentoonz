# The oldest macOS the build runs on: macos_min of tools/setup/versions.env,
# for every program and library of the build. To be included before the first
# project(), which is when CMake reads it. Of no effect elsewhere.
#
# -DCMAKE_OSX_DEPLOYMENT_TARGET=... wins. What this file has put into the cache
# of a build directory follows versions.env when that changes; so does the
# nothing of a directory from before this file, and the 13.0 it wrote when it
# did not note yet that it had.
# The environment's MACOSX_DEPLOYMENT_TARGET does not count: a build is not to
# depend on the shell it was made in.
file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/../../tools/setup/versions.env" _nt_macos_min
     REGEX "^macos_min=")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
             "${CMAKE_CURRENT_LIST_DIR}/../../tools/setup/versions.env")
string(REPLACE "macos_min=" "" _nt_macos_min "${_nt_macos_min}")
if(NOT _nt_macos_min)
    message(FATAL_ERROR "tools/setup/versions.env has no macos_min")
endif()
if(NOT DEFINED NEXTTOONZ_MACOS_MIN)
    set(NEXTTOONZ_MACOS_MIN "13.0")
endif()
if(NOT CMAKE_OSX_DEPLOYMENT_TARGET OR
   CMAKE_OSX_DEPLOYMENT_TARGET STREQUAL NEXTTOONZ_MACOS_MIN)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "${_nt_macos_min}" CACHE STRING
        "The oldest macOS the build runs on (tools/setup/versions.env)" FORCE)
endif()
set(NEXTTOONZ_MACOS_MIN "${_nt_macos_min}" CACHE INTERNAL
    "The macos_min that CMAKE_OSX_DEPLOYMENT_TARGET was last set from")
