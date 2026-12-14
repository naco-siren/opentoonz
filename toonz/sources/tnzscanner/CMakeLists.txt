# tnzscanner: the scanners (TWAIN, WIA on Windows, Epson over USB), out of
# tnzbase at step 20f of doc/nexttoonz_core_noqt.md (decision Q20-D (a)).
# Desktop only, with Qt; the application's scan popup is all that uses it.
# The scan parameters and the paper formats, which the scene's settings keep,
# stay in tnzbase (tscannerparameters.cpp): include/tscanner.h has both.

set(HEADERS
    ../common/twain/ttwain.h
    ../common/twain/ttwain_capability.h
    ../common/twain/ttwain_conversion.h
    ../common/twain/ttwain_error.h
    ../common/twain/ttwain_global_def.h
    ../common/twain/ttwain_state.h
    ../common/twain/ttwain_statePD.h
    ../common/twain/ttwain_util.h
    ../common/twain/ttwain_utilP.h
    ../common/twain/ttwain_utilPD.h
    ../common/twain/ttwain_win.h
    ../common/twain/ttwain_winPD.h
    ../common/twain/ttwainP.h
    ../common/twain/twain.h
    ../include/tscanner.h
    tscannerutil.h
    tscannerepson.h
    tscannertwain.h
    TScannerIO/TScannerIO.h
    TScannerIO/TUSBScannerIO.h
)

set(SOURCES
    tscannerutil.cpp
    tscannerepson.cpp
)

if(BUILD_TARGET_WIN)
    list(APPEND HEADERS tscannerwia.h)
    list(APPEND SOURCES TScannerIO/TUSBScannerIO_W.cpp tscannerwia.cpp)
else()
    list(APPEND SOURCES TScannerIO/TUSBScannerIO_M.cpp)
endif()

set(OBJCSOURCES
    ../common/twain/ttwain_capability.c
    ../common/twain/ttwain_conversion.c
    ../common/twain/ttwain_error.c
    ../common/twain/ttwain_state.c
    ../common/twain/ttwain_util.c
    ../common/twain/ttwain_win.c
    tscanner.cpp
    tscannertwain.cpp
)

if(BUILD_TARGET_WIN)
    list(APPEND OBJCSOURCES
        ../common/twain/ttwain_stateW.c
        ../common/twain/ttwain_utilW.c
        ../common/twain/ttwain_winW.c
    )
elseif(BUILD_TARGET_APPLE)
    list(APPEND OBJCSOURCES
        ../common/twain/ttwain_stateM.c
        ../common/twain/ttwain_utilM.c
        ../common/twain/ttwain_winM.c
    )
elseif(BUILD_TARGET_UNIX)
    list(APPEND OBJCSOURCES
        ../common/twain/ttwain_stateX.c
        ../common/twain/ttwain_utilX.c
        ../common/twain/ttwain_winX.c
    )
endif()

if(BUILD_ENV_APPLE)
    set_source_files_properties(${OBJCSOURCES} PROPERTIES COMPILE_FLAGS "-x objective-c++")
endif()

add_library(tnzscanner SHARED ${HEADERS} ${SOURCES} ${OBJCSOURCES})

target_compile_definitions(tnzscanner PRIVATE TNZSCANNER_EXPORTS)
target_include_directories(tnzscanner SYSTEM PRIVATE
    ${SDKROOT}/libusb/libusb-1.0.9/include)

if(BUILD_ENV_APPLE)
    set_target_properties(tnzscanner PROPERTIES
        INSTALL_NAME_DIR "@executable_path"
        BUILD_WITH_INSTALL_NAME_DIR ON
    )
endif()

target_link_libraries(tnzscanner tnzbase tnzcore Qt5::Core Qt5::Gui)

if(BUILD_ENV_MSVC)
    target_link_libraries(tnzscanner wiaguid ole32 oleaut32)
elseif(BUILD_ENV_APPLE)
    find_library(TWAIN_LIB TWAIN)
    find_library(IOKIT_LIB IOKit)
    find_library(COCOA_LIB Cocoa)
    target_link_libraries(tnzscanner
        ${USB_LIB} ${TWAIN_LIB} ${IOKIT_LIB} ${COCOA_LIB})
endif()
