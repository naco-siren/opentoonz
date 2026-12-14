# Tests of the engine API (nexttoonzengine, step 11 of
# doc/nexttoonz_core_noqt.md). A program of its own: the engine is created
# once per process. Its headers
# alone are also compiled in the core tests (core/test_engine_headers.cpp),
# which the build without Qt and the iPad simulator run. Since step 19h the
# engine builds without Qt and these run there too (WITH_QT=OFF): no GPU fxs
# (stdfx's placeholders), no desktop OpenGL, and on macOS the iPad's main
# thread dispatcher (tgcddispatcher.h).
if(WITH_QT)
    # the GPU fxs, as tcomposer installs them (step 19e)
    set(_engine_shell_libs tnzstdfxgl tnzqt)
    set(_engine_runtime tnzstdfxgl tnzqt tnzglview)
    set(_engine_qt Qt5::Core Qt5::Gui Qt5::Widgets)
else()
    set(_engine_shell_libs tnzstdfx)
    set(_engine_runtime "")
    set(_engine_qt "")
endif()

add_executable(nexttoonz_engine_tests
    engine_test_main.cpp
    engine_test_env.h
    test_engine.cpp
    test_renderjob.cpp
    test_renderbuffers.cpp
    test_scenefile.cpp
    test_convertjob.cpp
    test_cleanupjob.cpp
    test_fx_frames.cpp
    application_render.h
    application_render.cpp
    test_application_render.cpp
    test_scene_access.cpp
)
target_compile_definitions(nexttoonz_engine_tests PRIVATE
    NEXTTOONZ_STUFF_DIR="${CMAKE_SOURCE_DIR}/../../stuff"
    NEXTTOONZ_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../fixtures/reference_project"
    NEXTTOONZ_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../golden/expected"
    NEXTTOONZ_ENGINE_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data"
)
# the engine; and, to read back what it wrote and hash it the tests' own
# way (test_renderbuffers.cpp), the image formats and tnzcore
target_link_libraries(nexttoonz_engine_tests
    PRIVATE
        nexttoonzengine
        ${_engine_shell_libs}
        toonzlib
        tnzbase
        image
        tnzcore
        ${_engine_qt}
        GTest::gtest
)
nexttoonz_stage_runtime(nexttoonz_engine_tests
    nexttoonzengine toonzlib tnzstdfx sound image colorfx tnzext
    tnzbase tnzcore ${_engine_runtime})

# Registered as "engine.<Suite>.<Test>" with the label "engine"; ctest runs
# each test in a process of its own.
gtest_discover_tests(nexttoonz_engine_tests
    TEST_PREFIX "engine."
    PROPERTIES LABELS engine
    DISCOVERY_TIMEOUT 120
)
if(WITH_QT)
    # without the application object rendering needs, the engine says so
    add_test(NAME engine.without_an_application_object
        COMMAND nexttoonz_engine_tests)
    set_tests_properties(engine.without_an_application_object PROPERTIES
        LABELS engine
        ENVIRONMENT NEXTTOONZ_ENGINE_WITHOUT_APPLICATION=1)
endif()

# The same main with an engine for levels only (EngineUse::levels, step
# 11.1b): its own program, as the engine is made once per process. It
# runs the tests that hold for both uses, and its own; Qt only to check
# that the engine made no application object.
add_executable(nexttoonz_engine_levels_tests
    engine_test_main.cpp
    engine_test_env.h
    test_levels_engine.cpp
    test_scenefile.cpp
    test_convertjob.cpp
)
target_compile_definitions(nexttoonz_engine_levels_tests PRIVATE
    NEXTTOONZ_ENGINE_LEVELS
    NEXTTOONZ_STUFF_DIR="${CMAKE_SOURCE_DIR}/../../stuff"
    NEXTTOONZ_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../fixtures/reference_project"
)
target_link_libraries(nexttoonz_engine_levels_tests
    PRIVATE
        nexttoonzengine
        ${_engine_shell_libs}
        toonzlib
        tnzbase
        image
        tnzcore
        ${_engine_qt}
        GTest::gtest
)
nexttoonz_stage_runtime(nexttoonz_engine_levels_tests
    nexttoonzengine toonzlib tnzstdfx sound image colorfx tnzext
    tnzbase tnzcore ${_engine_runtime})

gtest_discover_tests(nexttoonz_engine_levels_tests
    TEST_PREFIX "engine_levels."
    PROPERTIES LABELS engine
    DISCOVERY_TIMEOUT 120
)

# And with an engine for scenes (EngineUse::scenes, step 11.2b), the way
# tcleanup sets it up.
add_executable(nexttoonz_engine_scenes_tests
    engine_test_main.cpp
    engine_test_env.h
    test_scenes_engine.cpp
    test_scenefile.cpp
    test_convertjob.cpp
    test_cleanupjob.cpp
)
target_compile_definitions(nexttoonz_engine_scenes_tests PRIVATE
    NEXTTOONZ_ENGINE_SCENES
    NEXTTOONZ_STUFF_DIR="${CMAKE_SOURCE_DIR}/../../stuff"
    NEXTTOONZ_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../fixtures/reference_project"
)
target_link_libraries(nexttoonz_engine_scenes_tests
    PRIVATE
        nexttoonzengine
        ${_engine_shell_libs}
        toonzlib
        tnzbase
        image
        tnzcore
        ${_engine_qt}
        GTest::gtest
)
nexttoonz_stage_runtime(nexttoonz_engine_scenes_tests
    nexttoonzengine toonzlib tnzstdfx sound image colorfx tnzext
    tnzbase tnzcore ${_engine_runtime})

gtest_discover_tests(nexttoonz_engine_scenes_tests
    TEST_PREFIX "engine_scenes."
    PROPERTIES LABELS engine
    DISCOVERY_TIMEOUT 120
)

# And with an engine over a core that the program has set up itself, as the
# application does (EngineSetup::byProgram, step 20.1b): its own tests, and
# the others' renders, jobs and scene files with the same expectations.
add_executable(nexttoonz_engine_program_tests
    engine_test_main.cpp
    engine_test_env.h
    program_setup.h
    program_setup.cpp
    test_program_engine.cpp
    test_scene_access.cpp
    test_renderjob.cpp
    test_renderbuffers.cpp
    test_scenefile.cpp
    test_fx_frames.cpp
    application_render.h
    application_render.cpp
    test_application_render.cpp
)
target_compile_definitions(nexttoonz_engine_program_tests PRIVATE
    NEXTTOONZ_ENGINE_PROGRAM
    NEXTTOONZ_STUFF_DIR="${CMAKE_SOURCE_DIR}/../../stuff"
    NEXTTOONZ_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../fixtures/reference_project"
    NEXTTOONZ_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../golden/expected"
    NEXTTOONZ_ENGINE_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data"
)
target_link_libraries(nexttoonz_engine_program_tests
    PRIVATE
        nexttoonzengine
        ${_engine_shell_libs}
        toonzlib
        tnzstdfx
        sound
        image
        colorfx
        tnzbase
        tnzcore
        ${_engine_qt}
        GTest::gtest
)
nexttoonz_stage_runtime(nexttoonz_engine_program_tests
    nexttoonzengine toonzlib tnzstdfx sound image colorfx tnzext
    tnzbase tnzcore ${_engine_runtime})

gtest_discover_tests(nexttoonz_engine_program_tests
    TEST_PREFIX "engine_program."
    PROPERTIES LABELS engine
    DISCOVERY_TIMEOUT 120
)
