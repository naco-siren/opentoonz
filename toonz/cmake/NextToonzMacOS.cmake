# The oldest macOS the build runs on: macos_min of tools/setup/versions.env,
# for every program and library of the build. To be included before the first
# project(), which is when CMake reads it. Of no effect elsewhere.
#
# -DCMAKE_OSX_DEPLOYMENT_TARGET=... wins. A build directory from before this
# file has the variable in its cache with nothing in it: that is filled in.
# The environment's MACOSX_DEPLOYMENT_TARGET does not count: a build is not to
# depend on the shell it was made in.
if(NOT CMAKE_OSX_DEPLOYMENT_TARGET)
    file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/../../tools/setup/versions.env" _nt_macos_min
         REGEX "^macos_min=")
    string(REPLACE "macos_min=" "" _nt_macos_min "${_nt_macos_min}")
    if(NOT _nt_macos_min)
        message(FATAL_ERROR "tools/setup/versions.env has no macos_min")
    endif()
    set(CMAKE_OSX_DEPLOYMENT_TARGET "${_nt_macos_min}" CACHE STRING
        "The oldest macOS the build runs on (tools/setup/versions.env)" FORCE)
endif()
