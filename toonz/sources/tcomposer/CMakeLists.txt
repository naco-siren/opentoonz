add_executable(tcomposer
    tcomposer.cpp
)

target_link_libraries(tcomposer
    # the scene, the render: through the engine API (step 11c of
    # doc/nexttoonz_core_noqt.md)
    nexttoonzengine
    tnzqt
    # the formats through ffmpeg (step 13d)
    ffmpegio
    Qt5::Core
    Qt5::Gui
    Qt5::Widgets
    toonzlib
    tfarm
    tnzstdfx
    sound
    image
    colorfx
    # third-party fx plugins; not toonzqt, which had their host before step 21f
    tnzfxplugins
)

# The desktop OpenGL drawing (tgl.h, tvectorgl.h, tofflinegl.h, ...): in
# tnzglview since step 8c of doc/nexttoonz_core_noqt.md.
target_link_libraries(tcomposer tnzglview)
# toonzlib's OpenGL drawing (ToonzGlView::install()), step 17.1d
target_link_libraries(tcomposer toonzglview)
# the GPU fxs (initStdFxGl(); tcomposer also loads the shader fxs), out of
# stdfx since step 19e
target_link_libraries(tcomposer tnzstdfxgl)
