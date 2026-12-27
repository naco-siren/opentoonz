/* libmypaint's configuration when it is compiled into the program
 * (CMakeLists.txt here), instead of the one its configure script writes:
 * no glib, no gettext, no OpenMP. The archive's own config.h, which has all
 * of them, is not unpacked (tools/mypaint/libmypaint_src.sh). */
#define MYPAINT_CONFIG_USE_GLIB 0
#define GETTEXT_PACKAGE "libmypaint"
