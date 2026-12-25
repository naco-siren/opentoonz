set(HEADERS
    include/permissionsmanager.h
    include/tscanner.h
    include/tcubicbezier.h
    include/tdoublekeyframe.h
    include/tdoubleparam.h
    tparam/tdoubleparamfile.h
    include/tdoubleparamrelayproperty.h
    include/tfxparam.h
    include/tnotanimatableparam.h
    include/tparam.h
    include/tparamchange.h
    include/tparamcontainer.h
    include/tparamset.h
    include/tspectrumparam.h
    include/ttonecurveparam.h
    include/tcolumnset.h
    include/tbasefx.h
    include/texternfx.h
    include/tfx.h
    include/tfxattributes.h
    include/tcacheresource.h
    include/tpassivecachemanager.h
    include/tpredictivecachemanager.h
    include/tfxcachemanager.h
    include/tfxutil.h
    include/tmacrofx.h
    include/trenderer.h
    include/trenderresourcemanager.h
    include/ttzpimagefx.h
    include/tcli.h
    include/tcolorutils.h
    include/tparamundo.h
    include/ttest.h
    include/texpression.h
    include/tgrammar.h
    include/tparser.h
    include/ttokenizer.h
    include/tunit.h
    include/tzeraryfx.h
)

set(SOURCES
    permissionsmanager.cpp
    stringtable.cpp
    tparam/tcubicbezier.cpp
    tparam/tdoublekeyframe.cpp
    tparam/tdoubleparam.cpp
    tparam/tdoubleparamfile.cpp
    tparam/tdoubleparamrelayproperty.cpp
    tparam/tnotanimatableparam.cpp
    tparam/tparam.cpp
    tparam/tparamcontainer.cpp
    tparam/tparamset.cpp
    tparam/tpixelparam.cpp
    tparam/tpointparam.cpp
    tparam/trangeparam.cpp
    tparam/tspectrumparam.cpp
    tparam/ttonecurveparam.cpp
    txsheet/tcolumnset.cpp
    tfx/binaryFx.cpp
    texternfx.cpp
    tfx/tfx.cpp
    tfx/tfxcachemanager.cpp
    tfx/tcacheresource.cpp
    tfx/tcacheresourcepool.cpp
    tfx/tpassivecachemanager.cpp
    tfx/tpredictivecachemanager.cpp
    tfxattributes.cpp
    tfxutil.cpp
    tfx/tmacrofx.cpp
    trasterfx.cpp
    tfx/trenderer.cpp
    tfx/trenderresourcemanager.cpp
    tfx/ttzpimagefx.cpp
    tfx/unaryFx.cpp
    tfx/zeraryFx.cpp
    tapptools/tcli.cpp
    tapptools/tcolorutils.cpp
    tapptools/tparamundo.cpp
    ttest/ttest.cpp
    expressions/texpression.cpp
    expressions/tgrammar.cpp
    expressions/tparser.cpp
    expressions/ttokenizer.cpp
    tunit/tunit.cpp
    tscannerparameters.cpp
)

# One library, with Qt in the build or without (WITH_QT=OFF), since step 20g
# of doc/nexttoonz_core_noqt.md; the scanners are tnzscanner's since step 20f,
# but for their parameters, which the scene keeps. The iPad build reads
# SOURCES too (tests/unit/tnzcore/ios_core.sh), a line a file: no comments inside it.
add_library(tnzbase SHARED ${HEADERS} ${SOURCES})

if(BUILD_ENV_APPLE)
    set(CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS} -Wl,-install_name,@executable_path/libtnzbase.dylib")
    add_dependencies(tnzbase tnzcore)
endif()

add_definitions(
    -DTNZBASE_EXPORTS
    -DTPARAM_EXPORTS
    -DTXSHEET_EXPORTS
    -DTFX_EXPORTS
    -DTAPPTOOLS_EXPORTS
    -DTTEST_EXPORTS
)

message("subdir: tnzbase")
message("Bin: " ${CMAKE_CURRENT_BINARY_DIR})
#message("Lib: " ${LIBRARY_OUTPUT_PATH})
#message("Exe: " ${EXECUTABLE_OUTPUT_PATH})
#message("Sources:" ${SOURCES})

target_link_libraries(tnzbase tnzcore)
