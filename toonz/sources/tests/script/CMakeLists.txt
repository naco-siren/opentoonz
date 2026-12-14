# The scripts (QtScript bindings, toonzlib's scriptbinding*.cpp and
# scriptengine.cpp) pinned before step 19b moves them out of toonzlib
# (step 19a of doc/nexttoonz_core_noqt.md): scripts run through
# ScriptEngine on the reference project, their output pinned
# (data/<test>.txt), and a .toonzscript file run end to end as the
# application runs one given on its command line. The toonzlib tests'
# environment (../toonzlib/toonzlib_test_main.cpp) with a QGuiApplication on
# Qt's offscreen platform: CI runs them.

file(GLOB NEXTTOONZ_SCRIPT_TEST_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/test_*.cpp
)

add_executable(nexttoonz_script_tests
    ../toonzlib/toonzlib_test_main.cpp
    ../toonzlib/toonzlib_test_env.h
    ${NEXTTOONZ_SCRIPT_TEST_SOURCES}
)

target_include_directories(nexttoonz_script_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../toonzlib
)

target_compile_definitions(nexttoonz_script_tests
    PRIVATE
        NEXTTOONZ_SCRIPT_TESTS
        NEXTTOONZ_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../fixtures/reference_project"
        NEXTTOONZ_STUFF_DIR="${CMAKE_SOURCE_DIR}/../../stuff"
        NEXTTOONZ_TOONZLIB_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data"
        NEXTTOONZ_SCRIPT_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data"
)

target_link_libraries(nexttoonz_script_tests
    PRIVATE
        tnzqt
        toonzscript
        toonzlib
        image
        tnzstdfx
        colorfx
        tnzglview
        tnzext
        tnzbase
        tnzcore
        ffmpegio
        sound
        Qt5::Core
        Qt5::Gui
        Qt5::Script
        GTest::gtest
)

nexttoonz_stage_runtime(nexttoonz_script_tests
    tnzqt toonzscript toonzlib image tnzstdfx tnzstdfxgl colorfx tnzglview tnzext tnzbase tnzcore
    ffmpegio sound
)

gtest_discover_tests(nexttoonz_script_tests
    TEST_PREFIX "script."
    PROPERTIES LABELS script
    DISCOVERY_TIMEOUT 60
)

# the GPU fxs (loadShaderInterfaces() in the main), out of stdfx since
# step 19e
target_link_libraries(nexttoonz_script_tests PRIVATE tnzstdfxgl)
