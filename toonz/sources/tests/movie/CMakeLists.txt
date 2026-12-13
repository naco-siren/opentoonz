# The movie formats through ffmpeg (gif, mp4, webm, apng, mov), pinned before
# step 13d of doc/nexttoonz_core_noqt.md moved them into ffmpegio.
# A binary of its own, without stdfx (see test_movie_formats.cpp); every test
# skips where ffmpeg is not installed (the CI machines, the Linux VM).

add_executable(nexttoonz_movie_tests test_movie_formats.cpp)
target_link_libraries(nexttoonz_movie_tests
    PRIVATE
        tnzqt
        ffmpegio
        toonzlib
        image
        tnzbase
        tnzcore
        Qt5::Core
        GTest::gtest
)
target_compile_definitions(nexttoonz_movie_tests PRIVATE
    NEXTTOONZ_STUFF_DIR="${CMAKE_SOURCE_DIR}/../../stuff")
nexttoonz_stage_runtime(nexttoonz_movie_tests
    tnzqt ffmpegio tnzcore tnzbase toonzlib image tnzext colorfx tnzglview sound)

# Registered as "movie.<Suite>.<Test>" with the label "movie".
gtest_discover_tests(nexttoonz_movie_tests
    TEST_PREFIX "movie."
    PROPERTIES LABELS movie
    DISCOVERY_TIMEOUT 60
)
