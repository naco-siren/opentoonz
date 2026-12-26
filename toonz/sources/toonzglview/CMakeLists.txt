# toonzglview: the interface's OpenGL drawing of scenes and images, above
# toonzlib (step 17.1 of doc/nexttoonz_core_noqt.md, decision Q17-B (a)).
# What toonzlib drew on the interactive canvas with OpenGL comes here, and
# (from 17.1d) its offline OpenGL fallbacks register from here, so that
# toonzlib links no OpenGL. Not to be confused with tnzglview, which is
# below toonzlib (tnzcore's and colorfx's OpenGL, step 8c): toonzglview
# uses both.
#
# Headers stay in include/toonz; what is defined here is exported under
# TOONZGLVIEW_EXPORTS.

set(HEADERS
    ../include/toonz/toonzglview.h
    ../include/toonz/imagepaintergl.h
    ../include/toonz/openglpainter.h
    ../include/toonz/glrasterpainter.h
    ../include/toonz/gltoolpainter.h
    ../include/toonz/strokegeneratorgl.h
    ${NEXTTOONZ_ROOT}/core/toonzlib/include/toonz/textureutils.h
    texturemanager.h
)

set(SOURCES
    toonzglview.cpp
    imagepainter.cpp
    # step 17.1d: RasterPainter's OpenGL, OpenGlPainter, the scene renders,
    # Plastic's textures and fallback
    stagevisitorgl.cpp
    scenerendergl.cpp
    plasticdeformerfxgl.cpp
    glrasterpainter.cpp
    # the tools' painter on the OpenGL viewer
    gltoolpainter.cpp
    strokegeneratorgl.cpp
    texturemanager.cpp
    textureutils.cpp
    # step 17.1e: the vector rasterising fallbacks, TTextureStyle's drawing
    vectorrasterizergl.cpp
    stylesgl.cpp
)

add_library(toonzglview SHARED ${HEADERS} ${SOURCES})

target_compile_definitions(toonzglview PRIVATE TOONZGLVIEW_EXPORTS)

# toonzlib's private headers (imagebuilders.h: the image loader's data, for
# the Plastic textures of levels)
target_include_directories(toonzglview PRIVATE ${NEXTTOONZ_ROOT}/core/toonzlib)

if(GLEW_FOUND)
    target_include_directories(toonzglview PRIVATE ${GLEW_INCLUDE_DIRS})
else()
    target_include_directories(toonzglview PRIVATE
        ${SDKROOT}/glew/glew-1.9.0/include)
endif()

if(BUILD_ENV_APPLE)
    set_target_properties(toonzglview PROPERTIES
        INSTALL_NAME_DIR "@executable_path"
        BUILD_WITH_INSTALL_NAME_DIR ON
    )
endif()

target_link_libraries(toonzglview
    PRIVATE
        toonzlib
        tnzglview
        tnzext
        tnzbase
        tnzcore
        Qt5::Core Qt5::Gui Qt5::OpenGL
        ${GL_LIB} ${GLU_LIB} ${GLUT_LIB} ${GLEW_LIB}
)
if(BUILD_ENV_MSVC)
    target_link_libraries(toonzglview PRIVATE opengl32.lib glu32.lib)
endif()
