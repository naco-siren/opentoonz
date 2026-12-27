# tnzqt: the Qt side of the core (step 20 of doc/nexttoonz_core_noqt.md,
# decision Q20-A (b)): the members of the core's classes that take or give
# Qt types (TFilePath(QString) and the like), declared in the core's headers
# and defined here, and not in the core's libraries; the classes that are
# Qt's by nature (TFont, QtRunnable, TFunctorInvoker); and Qt behind the
# core's services, which each program sets first in its main() with
# TnzQt::installServices() (tnzqt.h, step 20e). The
# interface, the desktop programs and the libraries between them link it; a
# build without Qt has no such members and does not build it.
#
# The classes are the core's: on Windows, where they are imported from the
# core's DLLs, defining a member of theirs here has not been tried with MSVC
# (known issue 103).

set(MOC_HEADERS
    ../include/tfunctorinvoker.h
    ../include/tthread_qt.h
    tthreadp.h
)

set(SOURCES
    audioscrubplayer_qt.cpp
    installservices.cpp
    levelformat_qt.cpp
    preferences_qt.cpp
    stage2_qt.cpp
    tcli_qt.cpp
    tcolorstyles_qt.cpp
    tcontenthistory_qt.cpp
    tcontenthistorydate_qt.cpp
    tfilepath_letters_qt.cpp
    tfilepath_qt.cpp
    tfont_qt.cpp
    tfunctorinvoker.cpp
    tfxattributes_qt.cpp
    threadmessage_qt.cpp
    timage_io_qt.cpp
    timagecache_qt.cpp
    tkeyvaluestore_qt.cpp
    tlevel_io_qt.cpp
    tnotanimatableparam_qt.cpp
    tproperty_qt.cpp
    tshiftjis_qt.cpp
    tsound_io_qt.cpp
    tstageobject_qt.cpp
    tstream_qt.cpp
    tsystem_services_qt.cpp
    ttextoutlines_qt.cpp
    ttextservice_qt.cpp
    tthread_qt.cpp
    ttonecurveparam_qt.cpp
    ttranslatabletext_qt.cpp
    txshsoundcolumn_qt.cpp
    txshsoundtextlevel_qt.cpp
)

# Windows keeps its file-system code, these members with it, in tnzcore
if(NOT BUILD_TARGET_WIN)
    list(APPEND SOURCES tsystem_qt.cpp)
endif()

if(BUILD_TARGET_APPLE)
    list(APPEND SOURCES windowrestoration_mac.mm)
endif()

qt5_wrap_cpp(SOURCES ${MOC_HEADERS})

add_library(tnzqt SHARED ${MOC_HEADERS} ${SOURCES})

target_compile_definitions(tnzqt PRIVATE TNZQT_EXPORTS)

if(BUILD_ENV_APPLE)
    set_target_properties(tnzqt PROPERTIES
        INSTALL_NAME_DIR "@executable_path"
        BUILD_WITH_INSTALL_NAME_DIR ON
    )
endif()

target_link_libraries(tnzqt
    toonzlib
    tnzbase
    tnzcore
    # Widgets: QAction (stage2_qt.cpp); Multimedia: the sound device and the
    # scrub player
    Qt5::Core Qt5::Gui Qt5::Widgets Qt5::Multimedia
)
if(BUILD_TARGET_APPLE)
    target_link_libraries(tnzqt "-framework Foundation")
endif()
