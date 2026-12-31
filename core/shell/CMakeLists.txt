# tnzshell: what a native shell (AppKit's, later the iPad's) has in common,
# without any window system (section 7 of doc/nexttoonz_native_shell_tools.md):
# the application object of the tools, the canvas and the open scene.

set(HEADERS
    include/shell/shellapplication.h
    include/shell/shellcellselection.h
    include/shell/shellcolumnselection.h
    include/shell/shellcommands.h
    include/shell/shelldocument.h
    include/shell/shellexport.h
    include/shell/shellimport.h
    include/shell/shelllayers.h
    include/shell/shellonionskin.h
    include/shell/shellpalette.h
    include/shell/shellplayback.h
    include/shell/shellrecovery.h
    include/shell/shellscenesettings.h
    include/shell/shelltext.h
    include/shell/shelltimeline.h
    include/shell/shelltimelinelayout.h
    include/shell/shelltooloptions.h
    include/shell/shellviewport.h
)
set(SOURCES
    shellapplication.cpp
    shellcellselection.cpp
    shellcolumnselection.cpp
    shellcommands.cpp
    shelldocument.cpp
    shellexport.cpp
    shellimport.cpp
    shelllayers.cpp
    shellonionskin.cpp
    shellpalette.cpp
    shellplayback.cpp
    shellrecovery.cpp
    shellscenesettings.cpp
    shellsound.cpp
    shelltext.cpp
    shelltimeline.cpp
    shelltooloptions.cpp
    shellviewport.cpp
    shellwaveform.cpp
)

add_library(tnzshell SHARED ${HEADERS} ${SOURCES})

# Movies written by the system (the iPad's build has them as well:
# tests/unit/tnzcore/ios_core.sh)
if(BUILD_ENV_APPLE)
    target_sources(tnzshell PRIVATE
        include/shell/shellmovie.h shellmovie_apple.mm shellsound_apple.mm)
    set_source_files_properties(shellmovie_apple.mm shellsound_apple.mm PROPERTIES
        COMPILE_OPTIONS -fobjc-arc)
    target_link_libraries(tnzshell
        "-framework AVFoundation" "-framework CoreMedia"
        "-framework CoreVideo" "-framework Foundation")
endif()

target_compile_definitions(tnzshell PRIVATE TNZSHELL_EXPORTS)
target_include_directories(tnzshell PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

if(BUILD_ENV_APPLE)
    set_target_properties(tnzshell PROPERTIES
        INSTALL_NAME_DIR "@executable_path"
        BUILD_WITH_INSTALL_NAME_DIR ON
    )
endif()

target_link_libraries(tnzshell
    nexttoonzengine tnztools toonzlib tnzext tnzbase tnzcore tnzcanvas)
