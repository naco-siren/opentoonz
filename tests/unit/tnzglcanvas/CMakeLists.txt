# Tests of the OpenGL canvas backend (tnzglcanvas), and of how far it and
# the Skia backend agree on the same calls.
#
# Off by default (WITH_CANVAS_GL_TESTS; on in the presets dev, dev-debug and
# asan, so in the Sanitizers job): they need an OpenGL context from the window
# system, like the golden tests, and what a driver makes of smooth lines
# differs from machine to machine. The comparison with Skia is built
# only with WITH_SKIA.

file(GLOB NEXTTOONZ_CANVAS_GL_TEST_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/test_*.cpp
)

add_executable(nexttoonz_canvas_gl_tests
    canvas_gl_test_main.cpp
    canvas_gl_test_util.h
    ../tnzcanvas/canvas_pixel_test_util.h
    ${NEXTTOONZ_CANVAS_GL_TEST_SOURCES}
)

target_include_directories(nexttoonz_canvas_gl_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../tnzcanvas
)

target_link_libraries(nexttoonz_canvas_gl_tests
    PRIVATE
        tnzqt
        tnzglcanvas
        tnzcanvas
        tnzglview
        tnzcore
        Qt5::Core
        Qt5::Gui
        ${GL_LIB}
        GTest::gtest
)

# tnzglview (TOfflineGL, the stencil masks) loads colorfx, and it tnzbase.
# tnzglview loads tnzext since step 12c (the mesh drawing and builder)
nexttoonz_stage_runtime(nexttoonz_canvas_gl_tests tnzqt tnzcore tnzglview colorfx tnzext tnzbase)

if(WITH_SKIA)
    target_compile_definitions(nexttoonz_canvas_gl_tests PRIVATE NEXTTOONZ_HAVE_SKIA)
    target_link_libraries(nexttoonz_canvas_gl_tests PRIVATE tnzskia)
endif()

nexttoonz_gl_tests_display(nexttoonz_canvas_gl_tests)
gtest_discover_tests(nexttoonz_canvas_gl_tests
    TEST_PREFIX "canvas_gl."
    PROPERTIES LABELS canvas_gl
    DISCOVERY_TIMEOUT 60
)
