# What the native shells have in common (core/shell, section 7 of
# doc/nexttoonz_native_shell_tools.md), without a window: in the build with Qt
# and in the one without, the same program.

add_executable(nexttoonz_shell_tests
    shell_test_main.cpp
    shell_test_env.h
    test_shell_document.cpp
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
nexttoonz_stage_runtime(nexttoonz_shell_tests
    tnzshell nexttoonzengine tnztools tnzstdfx toonzlib sound image colorfx
    tnzext tnzbase tnzcore)

gtest_discover_tests(nexttoonz_shell_tests
    TEST_PREFIX "shell."
    PROPERTIES LABELS shell
    DISCOVERY_TIMEOUT 60
)
