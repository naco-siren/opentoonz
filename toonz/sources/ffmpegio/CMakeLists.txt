# ffmpegio: the movie and audio formats read and written through ffmpeg, a
# separate program, and ThirdParty, which finds and runs it; since step 13f
# also the runner of the external program fx (externalprogram.cpp) (step 13d of
# doc/nexttoonz_core_noqt.md, decisions Q13-B and Q13d-A to D). Desktop
# only: the core starts no processes (D10). The sources stay where they
# were (image/ffmpeg/, sound/ffmpeg/, toonzlib/thirdparty.cpp), as in steps
# 8c and 12c; the headers too. The hosts register the formats with
# initFfmpegIo() (include/ffmpegio.h): the application, tcomposer, tconverter
# and tcleanup. Since step 14d also the sprite sheet writer (QImage,
# QPainter; decision Q14-B), registered by initSpriteSheetIo(): the library
# has become the desktop's own image and sound formats, whatever its name
# says (to be renamed around step 20).

set(HEADERS
    ../include/ffmpegio.h
    ../include/thirdparty.h
    ../image/ffmpeg/tiio_gif.h
    ../image/ffmpeg/tiio_webm.h
    ../image/ffmpeg/tiio_apng.h
    ../image/ffmpeg/tiio_mp4.h
    ../image/ffmpeg/tiio_ffmpeg.h
    ../image/ffmpeg/tiio_ff_mov.h
    ../sound/ffmpeg/tsio_ffmpeg.h
    ../image/sprite/tiio_sprite.h
)
set(SOURCES
    ffmpegio.cpp
    externalprogram.cpp
    ../image/ffmpeg/tiio_gif.cpp
    ../image/ffmpeg/tiio_webm.cpp
    ../image/ffmpeg/tiio_apng.cpp
    ../image/ffmpeg/tiio_mp4.cpp
    ../image/ffmpeg/tiio_ffmpeg.cpp
    ../image/ffmpeg/tiio_ff_mov.cpp
    ../sound/ffmpeg/tsio_ffmpeg.cpp
    ../toonzlib/thirdparty.cpp
    ../image/sprite/tiio_sprite.cpp
)

add_library(ffmpegio SHARED ${HEADERS} ${SOURCES})
target_compile_definitions(ffmpegio PRIVATE FFMPEGIO_EXPORTS)

if(BUILD_ENV_APPLE)
    set_target_properties(ffmpegio PROPERTIES
        INSTALL_NAME_DIR "@executable_path"
        BUILD_WITH_INSTALL_NAME_DIR ON
    )
endif()

target_link_libraries(ffmpegio
    PRIVATE
        tnzqt
        toonzlib
        image
        sound
        tnzbase
        tnzcore
        Qt5::Core
        Qt5::Gui
)
