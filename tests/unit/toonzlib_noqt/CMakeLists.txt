# toonzlib's tests in the build without Qt (step 18d of
# doc/nexttoonz_core_noqt.md): toonzlib links there since then. The test
# files are the toonzlib tests' own (../toonzlib), the ones that need no Qt
# and nothing the build without Qt lacks (stdfx, OpenGL, the OpenGL view the
# programs install: not test_gl_seams.cpp; the external program fx's runner,
# tfarm: not test_externfx_runner.cpp); they run in the build with Qt too,
# in nexttoonz_toonzlib_tests. Plus the tests of what
# toonzlib does without Qt's services (test_*_noqt.cpp here).

file(GLOB NEXTTOONZ_TOONZLIB_NOQT_OWN_TESTS CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/test_*.cpp
)

add_executable(nexttoonz_toonzlib_noqt_tests
    toonzlib_noqt_test_main.cpp
    ../toonzlib/toonzlib_test_env.h
    ../toonzlib/xsheet_cmds_env.h
    ${NEXTTOONZ_TOONZLIB_NOQT_OWN_TESTS}
    ../toonzlib/test_without_opengl.cpp
    ../toonzlib/test_camstand_canvas.cpp
    ../toonzlib/test_camstand_frames.cpp
    ../toonzlib/test_output_format_properties.cpp
    ../toonzlib/test_drawing_cmds.cpp
    ../toonzlib/test_frame_snapshot.cpp
    ../toonzlib/test_fx_aliases.cpp
    ../toonzlib/test_handle_listeners.cpp
    ../toonzlib/test_image_changes.cpp
    ../toonzlib/test_level_formats.cpp
    ../toonzlib/test_lut3d.cpp
    ../toonzlib/test_offscreen_canvas.cpp
    ../toonzlib/test_palette_format.cpp
    ../toonzlib/test_projects_folders.cpp
    ../toonzlib/test_region_style_canvas.cpp
    ../toonzlib/test_renderframes.cpp
    ../toonzlib/test_scrub_player.cpp
    ../toonzlib/test_sound_column_cells.cpp
    ../toonzlib/test_rename_references.cpp
    ../toonzlib/test_sound_frame_rate.cpp
    ../toonzlib/test_stroke_style_canvas.cpp
    ../toonzlib/test_style_canvas.cpp
    ../toonzlib/test_style_changed_undo.cpp
    ../toonzlib/test_texture_style.cpp
    ../toonzlib/test_stage_object_threads.cpp
    ../toonzlib/test_style_threads.cpp
    ../toonzlib/test_tool_painter.cpp
    ../toonzlib/test_vectorizer_progress.cpp
    ../toonzlib/test_viewer_overlay_canvas.cpp
    ../toonzlib/test_viewer_kept.cpp
    ../toonzlib/test_viewer_tiles.cpp
    ../toonzlib/test_tool_layer.cpp
    ../toonzlib/test_viewer_picture.cpp
    ../toonzlib/test_keyframe_cmds.cpp
    ../toonzlib/test_loaded_levels.cpp
    ../toonzlib/test_sheet_cmds.cpp
    ../toonzlib/test_subsheet_cmds.cpp
    ../toonzlib/test_xsheet_cmds.cpp
    ../toonzlib/test_xsheet_data.cpp
    ../toonzlib/test_xsheet_ops.cpp
)

target_include_directories(nexttoonz_toonzlib_noqt_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../toonzlib
)

target_compile_definitions(nexttoonz_toonzlib_noqt_tests
    PRIVATE
        NEXTTOONZ_FIXTURE_DIR="${NEXTTOONZ_TESTS}/fixtures/reference_project"
        NEXTTOONZ_STUFF_DIR="${NEXTTOONZ_ROOT}/stuff"
        NEXTTOONZ_TOONZLIB_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../toonzlib/data"
)

target_link_libraries(nexttoonz_toonzlib_noqt_tests
    PRIVATE
        toonzlib
        image
        colorfx
        tnzext
        tnzbase
        tnzcore
        sound
        GTest::gtest
)

# the native shells' text service (toonz/sources/tnzapple); the iPad runs it
# in the demo shell
if(BUILD_ENV_APPLE)
    target_sources(nexttoonz_toonzlib_noqt_tests PRIVATE
        apple/test_text_service_apple.cpp
        apple/test_text_outlines_apple.cpp
        ${NEXTTOONZ_ROOT}/toonz/sources/tnzapple/ttextservice_apple.cpp
        ${NEXTTOONZ_ROOT}/toonz/sources/tnzapple/ttextoutlines_apple.cpp
    )
    target_include_directories(nexttoonz_toonzlib_noqt_tests PRIVATE
        ${NEXTTOONZ_ROOT}/toonz/sources/tnzapple
    )
    target_link_libraries(nexttoonz_toonzlib_noqt_tests PRIVATE
        "-framework CoreFoundation" "-framework CoreGraphics"
        "-framework CoreText" "-framework ImageIO"
    )
endif()

nexttoonz_stage_runtime(nexttoonz_toonzlib_noqt_tests
    toonzlib image colorfx tnzext tnzbase tnzcore sound
)

gtest_discover_tests(nexttoonz_toonzlib_noqt_tests
    TEST_PREFIX "toonzlib_noqt."
    PROPERTIES LABELS toonzlib_noqt
    DISCOVERY_TIMEOUT 60
)
