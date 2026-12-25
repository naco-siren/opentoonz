# Fails if a core library (core/, doc/nexttoonz_layout.md, step 9) has a
# folder of the repository outside core/ and thirdparty/ on its include path:
# the headers of the UI libraries and the programs must not be reachable
# from the core, so that including one does not compile. Run by ctest (see
# ../CMakeLists.txt).
#
#   -DLIST=<file>     one line per core target: <target>=<dir>;<dir>;...
#                     (written by toonz/sources/CMakeLists.txt)
#   -DROOT=<dir>      the repository
#   -DBINARY=<dir>    the build directory (generated headers are fine)

file(STRINGS "${LIST}" _lines)
if(NOT _lines)
    message(FATAL_ERROR "no core targets in ${LIST}")
endif()

set(_bad "")
set(_count 0)
foreach(_line ${_lines})
    string(FIND "${_line}" "=" _eq)
    string(SUBSTRING "${_line}" 0 ${_eq} _target)
    math(EXPR _eq "${_eq} + 1")
    string(SUBSTRING "${_line}" ${_eq} -1 _dirs)
    math(EXPR _count "${_count} + 1")
    foreach(_dir ${_dirs})
        get_filename_component(_dir "${_dir}" ABSOLUTE)
        string(FIND "${_dir}/" "${ROOT}/" _in_root)
        string(FIND "${_dir}/" "${BINARY}/" _in_build)
        string(FIND "${_dir}/" "${ROOT}/core/" _in_core)
        string(FIND "${_dir}/" "${ROOT}/thirdparty/" _in_third)
        string(FIND "${_dir}/" "${ROOT}/local/" _in_local)
        if(_in_root EQUAL 0 AND NOT _in_build EQUAL 0 AND NOT _in_core EQUAL 0
           AND NOT _in_third EQUAL 0 AND NOT _in_local EQUAL 0)
            list(APPEND _bad "${_target}: ${_dir}")
        endif()
    endforeach()
endforeach()

if(_bad)
    string(REPLACE ";" "\n  " _bad "${_bad}")
    message(FATAL_ERROR "include folders of core libraries outside core/:\n  ${_bad}")
endif()
message(STATUS "${_count} core targets, all their include folders in core/, thirdparty/ or the build")
