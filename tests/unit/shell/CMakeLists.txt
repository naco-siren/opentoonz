# What the native shells have in common (core/shell, section 7 of
# doc/nexttoonz_native_shell_tools.md), without a window: in the build with Qt
# and in the one without, the same program.

add_executable(nexttoonz_shell_tests
    shell_test_main.cpp
    shell_test_env.h
    test_shell_commands.cpp
    test_shell_document.cpp
    test_shell_export.cpp
    test_shell_import.cpp
    test_shell_layers.cpp
    test_shell_recovery.cpp
    test_shell_scene_settings.cpp
    test_shell_sound.cpp
    test_shell_onion_skin.cpp
    test_shell_palette.cpp
    test_shell_playback.cpp
    test_shell_timeline.cpp
    test_shell_timeline_layout.cpp
    test_shell_tool_options.cpp
    test_shell_viewport.cpp
)
target_compile_definitions(nexttoonz_shell_tests PRIVATE
    NEXTTOONZ_STUFF_DIR="${NEXTTOONZ_ROOT}/stuff"
    NEXTTOONZ_FIXTURE_DIR="${NEXTTOONZ_TESTS}/fixtures/reference_project"
)
target_link_libraries(nexttoonz_shell_tests
    PRIVATE
        tnzshell
        nexttoonzengine
        tnztools
        tnzstdfx
        toonzlib
        tnzbase
        tnzcore
        GTest::gtest
)
# The AppKit shell's tiles, on the graphics card, and its clock
if(BUILD_ENV_APPLE)
    set(_appkit ${NEXTTOONZ_ROOT}/toonz/sources/appkit)
    target_sources(nexttoonz_shell_tests PRIVATE
        test_player.mm ${_appkit}/ntplayer.mm
        test_shell_sound_output.mm
        test_shell_movie.mm ${_appkit}/../tnzapple/ttextservice_apple.cpp
        test_tile_renderer.mm ${_appkit}/nttilerenderer.mm)
    set_source_files_properties(
        test_player.mm ${_appkit}/ntplayer.mm
        test_shell_movie.mm test_shell_sound_output.mm
        test_tile_renderer.mm ${_appkit}/nttilerenderer.mm
        PROPERTIES COMPILE_OPTIONS -fobjc-arc)
    target_include_directories(nexttoonz_shell_tests PRIVATE ${_appkit}
        ${_appkit}/../tnzapple)
    target_link_libraries(nexttoonz_shell_tests PRIVATE
        "-framework AVFoundation" "-framework CoreGraphics"
        "-framework CoreMedia" "-framework CoreText" "-framework CoreVideo"
        "-framework Foundation" "-framework ImageIO" "-framework Metal"
        "-framework QuartzCore")
endif()
nexttoonz_stage_runtime(nexttoonz_shell_tests
    tnzshell nexttoonzengine tnztools tnzstdfx toonzlib sound image colorfx
    tnzext tnzbase tnzcore)

gtest_discover_tests(nexttoonz_shell_tests
    TEST_PREFIX "shell."
    PROPERTIES LABELS shell
    DISCOVERY_TIMEOUT 60
)
