add_executable(tconverter
    tconverter.cpp
)

# A shell over the engine API since step 11.1c of
# doc/nexttoonz_core_noqt.md: the conversion is nexttoonzengine's
# (nt::ConvertJob); tconverter keeps its command line, using TCli and
# TFilePath from tnzbase and tnzcore.
target_link_libraries(tconverter
    Qt5::Core
    Qt5::Gui
    nexttoonzengine
    tnzqt
    # the formats through ffmpeg (step 13d)
    ffmpegio
    tnzbase
    tnzcore
)

# The desktop OpenGL drawing (tgl.h, tvectorgl.h, tofflinegl.h, ...): in
# tnzglview since step 8c of doc/nexttoonz_core_noqt.md; the shell installs
# it through the engine's hook.
target_link_libraries(tconverter tnzglview)
# toonzlib's OpenGL drawing (ToonzGlView::install()), step 17.1d
target_link_libraries(tconverter toonzglview)
# the GPU fxs (initStdFxGl(); tcomposer also loads the shader fxs), out of
# stdfx since step 19e
target_link_libraries(tconverter tnzstdfxgl)
