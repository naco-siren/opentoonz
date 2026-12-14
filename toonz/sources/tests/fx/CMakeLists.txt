# stdfx's effects pinned before step 19 changes them (step 19c of
# doc/nexttoonz_core_noqt.md): each effect that 19d and 19e touch rendered
# on its own (test_fx_pins.cpp), and the two text effects against the Qt
# code they ran before (test_text_fxs.cpp). Rendering with stdfx loaded
# starts the shader fxs' OpenGL context, so the toonzlib tests' environment
# (../toonzlib/toonzlib_test_main.cpp) with a QGuiApplication: the default
# platform on macOS, the offscreen one on Linux (CI runs them).

file(GLOB NEXTTOONZ_FX_TEST_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/test_*.cpp
)

add_executable(nexttoonz_fx_tests
    ../toonzlib/toonzlib_test_main.cpp
    ../toonzlib/toonzlib_test_env.h
    ${NEXTTOONZ_FX_TEST_SOURCES}
)

target_include_directories(nexttoonz_fx_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../toonzlib
)

target_compile_definitions(nexttoonz_fx_tests
    PRIVATE
        NEXTTOONZ_FX_TESTS
        NEXTTOONZ_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../fixtures/reference_project"
        NEXTTOONZ_STUFF_DIR="${CMAKE_SOURCE_DIR}/../../stuff"
        NEXTTOONZ_TOONZLIB_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data"
)

target_link_libraries(nexttoonz_fx_tests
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

nexttoonz_stage_runtime(nexttoonz_fx_tests
    tnzqt toonzlib image tnzstdfx colorfx tnzglview tnzext tnzbase tnzcore
    ffmpegio sound
)

gtest_discover_tests(nexttoonz_fx_tests
    TEST_PREFIX "fx."
    PROPERTIES LABELS fx
    DISCOVERY_TIMEOUT 60
)
