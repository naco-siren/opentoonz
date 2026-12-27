set(HEADERS
    trop/loop_macros.h
    trop/optimize_for_lp64.h
    trop/quickputP.h
    tiio/compatibility/tfile_io.h
    tiio/bmp/filebmp.h
    include/tconst.h
    include/transparencycheck.h
    include/trastercm.h
    ${NEXTTOONZ_ROOT}/core/tnzbase/include/trasterfx.h
    include/ttile.h
    psdlib/psd.h
    psdlib/psdutils.h
    trop/runsmap.h
    tvectorimage/tvectorimageP.h
    tvectorimage/tsegmentadjuster.h
    tvectorimage/tl2lautocloser.h
    tvrender/tellipticbrushP.h
    include/tatomicvar.h
    include/tcommon.h
    include/tconvert.h
    include/ttranslatabletext.h
    include/tundo.h
    include/tlistenerlist.h
    include/tmessage.h
    include/tdata.h
    include/tdebugmessage.h
    include/texception.h
    ${NEXTTOONZ_ROOT}/core/tnzbase/include/texpression.h
    include/tmathutil.h
    include/tnztypes.h
    include/tparallel.h
    include/tproperty.h
    include/trandom.h
    include/tsmartpointer.h
    include/tstopwatch.h
    include/tthreadmessage.h
    include/tgcddispatcher.h
    include/toffscreensurface.h
    include/tzcompress.h
    include/tsha256.h
    include/tutil.h
    include/tcolorfunctions.h
    include/tcolorvalue.h
    ${NEXTTOONZ_ROOT}/core/tnzbase/include/tcolumnset.h
    include/tpixel.h
    include/tpixelcm.h
    include/tpixelgr.h
    include/tpixelutils.h
    include/tspectrum.h
    include/tcurves.h
    include/tcurveutil.h
    include/tgeometry.h
    include/trectunion.h
    include/traster.h
    include/timage.h
    include/tlevel.h
    include/tcontenthistory.h
    include/tfilepath.h
    include/tfilepath_io.h
    include/tfiletype.h
    include/timagecache.h
    include/tlogger.h
    include/tpluginmanager.h
    include/tsystem.h
    include/drawutil.h
    include/tregion.h
    include/tstroke.h
    include/tstrokeoutline.h
    include/tsweepboundary.h
    include/tvectorimage.h
    include/tsop.h
    include/tsound.h
    include/tsound_io.h
    include/tsound_t.h
    include/tsoundsample.h
    include/timage_io.h
    include/timageinfo.h
    include/tlevel_io.h
    include/tcachedlevel.h
    include/tcodec.h
    include/trasterimage.h
    include/tcolorstyles.h
    include/tinbetween.h
    include/tpalette.h
    include/tpaletteutil.h
    include/tregionprop.h
    include/tsimplecolorstyles.h
    include/tstrokedeformations.h
    include/tstrokeprop.h
    include/tstrokeutil.h
    include/tvectorcanvas.h
    include/tvectorrasterizer.h
    include/ttextoutlines.h
    include/ttextservice.h
    include/tcanvasutil.h
    include/tglentries.h
    include/tvectorbrushstyle.h
    include/tvectorrenderdata.h
    include/trop.h
    include/trop_borders.h
    include/tropcm.h
    include/tpersist.h
    include/tpersistset.h
    include/tstream.h
    include/tstreamexception.h
    include/tiio.h
    include/tiio_bmp.h
    include/tiio_jpg.h
    include/tiio_jpg_util.h
    include/tiio_jpg_exif.h
    include/tiio_std.h
    include/ttoonzimage.h
    include/tenv.h
    include/tkeyvaluestore.h
    include/tmeshimage.h
    include/tversion.h
    include/tstringid.h
    include/tvariant.h
    include/tmetaimage.h
)

set(SOURCES
    tcore/tdata.cpp
    tcore/tdebugmessage.cpp
    tcore/texception.cpp
    tcore/threadmessage.cpp
    tcore/gcddispatcher.cpp
    tcore/toffscreensurface.cpp
    tcore/tzcompress.cpp
    tcore/tsha256.cpp
    tcore/tmessage.cpp
    tsound/tsound_output.cpp
    tcore/tmathutil.cpp
    tproperty.cpp
    tcore/trandom.cpp
    tcore/tsmartpointer.cpp
    tcore/tstopwatch.cpp
    tcore/tstring.cpp
    tcore/ttranslatabletext.cpp
    tcore/tparallel.cpp
    tcore/tthread.cpp
    tcore/tundo.cpp
    tcolor/tcolorfunctions.cpp
    tcolor/tcolorvalue.cpp
    tcolor/tpixel.cpp
    tcolor/tpixelutils.cpp
    tcolor/tspectrum.cpp
    tgeometry/tcurves.cpp
    tgeometry/tcurveutil.cpp
    tgeometry/tgeometry.cpp
    tgeometry/trectunion.cpp
    traster/traster.cpp
    timage/timage.cpp
    timage/tlevel.cpp
    tsystem/cpuextensions.cpp
    tsystem/tbigmemorymanager.cpp
    tcontenthistory.cpp
    tsystem/tfilepath.cpp
    tsystem/tfilepath_io.cpp
    tsystem/tfiletype.cpp
    tcache/timagecache.cpp
    tsystem/tlogger.cpp
    tsystem/tpluginmanager.cpp
    tsystem/tsystem.cpp
    tvectorimage/cornerdetector.cpp
    tvectorimage/drawutil.cpp
    tvectorimage/tcomputeregions.cpp
    tvectorimage/tregion.cpp
    tvectorimage/tstroke.cpp
    tvectorimage/tstrokeoutline.cpp
    tvectorimage/tsegmentadjuster.cpp
    tvectorimage/tsweepboundary.cpp
    tvectorimage/tvectorimage.cpp
    tsound/tsop.cpp
    tsound/tsound.cpp
    tsound/tsound_io.cpp
    timage_io/timage_io.cpp
    timage_io/tlevel_io.cpp
    trasterimage/tcodec.cpp
    trasterimage/trasterimage.cpp
    tvrender/tcolorstyles.cpp
    tvrender/tellipticbrush.cpp
    tvrender/tvectorcanvas.cpp
    tvrender/tinbetween.cpp
    tvrender/tglentries.cpp
    tvrender/tvectorrasterizer.cpp
    tvrender/tpalette.cpp
    tvrender/tpaletteutil.cpp
    tvrender/tregionprop.cpp
    tvrender/tsimplecolorstyles.cpp
    tvrender/tstrokedeformations.cpp
    tvrender/tstrokeprop.cpp
    tvrender/tstrokeutil.cpp
    tvrender/tvectorbrush.cpp
    tvrender/tvectorbrushstyle.cpp
    psdlib/psd.cpp
    psdlib/psdutils.cpp
    trop/bbox.cpp
    trop/brush.cpp
    trop/quickput.cpp
    trop/runsmap.cpp
    trop/tantialias.cpp
    trop/tblur.cpp
    trop/tcheckboard.cpp
    trop/tconvert.cpp
    trop/tconvolve.cpp
    trop/tdespeckle.cpp
    trop/tdistancetransform.cpp
    trop/terodilate.cpp
    trop/tinvert.cpp
    trop/toperators.cpp
    trop/tover.cpp
    trop/traylit.cpp
    trop/tresample.cpp
    trop/trgbmscale.cpp
    trop/trop.cpp
    trop/tropcm.cpp
    trop/trop_borders.cpp
    tstream/tstream.cpp
    tstream/tstreamexception.cpp
    tstream/tpersistset.cpp
    tiio/tiio.cpp
    tiio/tiio_bmp.cpp
    tiio/tiio_jpg.cpp
    tiio/tiio_jpg_util.cpp
    tiio/tiio_jpg_exif.cpp
    tiio/tiio_std.cpp
    tiio/compatibility/tfile_io.c
    tiio/bmp/filebmp.c
    trop/tfracmove.cpp
    ttoonzimage/ttonzimage.cpp
    tsystem/uncpath.cpp
    tvectorimage/tl2lautocloser.cpp
    tvectorimage/outlineApproximation.cpp
    tsystem/tsystempd.cpp
    tapptools/tenv.cpp
    tapptools/tkeyvaluestore.cpp
    tmeshimage/tmeshimage.cpp
    tvrender/ttextoutlines.cpp
    tvrender/ttextservice.cpp
    tmetaimage/tmetaimage.cpp
    tstringid.cpp
    tvariant.cpp
)

if(BUILD_TARGET_WIN)
    set(SOURCES ${SOURCES}
        tsound/tsound_nt.cpp
        # on Qt still (step 20c of doc/nexttoonz_core_noqt.md)
        tsystem/tsystem_win_qt.cpp
        timage_io/tlevel_io_win_qt.cpp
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
    set_source_files_properties(tvrender/tvectorrasterizer.cpp
        PROPERTIES COMPILE_DEFINITIONS NEXTTOONZ_WITH_SKIA)
endif()
