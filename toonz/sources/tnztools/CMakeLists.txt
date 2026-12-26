set(MOC_HEADERS
    plastictooloptions.h
    skeletonsubtools.h
    tooloptionscontrols.h
    ../include/tools/imagegrouping.h
    ../include/tools/screenpicker.h
    ../include/tools/toolhandle.h
    ../include/tools/tooloptions.h
)

set(HEADERS
    ${MOC_HEADERS}
    edittool.h
    edittoolgadgets.h
    filltool.h
    fullcolorbrushtool.h
    geometrictool.h
    plastictool.h
    toonzrasterbrushtool.h
    viewtools.h
    controlpointselection.h
    controlpointeditortool.h
    fullcolorfilltool.h
    autofill.h
    typetooltext.h
    bluredbrush.h
    hookselection.h
    mypainttoonzbrush.h
    rasterselectiontool.h
    rgbpickertool.h
    rulertool.h
    selectiontool.h
    setsaveboxtool.h
    shifttracetool.h
    stylepickertool.h
    toonzvectorbrushtool.h
    vectorselectiontool.h
    assistants/assistantellipse.h
    assistants/assistantline.h
    assistants/assistantvanishingpoint.h
    ../include/tools/RGBpicker.h
    ../include/tools/cursormanager.h
    ../include/tools/cursors.h
    ../include/tools/levelselection.h
    ../include/tools/rasterselection.h
    ../include/tools/strokeselection.h
    ../include/tools/vectoralignment.h
    ../include/tools/rulerview.h
    ../include/tools/stylepicker.h
    ../include/tools/tool.h
    ../include/tools/toolcommandids.h
    ../include/tools/toolevents.h
    ../include/tools/toolhandlecore.h
    ../include/tools/toollisteners.h
    ../include/tools/toolmenu.h
    ../include/tools/toolviewer.h
    ../include/tools/toolviewport.h
    ../include/tools/toolutils.h
    ../include/tools/tooltimer.h
    ../include/tools/keyhistory.h
    ../include/tools/inputstate.h
    ../include/tools/track.h
    ../include/tools/inputmanager.h
    ../include/tools/assistant.h
    ../include/tools/editassistantstool.h
    ../include/tools/replicator.h
    ../include/tools/modifiers/modifierassistants.h
    ../include/tools/modifiers/modifierclone.h
    ../include/tools/modifiers/modifierjitter.h
    ../include/tools/modifiers/modifierline.h
    ../include/tools/modifiers/modifiersegmentation.h
    ../include/tools/modifiers/modifiersimplify.h
    ../include/tools/modifiers/modifiersmooth.h
    ../include/tools/modifiers/modifiertangents.h
    ../include/tools/modifiers/modifiertest.h
    ../include/tools/assistants/guidelineline.h
    ../include/tools/assistants/guidelineellipse.h
)

set(SOURCES
    autofillpli.cpp
    autofilltlv.cpp
    cursormanager.cpp
    stylepicker.cpp
    tool.cpp
    toolhandle.cpp
    toolhandlecore.cpp
    toolutils.cpp
    bendertool.cpp
    bluredbrush.cpp
    controlpointeditortool.cpp
    cuttertool.cpp
    edittool.cpp
    edittoolgadgets.cpp
    filltool.cpp
    fullcolorbrushtool.cpp
    fullcolorerasertool.cpp
    fullcolorfilltool.cpp
    geometrictool.cpp
    hooktool.cpp
    hookselection.cpp
    imagegrouping.cpp
    irontool.cpp
    levelselection.cpp
    magnettool.cpp
    morphtool.cpp
    paintbrushtool.cpp
    pinchtool.cpp
    plastictool.cpp
    plastictool_animate.cpp
    plastictooloptions.cpp
    plastictool_build.cpp
    plastictool_meshedit.cpp
    plastictool_rigidity.cpp
    pumptool.cpp
    rastererasertool.cpp
    rastertapetool.cpp
    rasterselectiontool.cpp
    rgbpickertool.cpp
    selectiontool.cpp
    setsaveboxtool.cpp
    skeletonsubtools.cpp
    skeletontool.cpp
    stylepickertool.cpp
    trackertool.cpp
    typetool.cpp
    typetooltext.cpp
    tooloptionscontrols.cpp
    tooloptions.cpp
    vectorerasertool.cpp
    vectorselectiontool.cpp
    vectortapetool.cpp
    viewtools.cpp
    controlpointselection.cpp
    rasterselection.cpp
    strokeselection.cpp
    screenpicker.cpp
    fingertool.cpp
    rulertool.cpp
    mypainttoonzbrush.cpp
    shifttracetool.cpp
    toonzrasterbrushtool.cpp
    toonzvectorbrushtool.cpp
    tooltimer.cpp
    toolviewport.cpp
    inputstate.cpp
    track.cpp
    inputmanager.cpp
    assistant.cpp
    replicator.cpp
    modifiers/modifierassistants.cpp
    modifiers/modifierclone.cpp
    modifiers/modifierjitter.cpp
    modifiers/modifierline.cpp
    modifiers/modifiersegmentation.cpp
    modifiers/modifiersimplify.cpp
    modifiers/modifiersmooth.cpp
    modifiers/modifiertangents.cpp
    modifiers/modifiertest.cpp
    assistants/guidelineline.cpp
    assistants/guidelineellipse.cpp
    assistants/assistantellipse.cpp
    assistants/assistantfisheye.cpp
    assistants/assistantline.cpp
    assistants/assistantperspective.cpp
    assistants/assistantvanishingpoint.cpp
    assistants/replicatoraffine.cpp
    assistants/replicatorgrid.cpp
    assistants/replicatorjitter.cpp
    assistants/replicatormirror.cpp
    assistants/replicatorstar.cpp
    editassistantstool.cpp
)

set(RESOURCES tnztools.qrc)

qt5_add_resources(SOURCES ${RESOURCES})

qt5_wrap_cpp(SOURCES ${MOC_HEADERS})

add_library(tnztools SHARED ${HEADERS} ${SOURCES} ${RESOURCES})

if(WITH_TRANSLATION)
    add_translation(tnztools ${HEADERS} ${SOURCES})
    add_compile_translations_command(tnztools tnztools)
endif()

add_definitions(
    -DTNZTOOLS_EXPORTS
)

if(BUILD_ENV_APPLE)
    set(CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS} -Wl,-install_name,@executable_path/libtnztools.dylib")
    add_dependencies(tnztools tnzcore tnzbase tnzext toonzlib toonzqt)
endif()

message("subdir: tnztools")
message("Bin: " ${CMAKE_CURRENT_BINARY_DIR})

include_directories(
    SYSTEM
    ${SDKROOT}/superlu/SupperLU_4.1/SRC
)
include_directories(
    ../include/tools
)

_find_toonz_library(EXTRA_LIBS "tnzcore;tnzbase;tnzext;toonzlib;toonzqt")

target_link_libraries(tnztools Qt5::Core Qt5::Gui Qt5::Widgets Qt5::Network ${EXTRA_LIBS} ${MYPAINT_LIB_LDFLAGS})

# The tools draw through a TToolPainter (step 7 of
# doc/nexttoonz_phase3_canvas.md): no library with OpenGL is linked here
# (ci-scripts/check_core_links.sh). toonzqt, for the options bar, brings its
# own to the command line: what is not used stays out.
if(BUILD_ENV_APPLE)
    set_property(TARGET tnztools APPEND_STRING PROPERTY LINK_FLAGS " -Wl,-dead_strip_dylibs")
elseif(UNIX)
    set_property(TARGET tnztools APPEND_STRING PROPERTY LINK_FLAGS " -Wl,--as-needed")
endif()
# DVGui::warning, in tfarm since step 13c
target_link_libraries(tnztools tfarm)
# The core's members with Qt types (step 20c of doc/nexttoonz_core_noqt.md)
target_link_libraries(tnztools tnzqt)
