cmake_minimum_required(VERSION 3.10)

set(CMAKE_BUILD_TYPE_INIT Release)

# Set C++17 globally 
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
message(STATUS "C++ standard: ${CMAKE_CXX_STANDARD}")

include(${CMAKE_CURRENT_LIST_DIR}/../cmake/NextToonzMacOS.cmake)
project(NextToonz LANGUAGES C CXX)

# The repository root: what is outside toonz/sources is found from it, not
# from where this file or the build directory is (doc/nexttoonz_layout.md,
# step 4a). A CMakeLists.txt above this one may set it.
if(NOT DEFINED NEXTTOONZ_ROOT)
    get_filename_component(NEXTTOONZ_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
endif()
# This directory, whether it is the top of the build or not (step 6).
set(NEXTTOONZ_SOURCES ${CMAKE_CURRENT_LIST_DIR})
# What this machine's local/cache has, for what the configure did not give
# (step 5).
include(${NEXTTOONZ_ROOT}/toonz/cmake/NextToonzLocal.cmake)

#-----------------------------------------------------------------------------
# Platform Specific Defaults

# list of var-names
set(_init_vars)

#-----------------------------------------------------------------------------
# Select build target
set(BUILD_TARGET_WIN       OFF)
set(BUILD_TARGET_APPLE     OFF)
set(BUILD_TARGET_UNIX      OFF)
if(WIN32)
    set(BUILD_TARGET_WIN    ON)
    message(STATUS "Target system is WIN")
elseif(APPLE)
    set(BUILD_TARGET_APPLE  ON)
    message(STATUS "Target system is APPLE")
elseif(UNIX)
    set(BUILD_TARGET_UNIX   ON)
    message(STATUS "Target system is UNIX")
else()
    set(BUILD_TARGET_UNIX   ON)
    message(WARNING "Target system unknown, set UNIX by default")
    message(STATUS "Target system is UNIX (actually unknown)")
endif()

# What the oldest macOS we run on (NextToonzMacOS.cmake) does not have yet is
# called behind @available or not at all.
if(APPLE)
    add_compile_options(-Werror=unguarded-availability-new)
endif()

#-----------------------------------------------------------------------------
# Select build environment

set(BUILD_ENV_MSVC     OFF)
set(BUILD_ENV_APPLE    OFF)
set(BUILD_ENV_UNIXLIKE OFF)
if(MSVC)
    set(BUILD_ENV_MSVC ON)
    if(NOT BUILD_TARGET_WIN)
        message(WARNING "Build environment is MSVC, but target system is not WIN")
    endif()
    message(STATUS "Build environment is MSVC")
elseif(CMAKE_HOST_APPLE)
    set(BUILD_ENV_APPLE ON)
    if(NOT BUILD_TARGET_APPLE)
        message(WARNING "Build environment is APPLE, but target system is not APPLE")
    endif()
    message(STATUS "Build environment is APPLE")
elseif(CMAKE_HOST_UNIX OR CMAKE_COMPILER_IS_GNUCC)
    set(BUILD_ENV_UNIXLIKE ON)
    if(NOT BUILD_TARGET_UNIX AND NOT BUILD_TARGET_WIN)
        message(WARNING "Build environment is UNIXLIKE, but target system is not UNIX or WIN")
    endif()
    message(STATUS "Build environment is UNIXLIKE")
else()
    message(ERROR "Unsupported build environment, only MSVC, APPLE and UNIXLIKE are supported")
endif()

# Integers, floats and pixels are read through each other's pointers in many
# places, which the strict aliasing rule forbids: an optimising compiler may
# then read before it writes (known issues 145 and 146). For all that is built
# in this tree, third parties' sources too. MSVC does not use the rule.
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU" AND NOT MSVC)
    add_compile_options(-fno-strict-aliasing)
endif()


# initialize to ON
macro(option_defaults_init)
    foreach(_var ${ARGV})
        set(${_var} ON)
        list(APPEND _init_vars "${_var}")
    endforeach()
    unset(_var)
endmacro()

# remove from namespace
macro(option_defaults_clear)
    foreach(_var ${_init_vars})
        unset(${_var})
    endforeach()
    unset(_var)
    unset(_init_vars)
endmacro()

# values to initialize WITH_****
option_defaults_init(
    _init_SYSTEM_LZO
  )

# customize...
if(BUILD_ENV_MSVC)
    set(_init_SYSTEM_LZO                     OFF)
    set(_init_SYSTEM_SUPERLU                 OFF)
elseif(BUILD_ENV_APPLE)
    # The system's (Homebrew's) LZO, headers and library together: before
    # step 13a the headers came from thirdparty (2.03) and the library from
    # the system (2.10).
    set(_init_SYSTEM_LZO                     ON)
    set(_init_SYSTEM_SUPERLU                 OFF)
elseif(BUILD_ENV_UNIXLIKE)
    set(_init_SYSTEM_LZO                     ON)
    set(_init_SYSTEM_SUPERLU                 ON)
endif()


#-----------------------------------------------------------------------------
# Build Options

option(WITH_SYSTEM_LZO "Use the system LZO library instead of 'thirdparty'" ${_init_SYSTEM_LZO})
option(WITH_SYSTEM_SUPERLU "Use the system SuperLU library instead of 'thirdparty'" ${_init_SYSTEM_SUPERLU})
option(WITH_CANON "Build with Canon DSLR support - Requires Canon SDK" OFF)
option(WITH_TRANSLATION "Generate translation projects as well" ON)
option(WITH_WINTAB "(Windows only) Build with customized Qt with WinTab support. https://github.com/shun-iwasawa/qt5/releases/tag/v5.15.2_wintab" OFF)
option(WITH_TESTS "Build the GoogleTest unit tests and register ctest targets" ON)
option(WITH_SKIA "Build tnzskia, the canvas backend that rasterises with Skia (see core/canvas-skia/CMakeLists.txt for where Skia comes from)" OFF)
option(WITH_QT "Build everything that needs Qt. OFF builds only the core libraries, or the parts of them, that are off Qt already, with their tests (doc/nexttoonz_core_noqt.md)" ON)

# The fxs made with OpenCV (the lazy brush and the bloom): the build without Qt
# stands for the iPad, which has no OpenCV (decisions Q19-D (b), Q20-F).
option(WITH_OPENCV_FXS "Build the fxs made with OpenCV into stdfx" ${WITH_QT})

# Always export compile_commands.json for clangd, clang-tidy and friends.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# avoid using again
option_defaults_clear()

if(NOT WITH_QT)
    # The translations are made with Qt's tools.
    set(WITH_TRANSLATION OFF)
else()
    # Every target of the build with Qt, so that a source can tell the two
    # builds apart without relying on QT_CORE_LIB, which only the targets
    # that link QtCore get (the engine's sources). No header may change a
    # class with it (doc/nexttoonz_core_noqt.md, section 6; tundo.h was the
    # one exception, from step 10h to step 16).
    add_compile_definitions(NEXTTOONZ_WITH_QT)
endif()

# end option(...)

#-----------------------------------------------------------------------------
# Platform Architecture

if(BUILD_ENV_APPLE)
    if(NOT PLATFORM)
        set(PLATFORM 64)
    endif()
else() # Windows and Linux case
    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
        set(PLATFORM 64)
        set(PLATFORM2 _64)
    elseif(CMAKE_SIZEOF_VOID_P EQUAL 4)
        set(PLATFORM 32)
        set(PLATFORM2)
    else()
        message("Warning : CMAKE_SIZEOF_VOID_P = ${CMAKE_SIZEOF_VOID_P}")
        set(PLATFORM 64)
        set(PLATFORM2 _64)
    endif()
endif()
message("PLATFORM:" ${PLATFORM})

#-----------------------------------------------------------------------------
# Third Party & System Libs

include(${NEXTTOONZ_ROOT}/toonz/cmake/util_compiler.cmake)

get_filename_component(SDKROOT ${NEXTTOONZ_ROOT}/thirdparty/ ABSOLUTE)
message(STATUS "SDK Root:" ${SDKROOT})
list(APPEND CMAKE_MODULE_PATH "${NEXTTOONZ_ROOT}/toonz/cmake")
if(BUILD_ENV_APPLE)
    set(THIRDPARTY_LIBS_HINTS "/usr/local/Cellar/" "/opt/include" ${SDKROOT})
elseif(BUILD_ENV_MSVC OR BUILD_ENV_UNIXLIKE)
    set(THIRDPARTY_LIBS_HINTS ${SDKROOT})
endif()

if(BUILD_ENV_MSVC)
    # configure the third party libs (only once) to avoid manual copies
    message(STATUS "configure the third party libs")
    if(NOT EXISTS"${SDKROOT}/libpng-1.6.21")
        file(COPY "${SDKROOT}/libpng-1.6.21/scripts/pnglibconf.h.prebuilt" DESTINATION "${SDKROOT}/libpng-1.6.21")
        file(RENAME "${SDKROOT}/libpng-1.6.21/pnglibconf.h.prebuilt" "${SDKROOT}/libpng-1.6.21/pnglibconf.h")
    endif()
    if(NOT EXISTS "${SDKROOT}/tiff-4.0.3/libtiff/tif_config.h")
        file(COPY_FILE "${SDKROOT}/tiff-4.0.3/libtiff/tif_config.vc.h" "${SDKROOT}/tiff-4.0.3/libtiff/tif_config.h")
    endif()
    if(NOT EXISTS "${SDKROOT}/tiff-4.0.3/libtiff/tiffconf.h")
        file(COPY_FILE "${SDKROOT}/tiff-4.0.3/libtiff/tiffconf.vc.h" "${SDKROOT}/tiff-4.0.3/libtiff/tiffconf.h")
    endif()
endif()

message(STATUS "Thirdparty Library Search path:" ${THIRDPARTY_LIBS_HINTS})

if(BUILD_ENV_MSVC)
    if(NOT DEFINED QT_PATH OR NOT EXISTS ${QT_PATH})
        set(QT_PATH "C:/Qt/5.15.2/msvc2019${PLATFORM2}" CACHE PATH "Qt installation directory")
        if(NOT EXISTS ${QT_PATH})
            message(FATAL_ERROR "QT_PATH not found: ${QT_PATH}. Specify QT_PATH properly.")
        endif()
    endif()
    set(QT_LIB_PATH ${QT_PATH})
    set(CMAKE_PREFIX_PATH "${CMAKE_PREFIX_PATH};${QT_PATH}/lib/cmake/")
    set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} /std:c++17 /wd4251")
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} /std:c++17 /wd4251")
    add_definitions(
        -DVC_EXTRALEAN
        -DNOMINMAX
        -D_USE_MATH_DEFINES
      )
elseif(BUILD_ENV_APPLE)
    # Try to find Qt from Homebrew if not explicitly set
    if(NOT WITH_QT)
        # No Qt to find
    elseif(NOT DEFINED QT_PATH)
        execute_process(
            COMMAND brew --prefix qt@5
            OUTPUT_VARIABLE HOMEBREW_QT_PREFIX
            OUTPUT_STRIP_TRAILING_WHITESPACE
            RESULT_VARIABLE BREW_RESULT
          )
        if(NOT BREW_RESULT EQUAL 0)
            message(FATAL_ERROR "Homebrew 'qt@5' not found. Install with 'brew install qt@5' or set QT_PATH manually.")
        endif()
        set(QT_PATH "${HOMEBREW_QT_PREFIX}/lib" CACHE PATH "Qt installation directory (from Homebrew)")
        message(STATUS "Auto-detected Qt path: ${QT_PATH}")
        set(QT_LIB_PATH "${QT_PATH}")
        list(APPEND CMAKE_PREFIX_PATH "${HOMEBREW_QT_PREFIX}/lib/cmake/Qt5")  # More precise for find_package(Qt5)
        # Conventional usage: if the QT_PATH is explicitly set
    else()
        set(QT_LIB_PATH "${QT_PATH}/")
        list(APPEND CMAKE_PREFIX_PATH "${QT_LIB_PATH}cmake/")
    endif()


    foreach(path ${CMAKE_PREFIX_PATH})
        message(STATUS "CMAKE_PREFIX_PATH: ${path}")
    endforeach()

    add_definitions(
        -DMACOSX
        -Di386
        -D__MACOS__
      )
    if(PLATFORM EQUAL 64)
        set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -m64 -stdlib=libc++ -fno-implicit-templates")
        set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -m64")
    elseif(PLATFORM EQUAL 32)
        set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -m32 -std=c++17 -stdlib=libc++ -fno-implicit-templates -D HAS_QUICKDRAW")
        set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -m32")
        set(CMAKE_LINKER_FLAGS "${CMAKE_LINKER_FLAGS} -m32")
    else()
        message(FATAL_ERROR "Invalid PLATFORM:" ${PLATFORM} ". 'PLATFORM' must be 32 or 64.")
    endif()
elseif(BUILD_ENV_UNIXLIKE)
    # Needed for correct Qt detection (handled by top-level 3.5+)
    # cmake_minimum_required(VERSION 2.8.12)  # Redundant and triggers <3.5 error
    set(PRELOAD_VARIABLE "LD_LIBRARY_PATH")
    if(CMAKE_SYSTEM_NAME MATCHES "Linux")
        add_definitions(-DLINUX)
    elseif(CMAKE_SYSTEM_NAME MATCHES "Haiku")
        add_definitions(-DHAIKU)
        set(PRELOAD_VARIABLE "LIBRARY_PATH")
    elseif(CMAKE_SYSTEM_NAME MATCHES "^.*BSD$|DragonFly")
        set(BUILD_TARGET_BSD ON)
        add_definitions(-D_BSD_SOURCE -DFREEBSD)
        include_directories("/usr/local/include/")
        message(STATUS "Configuring for BSD system")
    elseif(NOT BUILD_TARGET_WIN)
        message(WARNING "Support for generic Unix (Not Apple or Linux) isn't yet working!")
    endif()

    set(CMAKE_CXX_STANDARD 17)

    if(WITH_QT)
        find_package(Qt5Widgets)
    endif()

    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
    if (NOT (CMAKE_CXX_COMPILER_ID STREQUAL "Clang"))
        set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -lstdc++")
    endif()
endif()

if(WITH_QT)
    add_definitions(
        -DQT_GUI_LIB
        -DQT_NETWORK_LIB
        -DQT_CORE_LIB
        -DQT_SHARED
      )
endif()

# Find includes in corresponding build directories
set(CMAKE_INCLUDE_CURRENT_DIR ON)

if(BUILD_ENV_APPLE)
    set(CMAKE_MACOSX_RPATH ON)
    set(CMAKE_SKIP_BUILD_RPATH FALSE)
    set(CMAKE_BUILD_WITH_INSTALL_RPATH FALSE)
    set(CMAKE_INSTALL_RPATH ${QT_LIB_PATH})
    set(CMAKE_INSTALL_RPATH_USE_LINK_PATH TRUE)
    set(CMAKE_FIND_FRAMEWORK LAST)
    list(FIND CMAKE_PLATFORM_IMPLICIT_LINK_DIRECTORIES "${QT_LIB_PATH}" isSystemDir)
    if("${isSystemDir}" STREQUAL "-1")
        set(CMAKE_INSTALL_RPATH "${QT_LIB_PATH}")
    endif()
endif()

# The core libraries' public headers (doc/nexttoonz_layout.md, step 9): each
# core library keeps its own in core/<library>/include, under the names they
# had in include/, so no #include line changed. Only these are visible to
# the core libraries; the headers of the UI libraries, still in include/, are
# added after the core libraries (below), for what comes after them.
set(NEXTTOONZ_CORE_INCLUDE_DIRS
    ${NEXTTOONZ_ROOT}/core/tcg/include
    ${NEXTTOONZ_ROOT}/core/canvas/include
    ${NEXTTOONZ_ROOT}/core/canvas-skia/include
    ${NEXTTOONZ_ROOT}/core/tnzcore/include
    ${NEXTTOONZ_ROOT}/core/tnzbase/include
    ${NEXTTOONZ_ROOT}/core/tnzext/include
    ${NEXTTOONZ_ROOT}/core/image/include
    ${NEXTTOONZ_ROOT}/core/sound/include
    ${NEXTTOONZ_ROOT}/core/colorfx/include
    ${NEXTTOONZ_ROOT}/core/toonzlib/include
    ${NEXTTOONZ_ROOT}/core/stdfx/include
    ${NEXTTOONZ_ROOT}/core/fxplugins/include
    ${NEXTTOONZ_ROOT}/core/engine/include
  )
include_directories(${NEXTTOONZ_CORE_INCLUDE_DIRS})

# Find the QtWidgets library
if(WITH_QT)
    find_package(Qt5 REQUIRED
        Core
        Gui
        Network
        OpenGL
        Svg
        Xml
        Script
        Widgets
        PrintSupport
        LinguistTools
        Multimedia
        MultimediaWidgets
        SerialPort
        UiTools
      )

    if(NOT Qt5Core_FOUND)
        message(FATAL_ERROR "Qt5Core not found check paths")
    endif()
    message(STATUS "Qt5 Modules: ${Qt5Core_VERSION}")

    set(QT_MINIMUM_VERSION 5.5.0)
    if(Qt5Core_VERSION VERSION_LESS QT_MINIMUM_VERSION)
        MESSAGE(FATAL_ERROR "Minimum supported Qt version: ${QT_MINIMUM_VERSION}.
    Installed version: ${Qt5Core_VERSION}")
    endif()
    unset(QT_MINIMUM_VERSION)
endif()

if(BUILD_ENV_MSVC)
    include_directories(
        SYSTEM
        ${SDKROOT}/glut/3.7.6/include
        ${SDKROOT}/zlib-1.2.8
        #${SDKROOT}/LibJPEG/jpeg-9
        ${SDKROOT}/libjpeg-turbo/include
      )
    add_definitions(
        -DGLUT_NO_LIB_PRAGMA
      )
endif()


if(PLATFORM EQUAL 64)
    # (the application's stop motion uses it as well)
    if(WITH_QT OR WITH_OPENCV_FXS)
        if(BUILD_ENV_UNIXLIKE)
            find_package(OpenCV REQUIRED)
        else() # Windows and MacOS case
            find_package(OpenCV 4.1 REQUIRED)
        endif()
    endif()
    #include_directories(
    #    ${SDKROOT}/libjpeg-turbo64/include
    #)
    if(WITH_CANON)
        include_directories(
            ${SDKROOT}/canon/Header
          )
    endif()
endif()

if(WITH_QT)
    # The Qt conveniences of the core headers (doc/nexttoonz_core_noqt.md,
    # section 6): targets on the Qt side that use them link this.
    add_library(nexttoonz_qt_interop INTERFACE)
    target_compile_definitions(nexttoonz_qt_interop INTERFACE NEXTTOONZ_QT_INTEROP)
    target_link_libraries(nexttoonz_qt_interop INTERFACE Qt5::Core)

    get_target_property(QtCore_location Qt5::Core LOCATION)
    get_target_property(QtWidget_location Qt5::Widgets LOCATION)
    message(STATUS "Qt Core Location:" ${QtCore_location})
endif()

macro(_find_toonz_library OUT_LIB_LIST IN_LIB_LIST)
    set(OUTLIST "")
    foreach(arg ${IN_LIB_LIST})
        unset(COREPATH CACHE)
        # Even if you try to find, CMake might not work properly, so we just generate and return the full path
        if(BUILD_ENV_APPLE)
            set(LIBPATH "\$<TARGET_FILE:${arg}>")
        else()
            set(LIBPATH ${arg})
        endif()
        set(OUTLIST ${OUTLIST} ${LIBPATH})
    endforeach()
    set(${OUT_LIB_LIST} ${OUTLIST})
endmacro()

set(TNZSTDFX_Location)
set(TFARM_Location)


if(BUILD_ENV_MSVC)
    set(MSVC_LIB_VERSION 2015)

    set(GLUT_LIB ${SDKROOT}/glut/3.7.6/lib/glut${PLATFORM}.lib)
    set(GL_LIB opengl32.lib)
    set(Z_LIB
    optimized ${SDKROOT}/zlib-1.2.8/lib/zlib-1.2.8_${MSVC_LIB_VERSION}${PLATFORM2}.lib
    debug ${SDKROOT}/zlib-1.2.8/lib/zlib-1.2.8_${MSVC_LIB_VERSION}${PLATFORM2}d.lib
      )
    #set(JPEG_LIB ${SDKROOT}/LibJPEG/jpeg-9/lib/LibJPEG-9_${MSVC_LIB_VERSION}${PLATFORM2}.lib)
    set(JPEG_LIB ${SDKROOT}/libjpeg-turbo/lib/jpeg-static_${MSVC_LIB_VERSION}${PLATFORM2}.lib)
    set(TURBOJPEG_LIB ${SDKROOT}/libjpeg-turbo/lib/turbojpeg-static_${MSVC_LIB_VERSION}${PLATFORM2}.lib)
    set(TIFF_INCLUDE_DIR ${SDKROOT}/tiff-4.0.3/libtiff)
    set(TIFF_LIB
    optimized ${SDKROOT}/tiff-4.0.3/lib/LibTIFF-4.0.3_${MSVC_LIB_VERSION}${PLATFORM2}.lib
    debug  ${SDKROOT}/tiff-4.0.3/lib/LibTIFF-4.0.3_${MSVC_LIB_VERSION}${PLATFORM2}d.lib
      )
    set(PNG_LIB
    optimized ${SDKROOT}/libpng-1.6.21/lib/libpng16_${MSVC_LIB_VERSION}${PLATFORM2}.lib
    debug  ${SDKROOT}/libpng-1.6.21/lib/libpng16_${MSVC_LIB_VERSION}${PLATFORM2}d.lib
      )
    set(GLEW_LIB ${SDKROOT}/glew/glew-1.9.0/lib/glew${PLATFORM}.lib)
    set(LZ4_LIB ${SDKROOT}/Lz4/Lz4_131/lz4_${PLATFORM}.lib)
    set(SUPERLU_LIB ${SDKROOT}/superlu/SuperLU_${MSVC_LIB_VERSION}_${PLATFORM}.lib)
    set(OPENBLAS_LIB ${SDKROOT}/openblas/libopenblas_${PLATFORM}.lib)
    set(USB_LIB)  # unused

    set(MYPAINT_LIB_INCLUDE_DIRS ${SDKROOT}/libmypaint/dist/${PLATFORM}/include/libmypaint)
    set(MYPAINT_LIB_LDFLAGS ${SDKROOT}/libmypaint/dist/${PLATFORM}/libmypaint.lib)

    if(PLATFORM EQUAL 64)
        if (WITH_CANON)
            set(CANON_LIB ${SDKROOT}/canon/library/EDSDK.lib)
        endif()
    endif()
elseif(BUILD_ENV_APPLE)
    find_library(GLUT_LIB GLUT)
    find_library(GL_LIB OpenGL)
    find_library(Z_LIB z)

    find_package(TIFF REQUIRED)
    set(TIFF_LIB ${TIFF_LIBRARY})
    # the libraries have not .pc nor preferred Find*.cmake. use custom modules.
    find_package(PNG REQUIRED)
    message("******* libpng:" ${PNG_LIBRARY})
    set(PNG_LIB ${PNG_LIBRARY})
    find_package(GLEW)

    if(WITH_SYSTEM_SUPERLU)
        find_package(SuperLU REQUIRED)
        set(SUPERLU_LIB ${SUPERLU_LIBRARY})
    else()
        # Build the vendored SuperLU 4.1 from source so that arm64 and
        # x86_64 macOS link the same solver (the prebuilt archive in
        # thirdparty/superlu has no arm64 slice).
        add_subdirectory(superlu41)
        set(SUPERLU_INCLUDE_DIR ${SDKROOT}/superlu/SuperLU_4.1/SRC)
        set(SUPERLU_LIB superlu41)
    endif()
    message("SuperLU:" ${SUPERLU_INCLUDE_DIR})

    find_package(JPEG REQUIRED)

    # the libraries have .pc
    find_package(PkgConfig)
    if(GLEW-NOTFOUND)
        pkg_check_modules(GLEW REQUIRED glew)
    endif()
    if (TARGET GLEW::GLEW)
        set(GLEW_LIB GLEW::GLEW)
        # Homebrew's names OpenGL by its path in the SDK it was built with.
        # Whoever links it would look for the system's headers there first,
        # and not take them for the system's.
        foreach(_nt_glew GLEW::GLEW GLEW::glew GLEW::glew_s)
            if(TARGET ${_nt_glew})
                get_target_property(_nt_libs ${_nt_glew} INTERFACE_LINK_LIBRARIES)
                if(_nt_libs MATCHES "/OpenGL\\.framework")
                    string(REGEX REPLACE "[^;]*/OpenGL\\.framework" "-framework OpenGL" _nt_libs "${_nt_libs}")
                    set_target_properties(${_nt_glew} PROPERTIES INTERFACE_LINK_LIBRARIES "${_nt_libs}")
                endif()
            endif()
        endforeach()
    else()
        set(GLEW_LIB ${GLEW_LIBRARIES})
    endif()

    pkg_check_modules(LZ4_LIB REQUIRED liblz4)

    message("**************** lz4 lib:" ${LZ4_LIB_INCLUDE_DIRS})
    find_path(LZ4_STATIC lz4frame_static.h PATH ${LZ4_LIB_INCLUDE_DIRS})
    if(LZ4_STATIC-FOUND)
        add_definitions(-DLZ4_STATIC)
    endif()

    pkg_check_modules(USB_LIB REQUIRED libusb-1.0)
    set(OPENBLAS_LIB) # unused?

    set(JPEG_LIB ${JPEG_LIBRARY})
    set(LZ4_LIB ${LZ4_LIB_LDFLAGS})

    find_package(LZO REQUIRED)
    message("LZO:" ${LZO_INCLUDE_DIR})

    if(NOT NEXTTOONZ_EMBEDDED_LIBMYPAINT)
        pkg_check_modules(MYPAINT_LIB REQUIRED libmypaint)
    endif()

    set(MYPAINT_LIB_LIBRARIES ${MYPAINT_LIB_LIBRARIES} CACHE INTERNAL "")
    set(MYPAINT_LIB_INCLUDE_DIRS ${MYPAINT_LIB_INCLUDE_DIRS} CACHE INTERNAL "")

    if(PLATFORM EQUAL 64)
        pkg_check_modules(TURBOJPEG REQUIRED libturbojpeg)
        find_library(TURBOJPEG_LIB turbojpeg ${TURBOJPEG_LIBRARY_DIRS})
        message("**************** turbojpeg lib:" ${TURBOJPEG_LIB})

        if (WITH_CANON)
            set(CANON_LIB ${SDKROOT}/canon/Framework/EDSDK.framework)
        endif()
    endif()

elseif(BUILD_ENV_UNIXLIKE)
    if(BUILD_TARGET_WIN)
        find_library(GL_LIB opengl32)
        find_library(GLU_LIB glu32)
        find_library(GLUT_LIB NAMES glut freeglut)
    else()
        find_library(GL_LIB GL)
        find_library(GLU_LIB GLU)
        find_library(GLUT_LIB glut)
    endif()
    find_library(Z_LIB z)

    if(NOT BUILD_TARGET_BSD)
        find_package(TIFF REQUIRED)
    endif()
    find_package(PNG REQUIRED)
    set(PNG_LIB ${PNG_LIBRARY})
    message("******* libpng:" ${PNG_LIB})
    find_package(GLEW)

    find_package(SuperLU REQUIRED)
    set(SUPERLU_LIB ${SUPERLU_LIBRARY})

    find_package(JPEG REQUIRED)

    # the libraries have .pc
    find_package(PkgConfig)

    # This is not required for OpenToonz itself, but libtiff will pick it up if
    # present and libimage won't be aware causing linker to fail
    pkg_check_modules(LZMA liblzma)
    set(TIFF_LIB ${TIFF_LIBRARY} ${LZMA_LIBRARIES})

    if(TARGET GLEW::GLEW)
        set(GLEW_LIB GLEW::GLEW)
    elseif(GLEW_FOUND)
        set(GLEW_LIB ${GLEW_LIBRARIES})
    else()
        find_package(PkgConfig REQUIRED)
        pkg_check_modules(GLEW REQUIRED glew)
        set(GLEW_LIB ${GLEW_LIBRARIES})
    endif()

    pkg_check_modules(LZ4_LIB REQUIRED liblz4)

    message("**************** lz4 lib:" ${LZ4_LIB_INCLUDE_DIRS})
    find_path(LZ4_STATIC lz4frame_static.h PATH ${LZ4_LIB_INCLUDE_DIRS})
    if(LZ4_STATIC-FOUND)
        add_definitions(-DLZ4_STATIC)
    endif()

    # TODO: check for them properly in some sane order with pkg-config
    find_library(OPENBLAS_LIB NAMES cblas gslcblas openblas blas)
    message("OpenBLAS:" ${OPENBLAS_LIB})

    set(JPEG_LIB ${JPEG_LIBRARY})
    set(LZ4_LIB ${LZ4_LIB_LDFLAGS})

    find_package(LZO REQUIRED)
    message("LZO:" ${LZO_INCLUDE_DIR})

    if(BUILD_TARGET_BSD OR HAIKU)
        find_library(EXECINFO_LIBRARY execinfo)
    endif()
    find_library(PTHREAD_LIBRARY pthread)

    if(NOT BUILD_TARGET_WIN)
        pkg_check_modules(USB_LIB REQUIRED libusb-1.0)
        pkg_check_modules(FREETYPE REQUIRED freetype2)
    endif()
    # Can be 'libmypaint' or 'libmypaint-1.x'
    if(NOT NEXTTOONZ_EMBEDDED_LIBMYPAINT)
        pkg_search_module(MYPAINT_LIB REQUIRED libmypaint libmypaint-1.3>=1.3)
    endif()

    if(PLATFORM EQUAL 64)
        find_library(TURBOJPEG_LIB turbojpeg)
        message("**************** turbojpeg lib:" ${TURBOJPEG_LIB})
    endif()
endif()


include(TestBigEndian)
test_big_endian(_SYSTEM_BIG_ENDIAN)
if(_SYSTEM_BIG_ENDIAN)
    add_definitions(-DTNZ_LITTLE_ENDIAN=0)
else()
    add_definitions(-DTNZ_LITTLE_ENDIAN=1)
endif()
unset(_SYSTEM_BIG_ENDIAN)


set(C_WARNINGS)
set(CXX_WARNINGS)

if(CMAKE_COMPILER_IS_GNUCC)
    ADD_CHECK_C_COMPILER_FLAG(C_WARNINGS C_WARN_WRITE_STRINGS -Wwrite-strings)
    ADD_CHECK_C_COMPILER_FLAG(C_WARNINGS C_WARN_UNDEF -Wundef)
    ADD_CHECK_C_COMPILER_FLAG(C_WARNINGS C_WARN_MISSING_DECLARATIONS -Wmissing-declarations)

    ADD_CHECK_CXX_COMPILER_FLAG(CXX_WARNINGS CXX_WARN_WRITE_STRINGS -Wwrite-strings)
    ADD_CHECK_CXX_COMPILER_FLAG(CXX_WARNINGS CXX_WARN_UNDEF -Wundef)
    ADD_CHECK_CXX_COMPILER_FLAG(CXX_WARNINGS CXX_WARN_MISSING_DECLARATIONS -Wmissing-declarations)
endif()


if(BUILD_ENV_APPLE)
    # The bundled libtiff is patched (TIFFReadRGBATile_64 and friends), so its
    # headers must win over any other libtiff on the machine. Where Homebrew
    # lives in /usr/local, Apple's compiler driver searches /usr/local/include
    # ahead of every -isystem directory (it passes it through CPATH), and
    # Homebrew's libtiff puts its tiffio.h there. Only a plain -I directory
    # comes first, and clang drops a -I directory that is also given as
    # -isystem, so the directory must not be added as SYSTEM anywhere.
    include_directories(BEFORE ${TIFF_INCLUDE_DIR})
    include_directories(SYSTEM ${PNG_INCLUDE_DIRS})
else()
    include_directories(
        SYSTEM
        ${TIFF_INCLUDE_DIR}
        ${PNG_INCLUDE_DIRS}
    )
endif()

if(BUILD_ENV_MSVC OR BUILD_ENV_APPLE)
    # Handle CMake 3.30+/4.x: Force legacy module for prebuilt Boost (no config files)
    if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.30)
        cmake_policy(SET CMP0167 OLD)  # Use FindBoost module, not config
    endif()
    # Set hints/ROOT for both branches
    set(Boost_NO_BOOST_CMAKE ON)  # Explicitly disable config search
    find_path(
        BOOST_ROOT
        include/boost
        boost
        HINTS
            ${BOOST_ROOT}  # From -D or env
            ${THIRDPARTY_LIBS_HINTS}
            PATH_SUFFIXES
                boost/boost_1_89_0/  # Added recent versions (e.g., Homebrew 1.89)
                boost/boost_1_87_0/
                boost/boost_1_86_0/
                boost/boost_1_85_0/
                boost/boost_1_75_0/
                boost/boost_1_74_0/
                boost/boost_1_73_0/
                boost/boost_1_72_0/
      )
    find_package(Boost 1.55 REQUIRED)
else()
    find_package(Boost)
endif()

if(NEXTTOONZ_EMBEDDED_LIBMYPAINT)
    # libmypaint compiled in as for the iPad, instead of the system's
    add_subdirectory(${SDKROOT}/libmypaint/embedded libmypaint)
    get_target_property(MYPAINT_LIB_INCLUDE_DIRS nexttoonz_mypaint
        INTERFACE_INCLUDE_DIRECTORIES)
    set(MYPAINT_LIB_LDFLAGS nexttoonz_mypaint)
    add_definitions(-DNEXTTOONZ_EMBEDDED_LIBMYPAINT)
endif()

include_directories(
    SYSTEM
    ${Boost_INCLUDE_DIR}
    ${LZ4_LIB_INCLUDE_DIRS}
    ${USB_LIB_INCLUDE_DIRS}
    ${SUPERLU_INCLUDE_DIR}
    ${JPEG_INCLUDE_DIR}
    ${MYPAINT_LIB_INCLUDE_DIRS}
  )

if(PLATFORM EQUAL 64)
    add_definitions(-Dx64)
endif()

if(BUILD_ENV_MSVC)
    # place Toonz.exe and dlls in the same directory
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} /MP")
    # use secure functions by defaualt
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} /D _CRT_SECURE_CPP_OVERLOAD_STANDARD_NAMES=1")
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} /D _CRT_SECURE_CPP_OVERLOAD_STANDARD_NAMES_COUNT=1")
elseif(BUILD_ENV_APPLE)
    # pass
elseif(BUILD_ENV_UNIXLIKE)
    set(EXECUTABLE_OUTPUT_PATH ${CMAKE_BINARY_DIR}/bin)

    # build tree mirrors the installed bin/lib layout
    set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib/nexttoonz)
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib/nexttoonz)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

    if(CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
        set(CMAKE_INSTALL_PREFIX "/opt/nexttoonz" CACHE PATH "NextToonz install prefix" FORCE)
    endif()

    # $ORIGIN RPATH: bin/<exe> finds ../lib/nexttoonz, libraries find
    # siblings. The build tree mirrors that layout, so no relink on install.
    set(CMAKE_INSTALL_RPATH "$ORIGIN/../lib/nexttoonz:$ORIGIN")
    set(CMAKE_BUILD_WITH_INSTALL_RPATH TRUE)
endif()

if(BUILD_ENV_MSVC AND MSVC_VERSION EQUAL 1800)
    # Visual C++ 2013 cannot handle UTF-8 without BOM
    # Non-ascii characters in comments would not be a problem
    add_compile_options("/wd4819")
endif()

# =============================================================================
# Translation compilation (.ts -> .qm) and folder renaming
# =============================================================================
if(WITH_TRANSLATION)

    # ---------------------------------------------------------------------
    # Language data and display names
    # ---------------------------------------------------------------------
    set(LANG_CODES
    japanese italian french spanish chinese german russian korean czech portuguese_brazil
      )

    set(LANG_DISPLAY_NAMES
    "日本語" "Italiano" "Français" "Español" "中文" "Deutsch" "Русский" "한국어" "Čeština" "Portuguese"
      )

    list(LENGTH LANG_CODES CODE_COUNT)
    list(LENGTH LANG_DISPLAY_NAMES DISPLAY_COUNT)
    if(NOT CODE_COUNT EQUAL DISPLAY_COUNT)
        message(FATAL_ERROR "LANG_CODES and LANG_DISPLAY_NAMES must have the same length!")
    endif()
    
    # -------------------------------------------------------------------------
    # translate_update_** projects for lupdate (update .ts files)
    # -------------------------------------------------------------------------
    function(add_translation module)
        set(translation)
        foreach(lang ${LANG_CODES})
            set(name "${NEXTTOONZ_SOURCES}/translations/${lang}/${module}.ts")
            list(APPEND translation ${name})
            set_source_files_properties(${name} PROPERTIES
                OUTPUT_LOCATION "${CMAKE_BINARY_DIR}/loc/${lang}"
            )
        endforeach()

        qt5_create_translation(message ${translation} ${ARGN})

        add_custom_target("translate_update_${module}" DEPENDS ${message})
        set_target_properties("translate_update_${module}" PROPERTIES
            EXCLUDE_FROM_DEFAULT_BUILD TRUE
        )
    endfunction()

    # ---------------------------------------------------------------------
    # add lrelease command (compiling .ts -> .qm) to each project
    # ---------------------------------------------------------------------
    function(add_compile_translations_command module ts_name)
        set(qm_files "")
        list(LENGTH LANG_CODES NUM_LANGS)
        math(EXPR LAST_INDEX "${NUM_LANGS}-1")
        foreach(idx RANGE 0 ${LAST_INDEX})
            list(GET LANG_CODES ${idx} lang)
            list(GET LANG_DISPLAY_NAMES ${idx} lang_disp_name)
            set(ts_file "${NEXTTOONZ_SOURCES}/translations/${lang}/${ts_name}.ts")
            # Into the build directory, laid out as stuff/ is: packaging and
            # install put it over the copy of the repository's stuff/
            # (doc/nexttoonz_layout.md, step 4b).
            set(qm_dir  "${CMAKE_BINARY_DIR}/stuff/config/loc/${lang_disp_name}")
            set(qm_file "${qm_dir}/${ts_name}.qm")
            # Temporarily generate qm files directly under loc, then rename them to respective language folders
            set(qm_tmp_dir  "${CMAKE_BINARY_DIR}/stuff/config/loc")
            set(qm_tmp_file "${qm_tmp_dir}/${lang}_${ts_name}.qm")

            # Ensure output directory exists at configure time (safe for parallel builds)
            file(MAKE_DIRECTORY "${qm_dir}")

            if(EXISTS "${ts_file}")
                add_custom_command(
                    TARGET "${module}" POST_BUILD 
                    COMMAND ${Qt5_LRELEASE_EXECUTABLE} "${ts_file}" -qm "${qm_tmp_file}"
                    COMMAND ${CMAKE_COMMAND} -E rename ${qm_tmp_file} ${qm_file}
                    DEPENDS "${ts_file}"
                    BYPRODUCTS "${qm_file}"
                    COMMENT "lrelease ${lang_disp_name}/${ts_name}.qm"
                    VERBATIM
                  )
            endif()
        endforeach()
    endfunction()
endif()

set(CMAKE_C_FLAGS "${C_WARNINGS} ${CMAKE_C_FLAGS}")
set(CMAKE_CXX_FLAGS "${CXX_WARNINGS} ${CMAKE_CXX_FLAGS}")

# A core library: its folder in core/ (named <folder> when it is not the
# library's name), built in the build tree where it always was
# (toonz/sources/<library> under the build directory).
# Its compiled targets are collected in NEXTTOONZ_CORE_TARGETS.
macro(nexttoonz_add_core lib)
    if(${ARGC} GREATER 1)
        set(_nt_core_dir ${NEXTTOONZ_ROOT}/core/${ARGV1})
    else()
        set(_nt_core_dir ${NEXTTOONZ_ROOT}/core/${lib})
    endif()
    add_subdirectory(${_nt_core_dir} ${lib})
    get_property(_nt_core_targets DIRECTORY ${_nt_core_dir} PROPERTY BUILDSYSTEM_TARGETS)
    foreach(_nt_target ${_nt_core_targets})
        get_target_property(_nt_type ${_nt_target} TYPE)
        if(_nt_type MATCHES "^(SHARED|STATIC|MODULE|OBJECT)_LIBRARY$")
            list(APPEND NEXTTOONZ_CORE_TARGETS ${_nt_target})
        endif()
    endforeach()
endmacro()

# What each core target has on its include path, for the test
# layout.core_include_dirs (tests/layout/check_core_include_dirs.cmake).
macro(nexttoonz_write_core_include_dirs)
    set(NEXTTOONZ_CORE_INCLUDE_DIRS_FILE ${CMAKE_BINARY_DIR}/core_include_dirs.txt)
    set(_nt_content "")
    foreach(_nt_target ${NEXTTOONZ_CORE_TARGETS})
        string(APPEND _nt_content "${_nt_target}=$<TARGET_PROPERTY:${_nt_target},INCLUDE_DIRECTORIES>\n")
    endforeach()
    file(GENERATE OUTPUT ${NEXTTOONZ_CORE_INCLUDE_DIRS_FILE} CONTENT "${_nt_content}")
endmacro()

if(NOT WITH_QT)
    # Without Qt: the core, the same libraries from the same sources as in
    # the build with Qt (step 20g of doc/nexttoonz_core_noqt.md), without what
    # is above it: OpenGL's, Qt's, the programs'.
    set(NEXTTOONZ_CANVAS_LIBS tnzcanvas)
    if(WITH_SKIA)
        list(APPEND NEXTTOONZ_CANVAS_LIBS tnzskia)
    endif()
    set(NEXTTOONZ_CANVAS_LIB_FILES "")
    nexttoonz_add_core(tnzcanvas canvas)
    if(WITH_SKIA)
        nexttoonz_add_core(tnzskia canvas-skia)
    endif()
    nexttoonz_add_core(tnzcore)
    nexttoonz_add_core(colorfx)
    nexttoonz_add_core(image)
    nexttoonz_add_core(tnzbase)
    nexttoonz_add_core(fxplugins)
    nexttoonz_add_core(tnzext)
    nexttoonz_add_core(sound)
    nexttoonz_add_core(toonzlib)
    nexttoonz_add_core(tnztools)
    nexttoonz_add_core(stdfx)
    nexttoonz_add_core(engine)
    nexttoonz_write_core_include_dirs()

    if(WITH_TESTS)
        enable_testing()
        add_subdirectory(${NEXTTOONZ_ROOT}/tests ${CMAKE_CURRENT_BINARY_DIR}/tests)
    endif()
    return()
endif()

# The canvas libraries come first: tnzcore draws through them. Whatever
# packages tnzcore has to take these along (NEXTTOONZ_CANVAS_LIB_FILES).
set(NEXTTOONZ_CANVAS_LIBS tnzcanvas tnzglcanvas)
if(WITH_SKIA)
    list(APPEND NEXTTOONZ_CANVAS_LIBS tnzskia)
endif()
set(NEXTTOONZ_CANVAS_LIB_FILES "")
foreach(_canvas_lib ${NEXTTOONZ_CANVAS_LIBS})
    list(APPEND NEXTTOONZ_CANVAS_LIB_FILES "$<TARGET_FILE:${_canvas_lib}>")
endforeach()

# The core libraries first (in core/, step 9 of doc/nexttoonz_layout.md):
# they see only the core's headers.
nexttoonz_add_core(tnzcanvas canvas)
if(WITH_SKIA)
    nexttoonz_add_core(tnzskia canvas-skia)
endif()
nexttoonz_add_core(tnzcore)
nexttoonz_add_core(tnzbase)
nexttoonz_add_core(fxplugins)
nexttoonz_add_core(tnzext)
nexttoonz_add_core(toonzlib)
nexttoonz_add_core(tnztools)
nexttoonz_add_core(stdfx)
nexttoonz_add_core(sound)
nexttoonz_add_core(colorfx)
nexttoonz_add_core(image)
# the engine API (step 11 of doc/nexttoonz_core_noqt.md)
nexttoonz_add_core(engine)
nexttoonz_write_core_include_dirs()

# Then the UI libraries and the programs, which see the UI libraries'
# headers as well (include/, until step 10 gives them their own).
include_directories(include)

add_subdirectory(tnzglcanvas)
# the members of the core's classes with Qt types (step 20c)
add_subdirectory(tnzqt)
add_subdirectory(tnzscanner)
add_subdirectory(toonzfarm/tfarm)
add_subdirectory(tnzglview)
add_subdirectory(toonzglview)
# the GPU fxs, out of stdfx (step 19e)
add_subdirectory(stdfxgl)
# the scripts (QtScript), out of toonzlib since step 19b
add_subdirectory(toonzscript)
add_subdirectory(toonzqt)
# the option bars and the rest of the tools that is Qt
add_subdirectory(tnztoolsqt)
# the formats through ffmpeg, which the desktop hosts register (step 13d)
add_subdirectory(ffmpegio)

add_subdirectory(toonz)
add_subdirectory(tcleanupper)
add_subdirectory(tcomposer)
add_subdirectory(tconverter)
add_subdirectory(toonzfarm)

if(BUILD_TARGET_WIN)
    add_subdirectory(toonzpreview)
endif()

if(BUILD_ENV_APPLE)
    add_subdirectory(mousedragfilter)
endif()

if(BUILD_ENV_UNIXLIKE AND NOT BUILD_TARGET_WIN)
    add_subdirectory(xdg-data)
endif()

#-----------------------------------------------------------------------------
# Tests (NextToonz). GoogleTest unit tests and tcomposer golden renders.
if(WITH_TESTS)
    enable_testing()
    add_subdirectory(${NEXTTOONZ_ROOT}/tests ${CMAKE_CURRENT_BINARY_DIR}/tests)
endif()
