# What the tools draw on the viewer with OpenGL, pinned (step 1 of
# doc/nexttoonz_phase3_canvas.md): the toonzlib tests' environment
# (../toonzlib/toonzlib_test_main.cpp) with a QApplication, for the viewer
# they are given, which is a widget. Needs a window system, like
# ../toonzlib_gl, whose label it has.

set(_libs tnztoolsqt tnztools toonzqt tnzqt toonzlib image tnzstdfx tnzstdfxgl colorfx
    tnzglview toonzglview tnzext tnzbase tnzcore ffmpegio sound)

add_executable(nexttoonz_tools_gl_tests
    ../toonzlib/toonzlib_test_main.cpp
    ../toonzlib/toonzlib_test_env.h
    test_tool_drawing.cpp
    test_tool_states.cpp
    tool_drawing_env.h
)

if(APPLE)
    target_sources(nexttoonz_tools_gl_tests PRIVATE dark_appearance.mm)
    target_link_libraries(nexttoonz_tools_gl_tests PRIVATE "-framework AppKit")
endif()

target_include_directories(nexttoonz_tools_gl_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../toonzlib
    ${NEXTTOONZ_ROOT}/toonz/sources/include/toonzqt
)

target_compile_definitions(nexttoonz_tools_gl_tests
    PRIVATE
        NEXTTOONZ_TOONZLIB_GL_TESTS
        NEXTTOONZ_TOOLS_GL_TESTS
        NEXTTOONZ_FIXTURE_DIR="${NEXTTOONZ_TESTS}/fixtures/reference_project"
        NEXTTOONZ_STUFF_DIR="${NEXTTOONZ_ROOT}/stuff"
        NEXTTOONZ_TOONZLIB_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data"
)

target_link_libraries(nexttoonz_tools_gl_tests
    PRIVATE
        ${_libs}
        Qt5::Core
        Qt5::Gui
        Qt5::Widgets
        Qt5::OpenGL
        ${GL_LIB}
        ${GLUT_LIB}
        GTest::gtest
)

nexttoonz_stage_runtime(nexttoonz_tools_gl_tests ${_libs} tfarm toonzscript)

nexttoonz_gl_tests_display(nexttoonz_tools_gl_tests)
gtest_discover_tests(nexttoonz_tools_gl_tests
    TEST_PREFIX "tools_gl."
    PROPERTIES LABELS canvas_gl
    DISCOVERY_TIMEOUT 60
)
