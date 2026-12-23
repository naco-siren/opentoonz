# stdfx's tests in the build without Qt (step 19g of
# doc/nexttoonz_core_noqt.md): the fx tests' own files (../fx) that need no
# Qt, with the same pinned files, so that an effect rendered there gives
# what the build with Qt gives; the placeholders of the fxs that build does
# not have; and what the effects that need a text service do without one
# (test_*_noqt.cpp here). The main is the toonzlib tests' without Qt.

add_executable(nexttoonz_fx_noqt_tests
    ../toonzlib_noqt/toonzlib_noqt_test_main.cpp
    ../toonzlib/toonzlib_test_env.h
    ../fx/test_fx_connections.cpp
    ../fx/test_fx_pins.cpp
    ../fx/test_fx_placeholders.cpp
    test_without_service_noqt.cpp
)

target_include_directories(nexttoonz_fx_noqt_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../toonzlib
)

target_compile_definitions(nexttoonz_fx_noqt_tests
    PRIVATE
        NEXTTOONZ_FX_TESTS
        NEXTTOONZ_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../fixtures/reference_project"
        NEXTTOONZ_STUFF_DIR="${CMAKE_SOURCE_DIR}/../../stuff"
        NEXTTOONZ_TOONZLIB_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../fx/data"
)

target_link_libraries(nexttoonz_fx_noqt_tests
    PRIVATE
        tnzstdfx
        toonzlib
        image
        colorfx
        tnzext
        tnzbase
        tnzcore
        sound
        GTest::gtest
)

nexttoonz_stage_runtime(nexttoonz_fx_noqt_tests
    tnzstdfx toonzlib image colorfx tnzext tnzbase tnzcore sound
)

gtest_discover_tests(nexttoonz_fx_noqt_tests
    TEST_PREFIX "fx_noqt."
    PROPERTIES LABELS fx_noqt
    DISCOVERY_TIMEOUT 60
)
