set(HEADERS
    include/colorfx.h
    colorfxutils.h
    rasterstyles.h
    regionstyles.h
    strokestyles.h
    flowlinestrokestyle.h
)

set(SOURCES
    colorfx.cpp
    colorfxutils.cpp
    rasterstyles.cpp
    regionstyles.cpp
    strokestyles.cpp
    flowlinestrokestyle.cpp
)

add_library(colorfx SHARED ${HEADERS} ${SOURCES})

if(WITH_TRANSLATION)
    add_translation(colorfx ${HEADERS} ${SOURCES})
    add_compile_translations_command(colorfx colorfx)
endif()

add_definitions(
    -D_USRDLL
    -DCOLORFX_EXPORTS
    -DUSE_MESA
)

if(BUILD_ENV_APPLE)
    set(CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS} -Wl,-install_name,@executable_path/libcolorfx.dylib")
endif()

message("subdir: colorfx")

# No OpenGL since step 8c (doc/nexttoonz_core_noqt.md): the OpenGL drawers
# of these styles (${NEXTTOONZ_ROOT}/toonz/sources/tnzglview/colorfx/colorfx_gl.cpp) are built into tnzglview. No Qt of its own
# since step 20b. They use nothing of tnzbase.
target_link_libraries(colorfx tnzcore)

# The styles of this library draw on the canvas interface.
target_link_libraries(colorfx tnzcanvas)
