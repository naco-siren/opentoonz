# tnzstdfxgl: the GPU fxs, out of tnzstdfx (step 19e of
# doc/nexttoonz_core_noqt.md, decision Q19-B (a)): the shader fxs (declared
# at run time from the interfaces in library/shaders; SCMDelegate starts
# their OpenGL context on each render), the flow paint brush, and pins.cpp
# (no callers; kept for the owner to decide). Desktop only: it draws with
# Qt's OpenGL classes, GLEW and GLU. The programs that rendered these fxs
# install it (initStdFxGl(), loadShaderInterfaces()); a program without it
# reads such fxs as placeholders (include/stdfx/fxplaceholder.h).
#
# The files stay in stdfx/ and include/stdfx/; what is defined here is
# exported under TNZSTDFXGL_EXPORTS.

set(HEADERS
    ../include/stdfx/shaderfx.h
    ../include/stdfx/shaderinterface.h
    ../include/stdfx/shadingcontext.h
    stdfx/iwa_flowpaintbrushfx.h
    ${NEXTTOONZ_ROOT}/core/stdfx/offscreengl.h
    stdfx/pins.h
)

set(SOURCES
    stdfx/shaderfx.cpp
    stdfx/shaderinterface.cpp
    stdfx/shadingcontext.cpp
    stdfx/iwa_flowpaintbrushfx.cpp
    stdfx/pins.cpp
)

add_library(tnzstdfxgl SHARED ${HEADERS} ${SOURCES})

target_compile_definitions(tnzstdfxgl PRIVATE _USRDLL TNZSTDFXGL_EXPORTS)

target_include_directories(tnzstdfxgl PRIVATE ${NEXTTOONZ_ROOT}/core/stdfx)

if(GLEW_FOUND)
    target_include_directories(tnzstdfxgl SYSTEM PRIVATE ${GLEW_INCLUDE_DIRS})
else()
    target_include_directories(tnzstdfxgl SYSTEM PRIVATE
        ${SDKROOT}/glew/glew-1.9.0/include)
endif()

if(BUILD_ENV_APPLE)
    set_target_properties(tnzstdfxgl PROPERTIES
        INSTALL_NAME_DIR "@executable_path"
        BUILD_WITH_INSTALL_NAME_DIR ON
    )
endif()

_find_toonz_library(TNZLIBS "tnzcore;tnzbase;toonzlib")

target_link_libraries(tnzstdfxgl
    tnzstdfx
    tnzqt
    ${TNZLIBS}
    tnzglview
    Qt5::Core Qt5::Gui Qt5::OpenGL
    ${GL_LIB} ${GLEW_LIB} ${PTHREAD_LIBRARY}
)

# GLU, which shadingcontext.cpp and iwa_flowpaintbrushfx.cpp call directly
# (gluOrtho2D and the like): linked here, not through another library, since
# on Windows a DLL must resolve its own imports (doc/nexttoonz_core_noqt.md,
# 8.56). On macOS GLU is part of the OpenGL framework (GL_LIB).
if(BUILD_ENV_MSVC)
    target_link_libraries(tnzstdfxgl glu32.lib)
elseif(GLU_LIB)
    target_link_libraries(tnzstdfxgl ${GLU_LIB})
endif()
