# toonzscript: the scripts' QtScript bindings and engine, out of toonzlib
# (step 19b of doc/nexttoonz_core_noqt.md, decision Q3 (a), Q19-A (a)):
# above toonzlib, below toonzqt (its script console uses the engine). Built
# only with Qt; toonzlib no longer links QtScript.
#
# The files stay where they were: headers in include/toonz
# (scriptbinding*.h, scriptengine.h), sources in toonzlib/. Three languages'
# toonzlib.ts (Czech, Norwegian, Russian) record each text's file as
# "../../toonzlib/scriptbinding*.cpp"; with the files moved, lupdate would
# rewrite those paths. So toonzlib's lupdate input still lists them and
# toonzlib.ts does not change (decision Q19-A). What is defined here is
# exported under TOONZSCRIPT_EXPORTS.

set(MOC_HEADERS
    ../include/toonz/scriptbinding.h
    ${NEXTTOONZ_ROOT}/core/toonzlib/include/toonz/scriptbinding_centerline_vectorizer.h
    ${NEXTTOONZ_ROOT}/core/toonzlib/include/toonz/scriptbinding_files.h
    ${NEXTTOONZ_ROOT}/core/toonzlib/include/toonz/scriptbinding_image.h
    ${NEXTTOONZ_ROOT}/core/toonzlib/include/toonz/scriptbinding_image_builder.h
    ${NEXTTOONZ_ROOT}/core/toonzlib/include/toonz/scriptbinding_level.h
    ${NEXTTOONZ_ROOT}/core/toonzlib/include/toonz/scriptbinding_outline_vectorizer.h
    ${NEXTTOONZ_ROOT}/core/toonzlib/include/toonz/scriptbinding_rasterizer.h
    ${NEXTTOONZ_ROOT}/core/toonzlib/include/toonz/scriptbinding_renderer.h
    ${NEXTTOONZ_ROOT}/core/toonzlib/include/toonz/scriptbinding_scene.h
    ${NEXTTOONZ_ROOT}/core/toonzlib/include/toonz/scriptbinding_toonz_raster_converter.h
    ../include/toonz/scriptengine.h
)

set(SOURCES
    toonzlib/scriptbinding.cpp
    toonzlib/scriptbinding_centerline_vectorizer.cpp
    toonzlib/scriptbinding_files.cpp
    toonzlib/scriptbinding_image.cpp
    toonzlib/scriptbinding_image_builder.cpp
    toonzlib/scriptbinding_level.cpp
    toonzlib/scriptbinding_outline_vectorizer.cpp
    toonzlib/scriptbinding_rasterizer.cpp
    toonzlib/scriptbinding_renderer.cpp
    toonzlib/scriptbinding_scene.cpp
    toonzlib/scriptbinding_toonz_raster_converter.cpp
    toonzlib/scriptengine.cpp
)

qt5_wrap_cpp(SOURCES ${MOC_HEADERS})

add_library(toonzscript SHARED ${MOC_HEADERS} ${SOURCES})

target_compile_definitions(toonzscript PRIVATE TOONZSCRIPT_EXPORTS)

if(BUILD_ENV_APPLE)
    set_target_properties(toonzscript PROPERTIES
        INSTALL_NAME_DIR "@executable_path"
        BUILD_WITH_INSTALL_NAME_DIR ON
    )
endif()

target_link_libraries(toonzscript
    PRIVATE
        tnzqt
        toonzlib
        tnzext
        tnzbase
        tnzcore
        Qt5::Core Qt5::Gui Qt5::Script
)
