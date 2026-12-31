# NextToonzNative: the application on AppKit, without Qt and without OpenGL
# (section 7 of doc/nexttoonz_native_shell_tools.md), in the builds with Qt
# and without. What it shares with a later iPad shell is core/shell.

set(HEADERS
    ntappdelegate.h
    ntcanvasview.h
    ntcolorwheel.h
    nticons.h
    ntexportform.h
    ntform.h
    ntimport.h
    ntmainview.h
    ntonionopacity.h
    ntoptionsbar.h
    ntpalettepanel.h
    ntpicture.h
    ntplayer.h
    ntscenesettings.h
    ntslider.h
    ntstrings.h
    nttilerenderer.h
    nttimelinepanel.h
    nttimelinepicture.h
    nttoolbox.h
    nttools.h
    nttoolservices.h
)
set(SOURCES
    main.mm
    ntappdelegate.mm
    ntcanvasview.mm
    ntcolorwheel.mm
    nticons.mm
    ntexportform.mm
    ntform.mm
    ntimport.mm
    ntmainview.mm
    ntonionopacity.mm
    ntoptionsbar.mm
    ntpalettepanel.mm
    ntpicture.mm
    ntplayer.mm
    ntscenesettings.mm
    ntslider.mm
    nttilerenderer.mm
    nttimelinepanel.mm
    nttimelinepicture.mm
    nttoolbox.mm
    nttools.mm
    nttoolservices.mm
    ../tnzapple/ttextservice_apple.cpp
    ../tnzapple/ttextoutlines_apple.cpp
)

# The pictures of the tools are the Qt application's (nticons.mm)
file(GLOB ICONS CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/../toonz/icons/dark/tools/20x20/*.svg)
set_source_files_properties(${ICONS} PROPERTIES
    MACOSX_PACKAGE_LOCATION Resources/icons/tools)
set(_xsheet ${CMAKE_CURRENT_SOURCE_DIR}/../../../stuff/config/qss/Default/imgs/white/xsheet)
set(TIMELINE_ICONS ${_xsheet}/x_prev_eye_on.svg ${_xsheet}/x_prev_eye_off.svg
    ${_xsheet}/x_lock_on.svg ${_xsheet}/x_lock_off.svg)
set(_actions ${CMAKE_CURRENT_SOURCE_DIR}/../toonz/icons/dark/actions/16x16)
list(APPEND TIMELINE_ICONS ${_actions}/play.svg ${_actions}/loop.svg
    ${_actions}/pause.svg)
set_source_files_properties(${TIMELINE_ICONS} PROPERTIES
    MACOSX_PACKAGE_LOCATION Resources/icons/timeline)

add_executable(NextToonzNative MACOSX_BUNDLE ${HEADERS} ${SOURCES} ${ICONS}
    ${TIMELINE_ICONS})

target_compile_options(NextToonzNative PRIVATE -fobjc-arc)
target_include_directories(NextToonzNative PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../tnzapple)
set_target_properties(NextToonzNative PROPERTIES
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/Info.plist.in)

target_link_libraries(NextToonzNative PRIVATE
    tnzshell
    nexttoonzengine
    tnztools
    tnzstdfx
    toonzlib
    tnzbase
    tnzcore
    "-framework AppKit"
    "-framework CoreGraphics"
    "-framework CoreText"
    "-framework ImageIO"
    "-framework Metal"
    "-framework QuartzCore"
    "-framework UniformTypeIdentifiers"
)

# The libraries go beside the program, where their names say they are
foreach(_lib tnzshell nexttoonzengine tnztools tnzstdfx toonzlib sound image
        colorfx tnzext tnzbase tnzcore ${NEXTTOONZ_CANVAS_LIBS})
    add_custom_command(TARGET NextToonzNative POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:${_lib}> $<TARGET_FILE_DIR:NextToonzNative>
        VERBATIM)
endforeach()
