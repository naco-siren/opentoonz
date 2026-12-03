set(HEADERS
    wav/tsio_wav.h
    aiff/tsio_aiff.h
    raw/tsio_raw.h
    ../include/tnzsound.h
)

set(SOURCES
    tsio.cpp
    tsioutils.cpp
    wav/tsio_wav.cpp
    aiff/tsio_aiff.cpp
    raw/tsio_raw.cpp
)

add_library(sound SHARED ${HEADERS} ${SOURCES})
add_definitions(
    -DSOUND_EXPORTS
)

if(BUILD_ENV_APPLE)
    set(CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS} -Wl,-install_name,@executable_path/libsound.dylib")
    add_dependencies(sound tnzcore tnzbase)
endif()

message("subdir: sound")
message("type:" ${CMAKE_SHARED_LIBRARY_SUFFIX})
message("Bin: " ${CMAKE_CURRENT_BINARY_DIR})

# Not toonzlib since step 13d of doc/nexttoonz_core_noqt.md: the reader
# through ffmpeg (ffmpeg/), its only user, is built by ffmpegio. No Qt in its
# sources since then: in the build without Qt too since step 13e.
if(WITH_QT)
    _find_toonz_library(EXTRA_LIBS "tnzcore;tnzbase")
    message("ToonzCore: " ${EXTRA_LIBS})
    target_link_libraries(sound Qt5::Core ${EXTRA_LIBS})
else()
    target_link_libraries(sound tnzcore tnzbase)
endif()
