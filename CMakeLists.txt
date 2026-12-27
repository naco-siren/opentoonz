# The one entry of the build (doc/nexttoonz_layout.md, step 6):
#
#   cmake --preset <name>        from here; the presets are in CMakePresets.json
#
# toonz/sources can still be configured on its own (cmake -S toonz/sources)
# until the next milestone; it finds the root by itself then.
cmake_minimum_required(VERSION 3.10)

include(${CMAKE_CURRENT_SOURCE_DIR}/toonz/cmake/NextToonzMacOS.cmake)
project(NextToonzRoot NONE)

set(NEXTTOONZ_ROOT ${CMAKE_CURRENT_SOURCE_DIR})
# (here as well, or ctest in the build directory finds none of the tests)
enable_testing()
add_subdirectory(toonz/sources)
