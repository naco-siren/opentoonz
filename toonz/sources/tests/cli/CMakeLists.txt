# tcomposer's and tconverter's command lines (steps 11a and 11.1a of
# doc/nexttoonz_core_noqt.md): characterization tests of their exit codes,
# printed lines and written files, which steps 11c and 11.1c (the programs
# as shells over the engine API) must keep. One ctest each, cli_tcomposer
# and cli_tconverter; the scripts run every case on scratch copies of
# stuff/ and the reference project, like the golden tests.

find_package(Python3 COMPONENTS Interpreter)
if(NOT Python3_Interpreter_FOUND)
    message(STATUS "tcomposer command-line tests: Python3 not found, skipping")
    return()
endif()

# Same tcomposer and the same xvfb choice as golden/CMakeLists.txt.
if(APPLE)
    set(_tcomposer "$<TARGET_FILE_DIR:OpenToonz>/tcomposer")
    set(_tconverter "$<TARGET_FILE_DIR:OpenToonz>/tconverter")
else()
    set(_tcomposer "$<TARGET_FILE:tcomposer>")
    set(_tconverter "$<TARGET_FILE:tconverter>")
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
