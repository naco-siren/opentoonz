# tcomposer's command line (step 11a of doc/nexttoonz_core_noqt.md):
# characterization tests of its exit codes, printed lines and written files,
# which step 11c (tcomposer as a shell over the engine API) must keep. One
# ctest, "cli_tcomposer"; test_tcomposer_cli.py runs every case on scratch
# copies of stuff/ and the reference project, like the golden tests.

find_package(Python3 COMPONENTS Interpreter)
if(NOT Python3_Interpreter_FOUND)
    message(STATUS "tcomposer command-line tests: Python3 not found, skipping")
    return()
endif()

# Same tcomposer and the same xvfb choice as golden/CMakeLists.txt.
if(APPLE)
    set(_tcomposer "$<TARGET_FILE_DIR:OpenToonz>/tcomposer")
else()
    set(_tcomposer "$<TARGET_FILE:tcomposer>")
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
