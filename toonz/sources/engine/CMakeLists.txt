# nexttoonzengine: the engine API (include/engine/, step 11 of
# doc/nexttoonz_core_noqt.md). Its headers take no Qt and no core types;
# the implementation uses toonzlib and, until step 20, Qt. It does not link
# toonzqt or tnzglview: the shell installs plugins and the desktop OpenGL
# through the hooks of nt::EngineConfig (decision Q11-F).

set(HEADERS
    ../include/engine/ntexport.h
    ../include/engine/ntstatus.h
    ../include/engine/ntpixelbuffer.h
    ../include/engine/ntengine.h
    ../include/engine/ntscene.h
    ../include/engine/ntrenderjob.h
    ../include/engine/ntconvertjob.h
    ../include/engine/ntcleanupjob.h
    ntengine_p.h
)
set(SOURCES
    ntstatus.cpp
    ntengine.cpp
    ntrenderjob.cpp
    ntconvertjob.cpp
    ntcleanupjob.cpp
)

add_library(nexttoonzengine SHARED ${HEADERS} ${SOURCES})
target_compile_definitions(nexttoonzengine PRIVATE NT_ENGINE_BUILD)

if(BUILD_ENV_APPLE)
    set_target_properties(nexttoonzengine PROPERTIES
        INSTALL_NAME_DIR "@executable_path"
        BUILD_WITH_INSTALL_NAME_DIR ON
    )
endif()

target_link_libraries(nexttoonzengine
    PRIVATE
        toonzlib
        tnzstdfx
        sound
        image
        colorfx
        tnzbase
        tnzcore
        Qt5::Core
        Qt5::Gui
        Qt5::Widgets
        # the OpenGL fallback of a converted vector level (ntconvertjob.cpp,
        # TOfflineGL): it came through stdfx until stdfx stopped linking
        # OpenGL (step 19e)
        tnzglview
)
