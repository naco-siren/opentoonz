# What toonzlib draws with OpenGL, pinned (step 17.1a of
# doc/nexttoonz_core_noqt.md): the toonzlib tests' environment
# (../toonzlib/toonzlib_test_main.cpp) with a QGuiApplication, so these need
# a window system. Labelled canvas_gl like ../tnzglcanvas: CI has no window
# system and leaves them out (ctest -LE canvas_gl); the Linux VM runs them
# under xvfb.

file(GLOB NEXTTOONZ_TOONZLIB_GL_TEST_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/test_*.cpp
)

add_executable(nexttoonz_toonzlib_gl_tests
    ../toonzlib/toonzlib_test_main.cpp
    ../toonzlib/toonzlib_test_env.h
    ${NEXTTOONZ_TOONZLIB_GL_TEST_SOURCES}
)

target_include_directories(nexttoonz_toonzlib_gl_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../toonzlib
)

target_compile_definitions(nexttoonz_toonzlib_gl_tests
    PRIVATE
        NEXTTOONZ_TOONZLIB_GL_TESTS
        NEXTTOONZ_FIXTURE_DIR="${NEXTTOONZ_TESTS}/fixtures/reference_project"
        NEXTTOONZ_STUFF_DIR="${NEXTTOONZ_ROOT}/stuff"
        NEXTTOONZ_TOONZLIB_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data"
)

target_link_libraries(nexttoonz_toonzlib_gl_tests
    PRIVATE
        tnzqt
        toonzlib
        image
        tnzstdfx
        colorfx
        tnzglview
        toonzglview
        tnzext
        tnzbase
        tnzcore
        ffmpegio
        sound
        Qt5::Core
        Qt5::Gui
        ${GL_LIB}
        GTest::gtest
)

nexttoonz_stage_runtime(nexttoonz_toonzlib_gl_tests
    tnzqt toonzlib image tnzstdfx tnzstdfxgl colorfx tnzglview toonzglview tnzext tnzbase tnzcore
    ffmpegio sound
)

nexttoonz_gl_tests_display(nexttoonz_toonzlib_gl_tests)
gtest_discover_tests(nexttoonz_toonzlib_gl_tests
    TEST_PREFIX "toonzlib_gl."
    PROPERTIES LABELS canvas_gl
    DISCOVERY_TIMEOUT 60
)

# the GPU fxs (loadShaderInterfaces() in the main), out of stdfx since
# step 19e
target_link_libraries(nexttoonz_toonzlib_gl_tests PRIVATE tnzstdfxgl)

# tglDrawText(), the text of the overlays (test_viewer_overlay.cpp)
target_link_libraries(nexttoonz_toonzlib_gl_tests PRIVATE ${GLUT_LIB} ${GLU_LIB})
