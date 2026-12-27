# Tests against toonzlib and the image library: file-format round trips
# (pli, tlv, png, tpl, tnz) on the committed reference project, and basic
# scene-model operations (TXsheet, TStageObject, FxDag).
#
# toonzlib_test_main.cpp provides main(): a QCoreApplication must exist
# before the libraries are initialised, so gtest_main is not linked.

file(GLOB NEXTTOONZ_TOONZLIB_TEST_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/test_*.cpp
)

add_executable(nexttoonz_toonzlib_tests
    toonzlib_test_main.cpp
    mypaint_without_library.cpp
    toonzlib_test_env.h
    xsheet_cmds_env.h
    ${NEXTTOONZ_TOONZLIB_TEST_SOURCES}
    # the same checks as the core tests without Qt (see ../CMakeLists.txt)
    ${NEXTTOONZ_VECTOR_NOQT_TEST}
    ${NEXTTOONZ_IMAGE_FORMATS_TEST}
)

target_compile_definitions(nexttoonz_toonzlib_tests
    PRIVATE
        NEXTTOONZ_FIXTURE_DIR="${NEXTTOONZ_TESTS}/fixtures/reference_project"
        NEXTTOONZ_STUFF_DIR="${NEXTTOONZ_ROOT}/stuff"
        # pinned files of the tests (test_lzo_bytes.cpp)
        NEXTTOONZ_TOONZLIB_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data"
        # the core tests' pinned files (test_image_formats.cpp)
        NEXTTOONZ_CORE_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../tnzcore/data"
)

target_link_libraries(nexttoonz_toonzlib_tests
    PRIVATE
        tnzqt
        toonzlib
        image
        tnzstdfx
        colorfx
        tnzglview
        tnzext
        tnzbase
        tnzcore
        # TMsgCore as the core's message sink (test_tmsgcore.cpp, step 13c)
        tfarm
        # the external program fx's runner (test_externfx_runner.cpp, 13f)
        ffmpegio
        # the sound readers (initSoundIo: test_orientation_core.cpp,
        # test_sound_column_format.cpp, step 17a)
        sound
        # the handles' Qt classes and PaletteController
        # (test_handle_signals.cpp, step 16c)
        toonzqt
        Qt5::Core
        Qt5::Gui
        # the output device's formats (test_sound_column_format.cpp, 17a)
        Qt5::Multimedia
        GTest::gtest
)

# macOS: stage the @executable_path dylibs next to the
# test binary (no-op elsewhere; see nexttoonz_stage_runtime in ../CMakeLists.txt).
nexttoonz_stage_runtime(nexttoonz_toonzlib_tests
    tnzqt toonzlib image tnzstdfx tnzstdfxgl colorfx tnzglview tnzext tnzbase tnzcore tfarm
    ffmpegio sound toonzqt toonzscript
)

# Every test is registered as "toonzlib.<Suite>.<Test>" with the label
# "toonzlib", so `ctest -R toonzlib` or `ctest -L toonzlib` selects them.
gtest_discover_tests(nexttoonz_toonzlib_tests
    TEST_PREFIX "toonzlib."
    PROPERTIES LABELS toonzlib
    DISCOVERY_TIMEOUT 60
)

# the GPU fxs (loadShaderInterfaces() in the main), out of stdfx since
# step 19e
target_link_libraries(nexttoonz_toonzlib_tests PRIVATE tnzstdfxgl)
