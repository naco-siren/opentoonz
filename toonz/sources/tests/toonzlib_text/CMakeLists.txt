# The text toonzlib writes into rendered pictures, pinned (step 18a of
# doc/nexttoonz_core_noqt.md): the toonzlib tests' environment
# (../toonzlib/toonzlib_test_main.cpp) with a QGuiApplication for fonts, on
# Qt's offscreen platform, so these need no window system and CI runs them.

file(GLOB NEXTTOONZ_TOONZLIB_TEXT_TEST_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/test_*.cpp
)

add_executable(nexttoonz_toonzlib_text_tests
    ../toonzlib/toonzlib_test_main.cpp
    ../toonzlib/toonzlib_test_env.h
    ${NEXTTOONZ_TOONZLIB_TEXT_TEST_SOURCES}
)

target_include_directories(nexttoonz_toonzlib_text_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../toonzlib
)

target_compile_definitions(nexttoonz_toonzlib_text_tests
    PRIVATE
        NEXTTOONZ_TOONZLIB_TEXT_TESTS
        NEXTTOONZ_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../fixtures/reference_project"
        NEXTTOONZ_STUFF_DIR="${CMAKE_SOURCE_DIR}/../../stuff"
        NEXTTOONZ_TOONZLIB_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data"
)

target_link_libraries(nexttoonz_toonzlib_text_tests
    PRIVATE
        tnzqt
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
        GTest::gtest
)

nexttoonz_stage_runtime(nexttoonz_toonzlib_text_tests
    tnzqt toonzlib image tnzstdfx tnzstdfxgl colorfx tnzglview tnzext tnzbase tnzcore
    ffmpegio sound
)

gtest_discover_tests(nexttoonz_toonzlib_text_tests
    TEST_PREFIX "toonzlib_text."
    PROPERTIES LABELS toonzlib_text
    DISCOVERY_TIMEOUT 60
)

# the GPU fxs (loadShaderInterfaces() in the main), out of stdfx since
# step 19e
target_link_libraries(nexttoonz_toonzlib_text_tests PRIVATE tnzstdfxgl)
