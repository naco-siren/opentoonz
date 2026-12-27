# The tools without Qt (core/tnztools, doc/nexttoonz_native_shell_tools.md):
# the same program in the build with Qt and in the build without, where it is
# all there is of them. What they draw on the viewer, as canvas calls, is
# recorded in data/ once for both; ../tnztools_gl has the pictures.

add_executable(nexttoonz_tools_tests
    ../toonzlib_noqt/toonzlib_noqt_test_main.cpp
    ../toonzlib/toonzlib_test_env.h
    tool_states.h
    tools_test_env.h
    test_tool_records.cpp
    test_tool_services.cpp
    test_tool_raster.cpp
    test_mypaint_strokes.cpp
    test_type_tool.cpp
    fake_letters.h
)

target_include_directories(nexttoonz_tools_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../toonzlib
    # mypainttoonzbrush.h (test_mypaint_strokes.cpp)
    ${NEXTTOONZ_ROOT}/core/tnztools
)
target_include_directories(nexttoonz_tools_tests SYSTEM PRIVATE
    ${MYPAINT_LIB_INCLUDE_DIRS})

target_compile_definitions(nexttoonz_tools_tests
    PRIVATE
        NEXTTOONZ_FIXTURE_DIR="${NEXTTOONZ_TESTS}/fixtures/reference_project"
        NEXTTOONZ_STUFF_DIR="${NEXTTOONZ_ROOT}/stuff"
        NEXTTOONZ_TOONZLIB_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data"
)

target_link_libraries(nexttoonz_tools_tests
    PRIVATE
        tnztools
        toonzlib
        image
        colorfx
        tnzext
        tnzbase
        tnzcore
        sound
        ${MYPAINT_LIB_LDFLAGS}
        GTest::gtest
)

nexttoonz_stage_runtime(nexttoonz_tools_tests
    tnztools toonzlib image colorfx tnzext tnzbase tnzcore sound)

gtest_discover_tests(nexttoonz_tools_tests
    TEST_PREFIX "tnztools."
    PROPERTIES LABELS tnztools
    DISCOVERY_TIMEOUT 60
)

if(WITH_QT)
    # what the Qt program installs, beside the core's
    add_executable(nexttoonz_tools_qt_tests test_tool_raster_qt.cpp)
    target_link_libraries(nexttoonz_tools_qt_tests PRIVATE
        tnztoolsqt tnztools toonzqt toonzlib tnzext tnzbase tnzcore
        Qt5::Core Qt5::Gui GTest::gtest_main)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        # it installs itself when it is loaded; nothing here calls it
        target_link_options(nexttoonz_tools_qt_tests PRIVATE
            "LINKER:--no-as-needed")
    endif()
    nexttoonz_stage_runtime(nexttoonz_tools_qt_tests
        tnztoolsqt tnztools toonzqt toonzscript tnzqt tnzscanner tfarm ffmpegio toonzlib image
        colorfx tnzstdfx tnzglview tnzext tnzbase tnzcore sound)
    gtest_discover_tests(nexttoonz_tools_qt_tests
        TEST_PREFIX "tnztools_qt."
        PROPERTIES LABELS tnztools
        DISCOVERY_TIMEOUT 60
    )
endif()
