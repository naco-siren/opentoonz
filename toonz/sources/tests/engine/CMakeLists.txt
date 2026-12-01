# Tests of the engine API (nexttoonzengine, step 11 of
# doc/nexttoonz_core_noqt.md). A program of its own: the engine is created
# once per process and makes the Qt application object itself. Its headers
# alone are also compiled in the core tests (core/test_engine_headers.cpp),
# which the build without Qt and the iPad simulator run.

add_executable(nexttoonz_engine_tests
    engine_test_main.cpp
    engine_test_env.h
    test_engine.cpp
    test_renderjob.cpp
    test_renderbuffers.cpp
    test_scenefile.cpp
    test_convertjob.cpp
    test_cleanupjob.cpp
)
target_compile_definitions(nexttoonz_engine_tests PRIVATE
    NEXTTOONZ_STUFF_DIR="${CMAKE_SOURCE_DIR}/../../stuff"
    NEXTTOONZ_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../fixtures/reference_project"
    NEXTTOONZ_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../golden/expected"
)
# the engine; and, to read back what it wrote and hash it the tests' own
# way (test_renderbuffers.cpp), the image formats and tnzcore
target_link_libraries(nexttoonz_engine_tests
    PRIVATE
        nexttoonzengine
        image
        tnzcore
        GTest::gtest
)
# tlv levels are read through the lzo helpers next to the executable
foreach(_lzo_helper lzocompress lzodecompress)
    if(TARGET ${_lzo_helper})
        add_dependencies(nexttoonz_engine_tests ${_lzo_helper})
    endif()
endforeach()
nexttoonz_stage_runtime(nexttoonz_engine_tests
    nexttoonzengine toonzlib tnzstdfx sound image colorfx tnzglview tnzext
    tnzbase tnzcore lzocompress lzodecompress)

# Registered as "engine.<Suite>.<Test>" with the label "engine"; ctest runs
# each test in a process of its own.
gtest_discover_tests(nexttoonz_engine_tests
    TEST_PREFIX "engine."
    PROPERTIES LABELS engine
    DISCOVERY_TIMEOUT 120
)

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
        image
        tnzcore
        Qt5::Core
        GTest::gtest
)
foreach(_lzo_helper lzocompress lzodecompress)
    if(TARGET ${_lzo_helper})
        add_dependencies(nexttoonz_engine_levels_tests ${_lzo_helper})
    endif()
endforeach()
nexttoonz_stage_runtime(nexttoonz_engine_levels_tests
    nexttoonzengine toonzlib tnzstdfx sound image colorfx tnzglview tnzext
    tnzbase tnzcore lzocompress lzodecompress)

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
        image
        tnzcore
        Qt5::Core
        GTest::gtest
)
foreach(_lzo_helper lzocompress lzodecompress)
    if(TARGET ${_lzo_helper})
        add_dependencies(nexttoonz_engine_scenes_tests ${_lzo_helper})
    endif()
endforeach()
nexttoonz_stage_runtime(nexttoonz_engine_scenes_tests
    nexttoonzengine toonzlib tnzstdfx sound image colorfx tnzglview tnzext
    tnzbase tnzcore lzocompress lzodecompress)

gtest_discover_tests(nexttoonz_engine_scenes_tests
    TEST_PREFIX "engine_scenes."
    PROPERTIES LABELS engine
    DISCOVERY_TIMEOUT 120
)
