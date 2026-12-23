# tcomposer's, tconverter's and tcleanup's command lines (steps 11a, 11.1a
# and 11.2a of doc/nexttoonz_core_noqt.md): characterization tests of their
# exit codes, printed lines and written files, which steps 11c, 11.1c and
# 11.2c (the programs as shells over the engine API) must keep. One ctest
# each, cli_tcomposer, cli_tconverter and cli_tcleanup; the scripts run
# every case on scratch copies of stuff/ and the reference project, like
# the golden tests.

find_package(Python3 COMPONENTS Interpreter)
if(NOT Python3_Interpreter_FOUND)
    message(STATUS "tcomposer command-line tests: Python3 not found, skipping")
    return()
endif()

# Same tcomposer and the same xvfb choice as golden/CMakeLists.txt.
if(APPLE)
    set(_tcomposer "$<TARGET_FILE_DIR:OpenToonz>/tcomposer")
    set(_tconverter "$<TARGET_FILE_DIR:OpenToonz>/tconverter")
    set(_tcleanup "$<TARGET_FILE_DIR:OpenToonz>/tcleanup")
else()
    set(_tcomposer "$<TARGET_FILE:tcomposer>")
    set(_tconverter "$<TARGET_FILE:tconverter>")
    set(_tcleanup "$<TARGET_FILE:tcleanup>")
endif()
set(_xvfb_arg)
if(NEXTTOONZ_GOLDEN_XVFB AND XVFB_RUN)
    set(_xvfb_arg --xvfb)
endif()

# Whether tcomposer has its assertions (no NDEBUG, as in the sanitizer
# build): an unreadable input frame then stops it (see the test).
string(TOUPPER "${CMAKE_BUILD_TYPE}" _build_type)
set(_assertions_arg)
if(NOT "${CMAKE_CXX_FLAGS} ${CMAKE_CXX_FLAGS_${_build_type}}" MATCHES "-DNDEBUG")
    set(_assertions_arg --assertions)
endif()

# Built with the sanitizers: LeakSanitizer then exits with 1 where a
# program leaks on its way out (an error path).
set(_sanitizers_arg)
if("${CMAKE_CXX_FLAGS} ${CMAKE_CXX_FLAGS_${_build_type}}" MATCHES "-fsanitize=")
    set(_sanitizers_arg --sanitizers)
endif()

add_test(
    NAME cli_tcomposer
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_tcomposer_cli.py
        --tcomposer ${_tcomposer}
        --stuff ${CMAKE_SOURCE_DIR}/../../stuff
        --project ${CMAKE_CURRENT_SOURCE_DIR}/../fixtures/reference_project
        --work ${CMAKE_BINARY_DIR}/cli
        ${_xvfb_arg}
        ${_assertions_arg}
)
set_tests_properties(cli_tcomposer PROPERTIES LABELS "cli" TIMEOUT 900)

# tconverter's command line (step 11.1a): the same way, for steps 11.1b
# and 11.1c (tconverter as a shell over the engine API).
add_test(
    NAME cli_tconverter
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_tconverter_cli.py
        --tconverter ${_tconverter}
        --stuff ${CMAKE_SOURCE_DIR}/../../stuff
        --project ${CMAKE_CURRENT_SOURCE_DIR}/../fixtures/reference_project
        --work ${CMAKE_BINARY_DIR}/cli_tconverter
        ${_xvfb_arg}
        ${_assertions_arg}
        ${_sanitizers_arg}
)
set_tests_properties(cli_tconverter PROPERTIES LABELS "cli" TIMEOUT 900)

# tcleanup's command line (step 11.2a): the same way, for steps 11.2b and
# 11.2c (tcleanup as a shell over the engine API). Every test cleans up a
# fresh copy of the reference project.
add_test(
    NAME cli_tcleanup
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_tcleanup_cli.py
        --tcleanup ${_tcleanup}
        --stuff ${CMAKE_SOURCE_DIR}/../../stuff
        --project ${CMAKE_CURRENT_SOURCE_DIR}/../fixtures/reference_project
        --work ${CMAKE_BINARY_DIR}/cli_tcleanup
        ${_xvfb_arg}
        ${_assertions_arg}
        ${_sanitizers_arg}
)
# The sanitizer builds take 380 s, and over 900 s on a busy machine (the
# Linux VM, 2026-12-23): twice as long for them. The property wins over the
# --timeout of ctest in workflow_sanitizers.yml and tools/vm/test.sh.
if(_sanitizers_arg)
    set(_tcleanup_timeout 1800)
else()
    set(_tcleanup_timeout 900)
endif()
set_tests_properties(cli_tcleanup PROPERTIES LABELS "cli"
    TIMEOUT ${_tcleanup_timeout})
