# Tests of TThread::QtRunnable, the Qt side of the thread pool (step 9d of
# doc/nexttoonz_core_noqt.md), and of TRenderer on the main thread
# dispatcher (step 10b); the pool itself is tested without Qt in
# core/test_executor.cpp. A binary of its own: main() makes the
# QCoreApplication and calls TThread::init(), and Executor::shutdown(), which
# the last test calls, is for the whole process.

add_executable(nexttoonz_thread_tests
    thread_test_main.cpp
    # gtest runs the suites in this order when the whole binary runs in one
    # process (as under ThreadSanitizer): test_qtrunnable.cpp ends with the
    # shutdown of the thread pool, for the whole process, so it stays last
    test_trenderer.cpp
    test_movierenderer.cpp
    # Plastic solved on several threads (step 12a, known issue 43)
    test_plastic_threads.cpp
    test_qtrunnable.cpp
)
# test_qtrunnable.cpp declares a Q_OBJECT class and includes its moc output
set_target_properties(nexttoonz_thread_tests PROPERTIES AUTOMOC ON)
target_link_libraries(nexttoonz_thread_tests
    PRIVATE
        tnzqt
        tnzcore
        tnzbase
        # MovieRenderer (test_movierenderer.cpp, step 11a) and the image
        # formats it writes; not stdfx (see that file)
        toonzlib
        image
        tnzext
        # the mesh builder (test_plastic_threads.cpp), in tnzglview since
        # step 12c
        tnzglview
        Qt5::Core
        GTest::gtest
)
target_compile_definitions(nexttoonz_thread_tests PRIVATE
    NEXTTOONZ_STUFF_DIR="${CMAKE_SOURCE_DIR}/../../stuff")
nexttoonz_stage_runtime(nexttoonz_thread_tests
    tnzqt tnzcore tnzbase toonzlib image tnzext colorfx tnzglview sound)

# Registered as "thread.<Suite>.<Test>" with the label "thread"; ctest runs
# each test in a process of its own.
gtest_discover_tests(nexttoonz_thread_tests
    TEST_PREFIX "thread."
    PROPERTIES LABELS thread
    DISCOVERY_TIMEOUT 60
)
