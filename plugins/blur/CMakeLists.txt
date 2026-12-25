cmake_minimum_required(VERSION 3.10)
project(blur_plugin C CXX)
set(PLUGINSDK_ROOT ../../core/fxplugins/include)
set(PLUGINSDK_UTILS_PATH ../)

set(HEADERS
    ${PLUGINSDK_ROOT}/toonz_plugin.h
    ${PLUGINSDK_ROOT}/toonz_hostif.h
)

set(SOURCES
    blur.cpp
)

if(APPLE)
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -std=c++17 -stdlib=libc++")
endif()

add_library(blur SHARED ${HEADERS} ${SOURCES})

set_target_properties(blur PROPERTIES
    PREFIX ""
    SUFFIX ".plugin"
)

# The public structures are packed, so the pointers in a static table of
# parameters (toonz_param_desc_t...) are not aligned. Apple's linker cannot put
# those in chained fixups, its default from macOS 12 on: for x86_64 it turns
# them off by itself, for arm64 it is an error ("pointer not aligned").
if(APPLE)
    set_property(TARGET blur APPEND_STRING PROPERTY
        LINK_FLAGS " -Wl,-no_fixup_chains")
endif()

include_directories(${PLUGINSDK_ROOT} ${PLUGINSDK_UTILS_PATH})
