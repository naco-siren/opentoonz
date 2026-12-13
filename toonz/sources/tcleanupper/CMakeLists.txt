add_executable(tcleanup
    tcleanupper.cpp
)

# A shell over the engine API since step 11.2c of
# doc/nexttoonz_core_noqt.md: opening the scene, the cleanup and saving it
# are nexttoonzengine's (EngineUse::scenes, nt::CleanupJob); tcleanup keeps
# its command line, the render farm (tfarm), -tmsg and tcleanup.log
# (toonzlib's TUserLogAppend).
target_link_libraries(tcleanup
    nexttoonzengine
    tnzqt
    # the formats through ffmpeg (step 13d)
    ffmpegio
    Qt5::Core
    Qt5::Widgets
    toonzlib
    tfarm
    tnzbase
    tnzcore
)

# The desktop OpenGL drawing (tgl.h, tvectorgl.h, tofflinegl.h, ...): in
# tnzglview since step 8c of doc/nexttoonz_core_noqt.md; the shell installs
# it through the engine's hook.
target_link_libraries(tcleanup tnzglview)
# toonzlib's OpenGL drawing (ToonzGlView::install()), step 17.1d
target_link_libraries(tcleanup toonzglview)
# the GPU fxs (initStdFxGl(); tcomposer also loads the shader fxs), out of
# stdfx since step 19e
target_link_libraries(tcleanup tnzstdfxgl)
