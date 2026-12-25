set(HEADERS
    ../common/trop/loop_macros.h
    ../common/trop/optimize_for_lp64.h
    ../common/trop/quickputP.h
    ../common/tiio/compatibility/tfile_io.h
    ../common/tiio/bmp/filebmp.h
    ../include/tconst.h
    ../include/transparencycheck.h
    ../include/trastercm.h
    ../include/trasterfx.h
    ../include/ttile.h
    ../common/psdlib/psd.h
    ../common/psdlib/psdutils.h
    ../common/trop/runsmap.h
    ../common/tvectorimage/tvectorimageP.h
    ../common/tvectorimage/tsegmentadjuster.h
    ../common/tvectorimage/tl2lautocloser.h
    ../common/tvrender/tellipticbrushP.h
    ../include/tatomicvar.h
    ../include/tcommon.h
    ../include/tconvert.h
    ../include/ttranslatabletext.h
    ../include/tundo.h
    ../include/tlistenerlist.h
    ../include/tmessage.h
    ../include/tdata.h
    ../include/tdebugmessage.h
    ../include/texception.h
    ../include/texpression.h
    ../include/tmathutil.h
    ../include/tnztypes.h
    ../include/tproperty.h
    ../include/trandom.h
    ../include/tsmartpointer.h
    ../include/tstopwatch.h
    ../include/tthreadmessage.h
    ../include/tgcddispatcher.h
    ../include/toffscreensurface.h
    ../include/tzcompress.h
    ../include/tsha256.h
    ../include/tutil.h
    ../include/tcolorfunctions.h
    ../include/tcolorvalue.h
    ../include/tcolumnset.h
    ../include/tpixel.h
    ../include/tpixelcm.h
    ../include/tpixelgr.h
    ../include/tpixelutils.h
    ../include/tspectrum.h
    ../include/tcurves.h
    ../include/tcurveutil.h
    ../include/tgeometry.h
    ../include/trectunion.h
    ../include/traster.h
    ../include/timage.h
    ../include/tlevel.h
    ../include/tcontenthistory.h
    ../include/tfilepath.h
    ../include/tfilepath_io.h
    ../include/tfiletype.h
    ../include/timagecache.h
    ../include/tlogger.h
    ../include/tpluginmanager.h
    ../include/tsystem.h
    ../include/drawutil.h
    ../include/tregion.h
    ../include/tstroke.h
    ../include/tstrokeoutline.h
    ../include/tsweepboundary.h
    ../include/tvectorimage.h
    ../include/tsop.h
    ../include/tsound.h
    ../include/tsound_io.h
    ../include/tsound_t.h
    ../include/tsoundsample.h
    ../include/timage_io.h
    ../include/timageinfo.h
    ../include/tlevel_io.h
    ../include/tcachedlevel.h
    ../include/tcodec.h
    ../include/trasterimage.h
    ../include/tcolorstyles.h
    ../include/tinbetween.h
    ../include/tpalette.h
    ../include/tpaletteutil.h
    ../include/tregionprop.h
    ../include/tsimplecolorstyles.h
    ../include/tstrokedeformations.h
    ../include/tstrokeprop.h
    ../include/tstrokeutil.h
    ../include/tvectorcanvas.h
    ../include/tvectorrasterizer.h
    ../include/ttextservice.h
    ../include/tcanvasutil.h
    ../include/tglentries.h
    ../include/tvectorbrushstyle.h
    ../include/tvectorrenderdata.h
    ../include/trop.h
    ../include/trop_borders.h
    ../include/tropcm.h
    ../include/tpersist.h
    ../include/tpersistset.h
    ../include/tstream.h
    ../include/tstreamexception.h
    ../include/tiio.h
    ../include/tiio_bmp.h
    ../include/tiio_jpg.h
    ../include/tiio_jpg_util.h
    ../include/tiio_jpg_exif.h
    ../include/tiio_std.h
    ../include/ttoonzimage.h
    ../include/tenv.h
    ../include/tkeyvaluestore.h
    ../include/tmeshimage.h
    ../include/tversion.h
    ../include/tstringid.h
    ../include/tvariant.h
    ../include/tmetaimage.h
)

set(SOURCES
    ../common/tcore/tdata.cpp
    ../common/tcore/tdebugmessage.cpp
    ../common/tcore/texception.cpp
    ../common/tcore/threadmessage.cpp
    ../common/tcore/gcddispatcher.cpp
    ../common/tcore/toffscreensurface.cpp
    ../common/tcore/tzcompress.cpp
    ../common/tcore/tsha256.cpp
    ../common/tcore/tmessage.cpp
    ../common/tsound/tsound_output.cpp
    ../common/tcore/tmathutil.cpp
    ../common/tproperty.cpp
    ../common/tcore/trandom.cpp
    ../common/tcore/tsmartpointer.cpp
    ../common/tcore/tstopwatch.cpp
    ../common/tcore/tstring.cpp
    ../common/tcore/ttranslatabletext.cpp
    ../common/tcore/tthread.cpp
    ../common/tcore/tundo.cpp
    ../common/tcolor/tcolorfunctions.cpp
    ../common/tcolor/tcolorvalue.cpp
    ../common/tcolor/tpixel.cpp
    ../common/tcolor/tpixelutils.cpp
    ../common/tcolor/tspectrum.cpp
    ../common/tgeometry/tcurves.cpp
    ../common/tgeometry/tcurveutil.cpp
    ../common/tgeometry/tgeometry.cpp
    ../common/tgeometry/trectunion.cpp
    ../common/traster/traster.cpp
    ../common/timage/timage.cpp
    ../common/timage/tlevel.cpp
    ../common/tsystem/cpuextensions.cpp
    ../common/tsystem/tbigmemorymanager.cpp
    ../common/tcontenthistory.cpp
    ../common/tsystem/tfilepath.cpp
    ../common/tsystem/tfilepath_io.cpp
    ../common/tsystem/tfiletype.cpp
    ../common/tcache/timagecache.cpp
    ../common/tsystem/tlogger.cpp
    ../common/tsystem/tpluginmanager.cpp
    ../common/tsystem/tsystem.cpp
    ../common/tvectorimage/cornerdetector.cpp
    ../common/tvectorimage/drawutil.cpp
    ../common/tvectorimage/tcomputeregions.cpp
    ../common/tvectorimage/tregion.cpp
    ../common/tvectorimage/tstroke.cpp
    ../common/tvectorimage/tstrokeoutline.cpp
    ../common/tvectorimage/tsegmentadjuster.cpp
    ../common/tvectorimage/tsweepboundary.cpp
    ../common/tvectorimage/tvectorimage.cpp
    ../common/tsound/tsop.cpp
    ../common/tsound/tsound.cpp
    ../common/tsound/tsound_io.cpp
    ../common/timage_io/timage_io.cpp
    ../common/timage_io/tlevel_io.cpp
    ../common/trasterimage/tcodec.cpp
    ../common/trasterimage/trasterimage.cpp
    ../common/tvrender/tcolorstyles.cpp
    ../common/tvrender/tellipticbrush.cpp
    ../common/tvrender/tvectorcanvas.cpp
    ../common/tvrender/tinbetween.cpp
    ../common/tvrender/tglentries.cpp
    ../common/tvrender/tvectorrasterizer.cpp
    ../common/tvrender/tpalette.cpp
    ../common/tvrender/tpaletteutil.cpp
    ../common/tvrender/tregionprop.cpp
    ../common/tvrender/tsimplecolorstyles.cpp
    ../common/tvrender/tstrokedeformations.cpp
    ../common/tvrender/tstrokeprop.cpp
    ../common/tvrender/tstrokeutil.cpp
    ../common/tvrender/tvectorbrush.cpp
    ../common/tvrender/tvectorbrushstyle.cpp
    ../common/psdlib/psd.cpp
    ../common/psdlib/psdutils.cpp
    ../common/trop/bbox.cpp
    ../common/trop/brush.cpp
    ../common/trop/quickput.cpp
    ../common/trop/runsmap.cpp
    ../common/trop/tantialias.cpp
    ../common/trop/tblur.cpp
    ../common/trop/tcheckboard.cpp
    ../common/trop/tconvert.cpp
    ../common/trop/tconvolve.cpp
    ../common/trop/tdespeckle.cpp
    ../common/trop/tdistancetransform.cpp
    ../common/trop/terodilate.cpp
    ../common/trop/tinvert.cpp
    ../common/trop/toperators.cpp
    ../common/trop/tover.cpp
    ../common/trop/traylit.cpp
    ../common/trop/tresample.cpp
    ../common/trop/trgbmscale.cpp
    ../common/trop/trop.cpp
    ../common/trop/tropcm.cpp
    ../common/trop/trop_borders.cpp
    ../common/tstream/tstream.cpp
    ../common/tstream/tstreamexception.cpp
    ../common/tstream/tpersistset.cpp
    ../common/tiio/tiio.cpp
    ../common/tiio/tiio_bmp.cpp
    ../common/tiio/tiio_jpg.cpp
    ../common/tiio/tiio_jpg_util.cpp
    ../common/tiio/tiio_jpg_exif.cpp
    ../common/tiio/tiio_std.cpp
    ../common/tiio/compatibility/tfile_io.c
    ../common/tiio/bmp/filebmp.c
    ../common/trop/tfracmove.cpp
    ../common/ttoonzimage/ttonzimage.cpp
    ../common/tsystem/uncpath.cpp
    ../common/tvectorimage/tl2lautocloser.cpp
    ../common/tvectorimage/outlineApproximation.cpp
    ../common/tsystem/tsystempd.cpp
    ../common/tapptools/tenv.cpp
    ../common/tapptools/tkeyvaluestore.cpp
    ../common/tmeshimage/tmeshimage.cpp
    ../common/tvrender/ttextservice.cpp
    ../common/tmetaimage/tmetaimage.cpp
    ../common/tstringid.cpp
    ../common/tvariant.cpp
)

if(BUILD_TARGET_WIN)
    set(SOURCES ${SOURCES}
        ../common/tsound/tsound_nt.cpp
        # on Qt still (step 20c of doc/nexttoonz_core_noqt.md)
        ../common/tsystem/tsystem_win_qt.cpp
        ../common/timage_io/tlevel_io_win_qt.cpp
    )
endif()

# The sound output on macOS and Linux (tsound_qt.cpp, Qt Multimedia) is
# toonzqt's since step 13e of doc/nexttoonz_core_noqt.md; Windows keeps
# tsound_nt.cpp (WinMM) above as the built-in one.
#
# One library, with Qt in the build or without (WITH_QT=OFF) since step 20g:
# what has Qt types is tnzqt's. The iPad build reads SOURCES too
# (tests/unit/tnzcore/ios_core.sh), a line a file: no comments inside it.
add_library(tnzcore SHARED ${HEADERS} ${SOURCES})

if(WITH_TRANSLATION)
    add_translation(tnzcore ${HEADERS} ${SOURCES})
    add_compile_translations_command(tnzcore tnzcore)
endif()

if(BUILD_ENV_APPLE)
    set(CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS} -Wl,-install_name,@executable_path/libtnzcore.dylib")
endif()

add_definitions(
    -DTNZCORE_EXPORTS
    -DTCOLOR_EXPORTS
    -DTGEOMETRY_EXPORTS
    -DTRASTER_EXPORTS
    -DTIMAGE_EXPORTS
    -DTSYSTEM_EXPORTS
    -DTVECTORIMAGE_EXPORTS
    -DTSOUND_EXPORTS
    -DTIMAGE_IO_EXPORTS
    -DTRASTERIMAGE_EXPORTS
    -DTMETAIMAGE_EXPORTS
    -DTVRENDER_EXPORTS
    -DTFLASH_EXPORTS
    -DTROP_EXPORTS
    -DTSTREAM_EXPORTS
    -DTSTRINGID_EXPORTS
    -DTVARIANT_EXPORTS
)

if(BUILD_TARGET_WIN)
    add_definitions(
        -DUNICODE
        -D_UNICODE
    )
endif()

message("subdir: tnzcore")
#message("Sources:" ${SOURCES})

include_directories(
    SYSTEM
    ../common/flash
    ${SDKROOT}/Lz4/Lz4_131/lib/
)


if(BUILD_ENV_MSVC)
    set(EXTRA_LIBS
        netapi32.lib
        mpr.lib
        winmm.lib
        dbghelp.lib
    )
elseif(BUILD_ENV_APPLE)
    # CoreFoundation: the order of frame letters (tfilepath.cpp);
    # CoreServices: the trash (tsystempd.cpp); iconv: Shift-JIS
    # (tstring.cpp, step 17e; glibc has it)
    set(EXTRA_LIBS
        "-framework CoreFoundation"
        "-framework CoreServices"
        iconv
    )
elseif(BUILD_ENV_UNIXLIKE)
    set(EXTRA_LIBS)
    if(BUILD_TARGET_WIN)
        set(EXTRA_LIBS
            ${EXTRA_LIBS}
            -lnetapi32
            -lmpr
            -lwinmm
            -lpsapi
            -ldbghelp
        )
    endif()
endif()

# LZO, in the process since step 13a of doc/nexttoonz_core_noqt.md (the tlv
# and tzl frames, tcodec.cpp; the lzocompress and lzodecompress helpers are
# gone). The headers are the library's own: on macOS and Linux both come
# from the system (WITH_SYSTEM_LZO), with MSVC both are the 2.03 of
# thirdparty, prebuilt.
if(BUILD_ENV_MSVC)
    set(_lzo_include ${SDKROOT}/lzo/2.03/include)
    if(PLATFORM EQUAL 64)
        set(_lzo_library ${SDKROOT}/lzo/2.03/LZO_lib/lzo2_64.lib)
    else()
        set(_lzo_library ${SDKROOT}/lzo/2.03/LZO_lib/lzo2.lib)
    endif()
else()
    # LZO_INCLUDE_DIR is the lzo/ folder; the sources include "lzo/..."
    get_filename_component(_lzo_include ${LZO_INCLUDE_DIR}/.. ABSOLUTE)
    set(_lzo_library ${LZO_LIBRARY})
endif()
target_include_directories(tnzcore SYSTEM PRIVATE ${_lzo_include})
target_link_libraries(tnzcore ${_lzo_library})

# No OpenGL since step 8c (doc/nexttoonz_core_noqt.md): it is in
# tnzglview, which links tnzcore.
target_link_libraries(tnzcore
    ${Z_LIB} ${JPEG_LIB} ${LZ4_LIB}
    ${EXTRA_LIBS}
)

# No Qt since step 20e (the Qt side is in tnzqt), but on Windows: its file
# system and host name (tsystem_win_qt.cpp) and the renumbering of frame files
# (tlevel_io_win_qt.cpp), until Windows comes back (known issue 103).
if(BUILD_TARGET_WIN)
    target_link_libraries(tnzcore Qt5::Core Qt5::Gui Qt5::Network)
endif()

# The canvas interface the vector renderer draws through (the OpenGL canvas
# went with the old drawing code to tnzglview).
target_link_libraries(tnzcore tnzcanvas)

# With Skia, vector images can also be rasterised without OpenGL
# (tvectorrasterizer.h). Only that one file knows.
if(WITH_SKIA)
    target_link_libraries(tnzcore tnzskia)
    set_source_files_properties(../common/tvrender/tvectorrasterizer.cpp
        PROPERTIES COMPILE_DEFINITIONS NEXTTOONZ_WITH_SKIA)
endif()
