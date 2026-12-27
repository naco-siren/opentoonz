# libmypaint compiled into the program, for the iPad, which has no library of
# the system's to link: the brush engine alone, of the version and archive
# that tools/mypaint/libmypaint_src.sh fetches and checks. Its tiled canvas
# is left out (the tools paint on our rasters, toonz/mypainthelpers.hpp), and
# so are glib, gettext and json-c: config.h and json.h here stand in for
# them, and our own reader reads the brush files (toonz/mypaintbrushfile.h),
# both under NEXTTOONZ_EMBEDDED_LIBMYPAINT.
#
# The iPad's build reads the list below (tests/unit/tnzcore/ios_core.sh).
# Here it is for -DNEXTTOONZ_EMBEDDED_LIBMYPAINT=ON (off by default): a
# desktop build with it instead of the system's, to compare the two.

set(SOURCES
    helpers.c
    mypaint-brush.c
    mypaint-brush-settings.c
    mypaint-mapping.c
    mypaint-rectangle.c
    mypaint-surface.c
    rng-double.c
)

execute_process(
    COMMAND ${NEXTTOONZ_ROOT}/tools/mypaint/libmypaint_src.sh
    OUTPUT_VARIABLE LIBMYPAINT_SRC
    OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE NOT_THERE)
if(NOT_THERE)
    message(FATAL_ERROR "NEXTTOONZ_EMBEDDED_LIBMYPAINT needs libmypaint's sources; see above")
endif()

list(TRANSFORM SOURCES PREPEND ${LIBMYPAINT_SRC}/)
add_library(nexttoonz_mypaint STATIC ${SOURCES})
set_target_properties(nexttoonz_mypaint PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(nexttoonz_mypaint
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}
    SYSTEM PUBLIC ${LIBMYPAINT_SRC})
# (its assertions stop the program at a bad mapping; mypaint.h looks first.
# The same arithmetic on every processor: no fused multiply-add.)
target_compile_options(nexttoonz_mypaint PRIVATE -w -DNDEBUG -ffp-contract=off)
