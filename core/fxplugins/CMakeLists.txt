# tnzfxplugins: the host of third-party fx plugins, out of toonzqt since step
# 21f of doc/nexttoonz_core_noqt.md (decision Q21-G (a)). It loads the plugins
# and makes fxs from them; the menus and the pages of their settings are
# toonzqt's (pluginpages.cpp). No Qt. Desktop programs only: iOS does not let
# an application load code that is not its own.
#
# The headers a plugin is compiled with stay in toonzqt/, where their authors
# take them from.

set(HEADERS
    include/fxplugins/pluginhost.h
    include/fxplugins/pluginloader.h
    include/toonz_hostif.h
    include/toonz_params.h
    include/toonz_plugin.h
    plugin_fxnode_interface.h
    plugin_param_interface.h
    plugin_param_traits.h
    plugin_port_interface.h
    plugin_tile_interface.h
    plugin_utilities.h
)

set(SOURCES
    pluginhost.cpp
    plugin_fxnode_interface.cpp
    plugin_param_interface.cpp
    plugin_port_interface.cpp
    plugin_tile_interface.cpp
    toonz_params.cpp
)

add_library(tnzfxplugins SHARED ${HEADERS} ${SOURCES})

target_compile_definitions(tnzfxplugins PRIVATE TNZFXPLUGINS_EXPORTS)

# toonz_plugin.h and the others (the plugins' interface), for pluginhost.h
target_include_directories(tnzfxplugins PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

if(BUILD_ENV_APPLE)
    set_target_properties(tnzfxplugins PROPERTIES
        INSTALL_NAME_DIR "@executable_path"
        BUILD_WITH_INSTALL_NAME_DIR ON
    )
endif()

find_package(Threads REQUIRED)
target_link_libraries(tnzfxplugins tnzbase tnzcore Threads::Threads
    ${CMAKE_DL_LIBS})
