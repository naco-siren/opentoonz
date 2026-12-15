# The host of third-party fx plugins, pinned before step 21f of
# doc/nexttoonz_core_noqt.md takes it out of the interface library: the three
# sample plugins of the repository (plugins/) are built and loaded, then their
# menu entries, parameters, parameter pages and pictures are compared with
# data/plugins/. With them goes one that cannot start (failing_plugin.cpp).
# With Qt the toonzlib tests' environment (../toonzlib/toonzlib_test_main.cpp)
# with a QApplication, for the pages' widgets; without (WITH_QT=OFF) the host
# alone (test_plugin_host.cpp), with the same pinned files.

set(_sources plugin_test_env.h test_plugin_host.cpp)
set(_libs tnzfxplugins toonzlib image tnzstdfx colorfx tnzext tnzbase tnzcore
    sound)
set(_runtime ${_libs})
if(WITH_QT)
    list(APPEND _sources ../toonzlib/toonzlib_test_main.cpp
        test_plugin_pages.cpp
        # not the host's, but toonzqt's too, with the same environment
        test_icon_palette.cpp
        test_fx_histogram_render.cpp)
    list(APPEND _libs tnzqt toonzqt tnzglview ffmpegio Qt5::Core Qt5::Gui
        Qt5::Widgets)
    list(APPEND _runtime tnzqt toonzqt tnzglview ffmpegio toonzscript
        tnzstdfxgl tfarm toonzglview)
else()
    list(APPEND _sources ../toonzlib_noqt/toonzlib_noqt_test_main.cpp)
    # (stdfx and the thread pool, for the renders)
    set(_definitions NEXTTOONZ_FX_TESTS)
endif()

add_executable(nexttoonz_plugin_tests ../toonzlib/toonzlib_test_env.h
    ${_sources})

# as plugins/*/CMakeLists.txt build them for their own use
set(_plugins ${CMAKE_SOURCE_DIR}/../../plugins)
foreach(_plugin blur geom multi failing)
    set(_source ${_plugins}/${_plugin}/${_plugin}.cpp)
    if(_plugin STREQUAL "multi")
        set(_source ${_plugins}/multiplugin/multi.cpp)
    elseif(_plugin STREQUAL "failing")
        set(_source failing_plugin.cpp)
    endif()
    add_library(nexttoonz_plugin_${_plugin} MODULE ${_source})
    set_target_properties(nexttoonz_plugin_${_plugin} PROPERTIES
        PREFIX "" SUFFIX ".plugin" OUTPUT_NAME ${_plugin}
        LIBRARY_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/plugins)
    target_include_directories(nexttoonz_plugin_${_plugin} PRIVATE
        ${CMAKE_SOURCE_DIR}/toonzqt ${_plugins})
    if(NOT BUILD_ENV_MSVC)
        target_compile_options(nexttoonz_plugin_${_plugin} PRIVATE -w)
    endif()
    if(APPLE)
        # unaligned pointers in the packed tables (plugins/geom/CMakeLists.txt)
        set_property(TARGET nexttoonz_plugin_${_plugin} APPEND_STRING PROPERTY
            LINK_FLAGS " -Wl,-no_fixup_chains")
    endif()
    add_dependencies(nexttoonz_plugin_tests nexttoonz_plugin_${_plugin})
endforeach()

target_include_directories(nexttoonz_plugin_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../toonzlib
)

target_compile_definitions(nexttoonz_plugin_tests
    PRIVATE
        NEXTTOONZ_PLUGIN_TESTS ${_definitions}
        NEXTTOONZ_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../fixtures/reference_project"
        NEXTTOONZ_STUFF_DIR="${CMAKE_SOURCE_DIR}/../../stuff"
        NEXTTOONZ_TOONZLIB_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data"
        NEXTTOONZ_TEST_PLUGINS_DIR="${CMAKE_CURRENT_BINARY_DIR}/plugins"
)

target_link_libraries(nexttoonz_plugin_tests PRIVATE ${_libs} GTest::gtest)

nexttoonz_stage_runtime(nexttoonz_plugin_tests ${_runtime})

gtest_discover_tests(nexttoonz_plugin_tests
    TEST_PREFIX "plugins."
    PROPERTIES LABELS plugins
    DISCOVERY_TIMEOUT 60
)
