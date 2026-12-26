# tnztoolsqt: what of the tools is made of Qt, out of tnztools since the split
# of doc/nexttoonz_native_shell_tools.md (route B): the option bars, the type
# tool, the cursors, the screen picker, and what the tools ask of the interface
# (toolservicesqt.cpp, toolrasterqt.cpp). It installs these, and registers the
# type tool, when it is loaded.

set(MOC_HEADERS
    plastictooloptions.h
    tooloptionscontrols.h
    ../include/tools/screenpicker.h
    ../include/tools/toolhandle.h
    ../include/tools/tooloptions.h
)

set(HEADERS
    ${MOC_HEADERS}
    typetooltext.h
    ../include/tools/cursormanager.h
    ../include/tools/toolapplicationqt.h
    ../include/tools/toolviewer.h
)

set(SOURCES
    cursormanager.cpp
    plastictooloptions.cpp
    screenpicker.cpp
    toolhandle.cpp
    tooloptions.cpp
    tooloptionscontrols.cpp
    toolrasterqt.cpp
    toolservicesqt.cpp
    typetool.cpp
    typetooltext.cpp
)

if(WITH_TRANSLATION)
    # The texts of both libraries are in tnztools.ts, as they have always been.
    file(GLOB_RECURSE TNZTOOLS_TRANSLATED_SOURCES
        ${NEXTTOONZ_ROOT}/core/tnztools/*.h ${NEXTTOONZ_ROOT}/core/tnztools/*.cpp)
    add_translation(tnztools ${HEADERS} ${SOURCES}
        ${TNZTOOLS_TRANSLATED_SOURCES})
endif()

set(RESOURCES tnztools.qrc)

qt5_add_resources(SOURCES ${RESOURCES})

qt5_wrap_cpp(SOURCES ${MOC_HEADERS})

add_library(tnztoolsqt SHARED ${HEADERS} ${SOURCES} ${RESOURCES})

if(WITH_TRANSLATION)
    add_compile_translations_command(tnztoolsqt tnztools)
endif()

target_compile_definitions(tnztoolsqt PRIVATE TNZTOOLSQT_EXPORTS)

if(BUILD_ENV_APPLE)
    set_target_properties(tnztoolsqt PROPERTIES
        INSTALL_NAME_DIR "@executable_path"
        BUILD_WITH_INSTALL_NAME_DIR ON
    )
endif()

message("subdir: tnztoolsqt")
message("Bin: " ${CMAKE_CURRENT_BINARY_DIR})

target_include_directories(tnztoolsqt PRIVATE
    ../include/tools
    # the option bars know the tools
    ${NEXTTOONZ_ROOT}/core/tnztools
    ${NEXTTOONZ_ROOT}/core/tnztools/include/tools
)

target_link_libraries(tnztoolsqt Qt5::Core Qt5::Gui Qt5::Widgets Qt5::Network
    tnztools toonzqt toonzlib tnzext tnzbase tnzcore)
# DVGui::warning, in tfarm since step 13c
target_link_libraries(tnztoolsqt tfarm)
# The core's members with Qt types (step 20c of doc/nexttoonz_core_noqt.md)
target_link_libraries(tnztoolsqt tnzqt)

# No OpenGL here either (step 7 of doc/nexttoonz_phase3_canvas.md,
# ci-scripts/check_core_links.sh): toonzqt brings its own to the command line,
# what is not used stays out.
if(BUILD_ENV_APPLE)
    set_property(TARGET tnztoolsqt APPEND_STRING PROPERTY LINK_FLAGS " -Wl,-dead_strip_dylibs")
elseif(UNIX)
    set_property(TARGET tnztoolsqt APPEND_STRING PROPERTY LINK_FLAGS " -Wl,--as-needed")
endif()
