# tnztools: the tools, which draw, edit and select on the canvas. In the core
# since the split of doc/nexttoonz_native_shell_tools.md (route B): no Qt, no
# OpenGL. What they ask of the interface (questions, menus, cursors, icons) is
# in tools/toolservices.h; the option bars and what else is made of widgets are in tnztoolsqt, above toonzqt.
#
# The tools register themselves when the library is loaded.

set(HEADERS
    assistants/assistantellipse.h
    assistants/assistantline.h
    assistants/assistantvanishingpoint.h
    autofill.h
    bluredbrush.h
    controlpointeditortool.h
    controlpointselection.h
    edittool.h
    edittoolgadgets.h
    filltool.h
    fullcolorbrushtool.h
    fullcolorfilltool.h
    geometrictool.h
    hookselection.h
    include/tools/RGBpicker.h
    include/tools/assistant.h
    include/tools/assistants/guidelineellipse.h
    include/tools/assistants/guidelineline.h
    include/tools/cursors.h
    include/tools/editassistantstool.h
    include/tools/imagegrouping.h
    include/tools/inputmanager.h
    include/tools/inputstate.h
    include/tools/keyhistory.h
    include/tools/levelselection.h
    include/tools/modifiers/modifierassistants.h
    include/tools/modifiers/modifierclone.h
    include/tools/modifiers/modifierjitter.h
    include/tools/modifiers/modifierline.h
    include/tools/modifiers/modifiersegmentation.h
    include/tools/modifiers/modifiersimplify.h
    include/tools/modifiers/modifiersmooth.h
    include/tools/modifiers/modifiertangents.h
    include/tools/modifiers/modifiertest.h
    include/tools/pinchtool.h
    include/tools/rasterselection.h
    include/tools/replicator.h
    include/tools/rulerview.h
    include/tools/strokeselection.h
    include/tools/stylepicker.h
    include/tools/tool.h
    include/tools/toolcommandids.h
    include/tools/toolevents.h
    include/tools/toolhandlecore.h
    include/tools/toollisteners.h
    include/tools/toolmenu.h
    include/tools/toolraster.h
    include/tools/toolservices.h
    include/tools/tooltimer.h
    include/tools/toolutils.h
    include/tools/toolviewport.h
    include/tools/track.h
    include/tools/vectoralignment.h
    morphtool.h
    mypainttoonzbrush.h
    plastictool.h
    rasterselectiontool.h
    rgbpickertool.h
    rulertool.h
    selectiontool.h
    setsaveboxtool.h
    shifttracetool.h
    skeletonsubtools.h
    skeletontool.h
    stylepickertool.h
    toonzrasterbrushtool.h
    toonzvectorbrushtool.h
    trailcyclestate.h
    trailstamp.h
    typetool.h
    typetooltext.h
    vectorselectiontool.h
    viewtools.h
)

set(SOURCES
    assistant.cpp
    assistants/assistantellipse.cpp
    assistants/assistantfisheye.cpp
    assistants/assistantline.cpp
    assistants/assistantperspective.cpp
    assistants/assistantvanishingpoint.cpp
    assistants/guidelineellipse.cpp
    assistants/guidelineline.cpp
    assistants/replicatoraffine.cpp
    assistants/replicatorgrid.cpp
    assistants/replicatorjitter.cpp
    assistants/replicatormirror.cpp
    assistants/replicatorstar.cpp
    autofillpli.cpp
    autofilltlv.cpp
    bendertool.cpp
    bluredbrush.cpp
    controlpointeditortool.cpp
    controlpointselection.cpp
    cuttertool.cpp
    editassistantstool.cpp
    edittool.cpp
    edittoolgadgets.cpp
    filltool.cpp
    fingertool.cpp
    fullcolorbrushtool.cpp
    fullcolorerasertool.cpp
    fullcolorfilltool.cpp
    geometrictool.cpp
    hookselection.cpp
    hooktool.cpp
    imagegrouping.cpp
    inputmanager.cpp
    inputstate.cpp
    irontool.cpp
    levelselection.cpp
    magnettool.cpp
    modifiers/modifierassistants.cpp
    modifiers/modifierclone.cpp
    modifiers/modifierjitter.cpp
    modifiers/modifierline.cpp
    modifiers/modifiersegmentation.cpp
    modifiers/modifiersimplify.cpp
    modifiers/modifiersmooth.cpp
    modifiers/modifiertangents.cpp
    modifiers/modifiertest.cpp
    morphtool.cpp
    mypainttoonzbrush.cpp
    paintbrushtool.cpp
    pinchtool.cpp
    plastictool.cpp
    plastictool_animate.cpp
    plastictool_build.cpp
    plastictool_meshedit.cpp
    plastictool_rigidity.cpp
    pumptool.cpp
    rastererasertool.cpp
    rasterselection.cpp
    rasterselectiontool.cpp
    rastertapetool.cpp
    replicator.cpp
    rgbpickertool.cpp
    rulertool.cpp
    selectiontool.cpp
    setsaveboxtool.cpp
    shifttracetool.cpp
    skeletonsubtools.cpp
    skeletontool.cpp
    strokeselection.cpp
    stylepicker.cpp
    stylepickertool.cpp
    tool.cpp
    toolhandlecore.cpp
    toolraster.cpp
    toolservices.cpp
    tooltimer.cpp
    toolutils.cpp
    toolviewport.cpp
    toonzrasterbrushtool.cpp
    toonzvectorbrushtool.cpp
    track.cpp
    trackertool.cpp
    typetool.cpp
    typetooltext.cpp
    vectorerasertool.cpp
    vectorselectiontool.cpp
    vectortapetool.cpp
    viewtools.cpp
)

add_library(tnztools SHARED ${HEADERS} ${SOURCES})

target_compile_definitions(tnztools PRIVATE TNZTOOLS_EXPORTS)
target_include_directories(tnztools
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include/tools
)
target_include_directories(tnztools SYSTEM PRIVATE ${MYPAINT_LIB_INCLUDE_DIRS})

if(BUILD_ENV_APPLE)
    set_target_properties(tnztools PROPERTIES
        INSTALL_NAME_DIR "@executable_path"
        BUILD_WITH_INSTALL_NAME_DIR ON
    )
endif()

target_link_libraries(tnztools toonzlib tnzext tnzbase tnzcore tnzcanvas
    ${MYPAINT_LIB_LDFLAGS})
