# NextToonz test suite.
#
# The unit tests are in unit/<library or subject>/ (the core's, of tnzcore
# and the libraries around it, in unit/tnzcore/ and defined here); golden/
# has tcomposer's renders of the reference project (fixtures/) compared with
# checked-in images (see golden/README.md), cli/ the command lines, hooks/
# the git hooks (doc/nexttoonz_layout.md, 4.4 and step 7).
#
# GoogleTest is taken from the system (libgtest-dev, brew googletest, vcpkg)
# when available and fetched from GitHub otherwise.

# This folder, for the tests below it that need the fixtures or the goldens.
set(NEXTTOONZ_TESTS ${CMAKE_CURRENT_SOURCE_DIR})

find_package(GTest QUIET)
if(NOT GTest_FOUND)
    message(STATUS "GTest not found on the system, fetching googletest")
    include(FetchContent)
    FetchContent_Declare(googletest
        GIT_REPOSITORY https://github.com/google/googletest.git
        GIT_TAG        v1.17.0
        GIT_SHALLOW    TRUE
    )
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)
endif()
include(GoogleTest)

# On macOS the toonz shared libraries carry @executable_path install names
# (see tnzcore/CMakeLists.txt), so a test executable can only load them when
# they sit next to it. The app bundle gets them copied in by the NextToonz
# target; test executables stage their own copies here. Call this BEFORE
# gtest_discover_tests so the copy runs before test discovery.
# The copying is part of the program's link step. Programs in one folder
# (tests/unit/engine) would copy the same libraries onto each other when Ninja
# links them at once, and a copy then fails now and then ("No such file or
# directory"), so they link one at a time.
set_property(GLOBAL APPEND PROPERTY JOB_POOLS nexttoonz_staging=1)
function(nexttoonz_stage_runtime target)
    if(NOT APPLE)
        return()
    endif()
    set_target_properties(${target} PROPERTIES JOB_POOL_LINK nexttoonz_staging)
    # tnzcore loads the canvas libraries, so they go wherever it goes.
    set(_deps ${ARGN})
    if("tnzcore" IN_LIST _deps)
        list(APPEND _deps ${NEXTTOONZ_CANVAS_LIBS})
        list(REMOVE_DUPLICATES _deps)
    endif()
    # what tnzqt loads
    if("tnzqt" IN_LIST _deps)
        list(APPEND _deps toonzlib tnzext tnzbase)
        list(REMOVE_DUPLICATES _deps)
    endif()
    # what toonzqt loads
    if("toonzqt" IN_LIST _deps)
        list(APPEND _deps tnzfxplugins toonzglview)
        list(REMOVE_DUPLICATES _deps)
    endif()
    foreach(_dep ${_deps})
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                $<TARGET_FILE:${_dep}> $<TARGET_FILE_DIR:${target}>
            COMMENT "Staging ${_dep} next to ${target}"
        )
    endforeach()
endfunction()

#-----------------------------------------------------------------------------
# Unit tests against tnzcore

# Every core/test_*.cpp is part of the core test binary; re-run cmake after
# adding a file (CONFIGURE_DEPENDS makes Ninja do that automatically).
file(GLOB NEXTTOONZ_CORE_TEST_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_*.cpp
)
# test_executor.cpp ends with the shutdown of the thread pool, for the whole
# process: last, for the runs of the whole binary in one process (gtest runs
# the suites in link order). TRenderer renders with the pool (step 10h).
list(REMOVE_ITEM NEXTTOONZ_CORE_TEST_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_executor.cpp)
list(APPEND NEXTTOONZ_CORE_TEST_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_executor.cpp)

# The ones that need no Qt themselves: with WITH_QT=OFF the core test binary is
# made of these alone.
# Since step 10h the tests of tnzbase (test_tunit, test_tparam,
# test_texpression, test_trenderer) too. test_executor.cpp stays last: it
# shuts the thread pool down for the whole process (the iPad simulator runs
# the whole binary in one process). No comments inside the list:
# tests/unit/tnzcore/run_ios_noqt.sh reads it line by line.
set(NEXTTOONZ_CORE_NOQT_TEST_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_tfilepath.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_tgeometry.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_tglentries.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_tkeyvaluestore.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_tparallel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_tsmartpointer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_tsound_io.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_tstring.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_tsystem.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_toffscreensurface.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_trectunion.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_tthreaddispatcher.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_gcddispatcher.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_tthreadmutex.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_treadwritelock.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_ttranslatabletext.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_tzcompress.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_timagecache.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_tproperty.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_vector_noqt.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_tunit.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_tparam.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_texpression.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_trenderer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_engine_headers.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_tsha256.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_plastic_noqt.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_lzo_noqt.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_tlzo.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_tmessage.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_sound_noqt.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_externfx_noqt.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_tundo.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_ttextservice.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_tenv_paths.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_tstopwatch.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_tround.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_tcolorutils.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_tpixel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_executor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_image_formats.cpp
)

# Vector images, styles, pli files and pattern brushes drawn by Skia: in the
# core tests without Qt, and in the toonzlib tests with Qt (which load the
# image library and colorfx as the programs do), against the same checksums
# (doc/nexttoonz_core_noqt.md, 8d).
set(NEXTTOONZ_VECTOR_NOQT_TEST ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_vector_noqt.cpp)
list(REMOVE_ITEM NEXTTOONZ_CORE_TEST_SOURCES ${NEXTTOONZ_VECTOR_NOQT_TEST})

# The image formats, read and written (step 14 of
# doc/nexttoonz_core_noqt.md): in the toonzlib tests of the build with Qt,
# whose main() registers the formats as the programs do, and since step 14e
# in the core tests without Qt (and the iPad simulator), which register
# them themselves. Its files are in core/data/.
set(NEXTTOONZ_IMAGE_FORMATS_TEST ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/test_image_formats.cpp)
list(REMOVE_ITEM NEXTTOONZ_CORE_TEST_SOURCES ${NEXTTOONZ_IMAGE_FORMATS_TEST})

if(WITH_QT)
    # legacy/: the code of tnzcore before a migration step, kept for the
    # differential tests (test_*_qt.cpp) that compare it with the new code.
    # legacy_tsystem.cpp serves test_tsystem_qt.cpp only, which is compiled
    # on macOS and Linux only (#ifndef _WIN32): its Windows branch never
    # matched the UNICODE build (doc/nexttoonz_core_noqt.md, 8.16).
    set(NEXTTOONZ_LEGACY_SOURCES
        ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/legacy/legacy_tfilepath.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/legacy/legacy_tcontenthistory.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/legacy/legacy_tcolorutils.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/legacy/legacy_tfxattributes.cpp)
    if(NOT WIN32)
        list(APPEND NEXTTOONZ_LEGACY_SOURCES
            ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/legacy/legacy_tsystem.cpp)
    endif()
    add_executable(nexttoonz_core_tests ${NEXTTOONZ_CORE_TEST_SOURCES}
        ${NEXTTOONZ_LEGACY_SOURCES}
        ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/install_qt_services.cpp)
    target_include_directories(nexttoonz_core_tests PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore)
    target_link_libraries(nexttoonz_core_tests
        PRIVATE
            tnzqt
            tnzcore
            tnzbase
            # Plastic without Qt (test_plastic_noqt.cpp, step 12f)
            tnzext
            # wav and aiff without Qt (test_sound_noqt.cpp, step 13e)
            sound
            Qt5::Core
            # QRegion, for the differential test of TRectUnion
            Qt5::Gui
            GTest::gtest
            GTest::gtest_main
    )
    nexttoonz_stage_runtime(nexttoonz_core_tests tnzqt tnzcore tnzbase tnzext sound)

    # Prints the executable's path as the core and Qt see it; the core tests
    # launch it in several ways (step 6c of doc/nexttoonz_core_noqt.md).
    add_executable(nexttoonz_appinfo_probe
        ${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/appinfo_probe.cpp)
    target_link_libraries(nexttoonz_appinfo_probe PRIVATE tnzqt tnzcore Qt5::Core)
    nexttoonz_stage_runtime(nexttoonz_appinfo_probe tnzqt tnzcore)
    add_dependencies(nexttoonz_core_tests nexttoonz_appinfo_probe)
    target_compile_definitions(nexttoonz_core_tests PRIVATE
        NEXTTOONZ_APPINFO_PROBE="$<TARGET_FILE:nexttoonz_appinfo_probe>")
else()
    add_executable(nexttoonz_core_tests ${NEXTTOONZ_CORE_NOQT_TEST_SOURCES})
    target_link_libraries(nexttoonz_core_tests
        PRIVATE
            tnzcore
            tnzbase
            colorfx
            image
            tnzext
            sound
            GTest::gtest
            GTest::gtest_main
    )
    target_compile_definitions(nexttoonz_core_tests PRIVATE
        NEXTTOONZ_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/reference_project")
    nexttoonz_stage_runtime(nexttoonz_core_tests tnzcore tnzbase colorfx image tnzext sound)
endif()

# Registered as "core.<Suite>.<Test>" with the label "core", so that
# `ctest -L core` or `ctest -R core` selects them (the toonzlib tests use
# "toonzlib." the same way).
gtest_discover_tests(nexttoonz_core_tests
    TEST_PREFIX "core."
    PROPERTIES LABELS core
    DISCOVERY_TIMEOUT 60
)
# The order of frame letters against Qt's once more in a locale with rules of
# its own (test_frame_letters_qt.cpp; skipped where it is not installed).
if(WITH_QT AND UNIX AND NOT APPLE)
    add_test(NAME core_frame_letters_en_US
        COMMAND nexttoonz_core_tests --gtest_filter=FrameLettersQt.*)
    set_tests_properties(core_frame_letters_en_US PROPERTIES LABELS core
        ENVIRONMENT "LC_ALL=en_US.UTF-8")
endif()
# The data the core tests pin (core/data/), as an absolute path in both
# builds: a test cannot find it from __FILE__ or the current folder (with
# ccache's base_dir the compiler sees relative paths, and ctest runs the
# tests elsewhere).
target_compile_definitions(nexttoonz_core_tests PRIVATE
    NEXTTOONZ_CORE_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/unit/tnzcore/data")

#-----------------------------------------------------------------------------
# Tests of the canvas IR library (no other library, no rasteriser)

add_subdirectory(unit/tnzcanvas)

#-----------------------------------------------------------------------------
# Tests against toonzlib and the image library (formats, scene model)

if(WITH_QT AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/unit/toonzlib/CMakeLists.txt)
    add_subdirectory(unit/toonzlib)
endif()

# toonzlib without Qt (step 18d of doc/nexttoonz_core_noqt.md): the
# toonzlib tests that need no Qt, in the build without it
if(NOT WITH_QT)
    add_subdirectory(unit/toonzlib_noqt)
    # stdfx without Qt (step 19g): the fx tests that need no Qt
    add_subdirectory(unit/fx_noqt)
endif()

#-----------------------------------------------------------------------------
# The Qt side of the thread pool (TThread::QtRunnable)

if(WITH_QT)
    add_subdirectory(unit/thread)
endif()

#-----------------------------------------------------------------------------
# The tools without Qt (doc/nexttoonz_native_shell_tools.md), in both builds

add_subdirectory(unit/tnztools)

#-----------------------------------------------------------------------------
# The movie formats through ffmpeg (step 13d of doc/nexttoonz_core_noqt.md)

if(WITH_QT)
    add_subdirectory(unit/movie)
endif()

#-----------------------------------------------------------------------------
# The engine API (nexttoonzengine, step 11 of doc/nexttoonz_core_noqt.md)

# (without Qt too since step 19h)

add_subdirectory(unit/engine)

#-----------------------------------------------------------------------------
# What the native shells have in common (tnzshell, section 7 of
# doc/nexttoonz_native_shell_tools.md), in both builds

add_subdirectory(unit/shell)

#-----------------------------------------------------------------------------
# Pixel tests of the canvas backends: Skia (tnzskia) and OpenGL (tnzglcanvas)

if(WITH_SKIA)
    add_subdirectory(unit/tnzskia)
endif()

option(WITH_CANVAS_GL_TESTS "Build the tests of the OpenGL canvas backend (they need an OpenGL context)" OFF)

# Gives the tests of <target>, a program that draws with OpenGL, a window
# system on Linux: each runs under its own xvfb-run, with Mesa's software
# rasteriser, like the golden renders. To be called before
# gtest_discover_tests(), which puts CROSSCOMPILING_EMULATOR in front of the
# program whether or not the build is a cross build. Without xvfb-run they use
# the display there is.
if(WITH_CANVAS_GL_TESTS AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_program(XVFB_RUN xvfb-run)
endif()
function(nexttoonz_gl_tests_display target)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND XVFB_RUN)
        set_target_properties(${target} PROPERTIES CROSSCOMPILING_EMULATOR
            "${XVFB_RUN};-a;env;QT_QPA_PLATFORM=xcb;LIBGL_ALWAYS_SOFTWARE=1;GALLIUM_DRIVER=llvmpipe")
    endif()
endfunction()

if(WITH_QT)
    # the text toonzlib writes into rendered pictures (step 18a)
    add_subdirectory(unit/toonzlib_text)
    # the scripts (QtScript bindings), pinned before they leave toonzlib
    # (step 19a)
    add_subdirectory(unit/script)
    # stdfx's effects, pinned before step 19 changes them (step 19c)
    add_subdirectory(unit/fx)
endif()
# third-party fx plugins, pinned before their host left toonzqt (step 21f)
add_subdirectory(unit/plugins)

if(WITH_CANVAS_GL_TESTS AND WITH_QT)
    add_subdirectory(unit/tnzglcanvas)
    # what toonzlib draws with OpenGL (step 17.1a)
    add_subdirectory(unit/toonzlib_gl)
    # what the tools draw on the viewer (step 1 of
    # doc/nexttoonz_phase3_canvas.md)
    add_subdirectory(unit/tnztools_gl)
endif()

#-----------------------------------------------------------------------------
# Golden renders (registered by golden/CMakeLists.txt once fixtures exist)

if(WITH_QT)
    add_subdirectory(golden)
    # tcomposer's command line (after golden: it reuses its xvfb setting)
    add_subdirectory(cli)
endif()

#-----------------------------------------------------------------------------
# Fixture generator (developer tool, not a test)

if(WITH_QT)
    add_subdirectory(fixtures)
endif()

#-----------------------------------------------------------------------------
# The git hooks that guard the fixtures and baselines (.githooks/,
# tools/setup-hooks.sh): a shell test that commits into a throwaway
# repository. It needs git and a POSIX sh, so not on Windows.

find_package(Git QUIET)
find_program(NEXTTOONZ_POSIX_SH sh)
if(GIT_FOUND AND NEXTTOONZ_POSIX_SH AND NOT WIN32)
    add_test(NAME hooks.fixture_guard
        COMMAND ${NEXTTOONZ_POSIX_SH}
            ${CMAKE_CURRENT_SOURCE_DIR}/hooks/test_fixture_guard.sh
    )
    set_tests_properties(hooks.fixture_guard PROPERTIES LABELS hooks)
endif()

# The core libraries see no folder of the repository outside core/ and
# thirdparty/ (doc/nexttoonz_layout.md, step 9): a header of the UI libraries
# or the programs included from the core does not compile.
if(NEXTTOONZ_CORE_INCLUDE_DIRS_FILE)
    add_test(NAME layout.core_include_dirs
        COMMAND ${CMAKE_COMMAND}
            -DLIST=${NEXTTOONZ_CORE_INCLUDE_DIRS_FILE}
            -DROOT=${NEXTTOONZ_ROOT}
            -DBINARY=${CMAKE_BINARY_DIR}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/layout/check_core_include_dirs.cmake
    )
    set_tests_properties(layout.core_include_dirs PROPERTIES LABELS layout)
endif()

# The viewer's drawing in the core includes no Qt and no OpenGL, however
# indirectly (question Q3 of doc/nexttoonz_phase3_canvas.md); nor do the
# headers between a shell and the tools (step 6).
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_FOUND AND CMAKE_EXPORT_COMPILE_COMMANDS AND NOT MSVC)
    add_test(NAME layout.viewer_includes
        COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/layout/check_viewer_includes.py
            ${CMAKE_BINARY_DIR} ${NEXTTOONZ_ROOT}
    )
    set_tests_properties(layout.viewer_includes PROPERTIES LABELS layout)
endif()

# Nothing of ours uses the settings somebody works with as its own.
if(Python3_FOUND AND APPLE)
    add_test(NAME sandbox.refuses_the_real_settings
        COMMAND ${Python3_EXECUTABLE} ${NEXTTOONZ_ROOT}/tools/sandbox/test_run_app.py
    )
endif()

# The tools draw through the canvas (step 7 of doc/nexttoonz_phase3_canvas.md).
if(Python3_FOUND)
    add_test(NAME layout.tools_without_opengl
        COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/layout/check_tools_without_opengl.py
            ${NEXTTOONZ_ROOT}
    )
    set_tests_properties(layout.tools_without_opengl PROPERTIES LABELS layout)
endif()
