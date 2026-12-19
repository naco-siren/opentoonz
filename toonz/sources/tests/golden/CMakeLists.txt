# Golden-render tests.
#
# One ctest per scene found in fixtures/reference_project/scenes/*.tnz.
# Each test renders the scene with the freshly built tcomposer and compares
# the frames with tests/golden/expected/<scene>/ (see run_golden.py), and
# writes the outcome, frame by frame, to <build>/golden/<scene>.json.
#
# In a build with Skia (WITH_SKIA) vector levels are rasterised on the CPU,
# and the baselines of the scenes that have vectors are such renders
# (migration step 9 of doc/nexttoonz_canvas_ir.md). The GLSL effects, and
# vector levels in a build without Skia or with
# NEXTTOONZ_VECTOR_RASTERIZER=gl, still need an OpenGL context. On Linux the
# tests therefore run under xvfb-run with Mesa's software rasteriser when
# NEXTTOONZ_GOLDEN_XVFB is ON (the default on Linux); macOS runs tcomposer
# directly on the default cocoa platform (its offscreen plugin has no
# OpenGL).

find_package(Python3 COMPONENTS Interpreter)

set(_fixture_root ${CMAKE_CURRENT_SOURCE_DIR}/../fixtures/reference_project)
file(GLOB _scenes RELATIVE ${_fixture_root} ${_fixture_root}/scenes/*.tnz)

if(NOT Python3_Interpreter_FOUND)
    message(STATUS "Golden tests: Python3 not found, skipping")
    return()
endif()
if(NOT _scenes)
    message(STATUS "Golden tests: no fixture scenes under ${_fixture_root}/scenes, skipping")
    return()
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(_xvfb_default ON)
else()
    set(_xvfb_default OFF)
endif()
option(NEXTTOONZ_GOLDEN_XVFB "Run golden renders under xvfb-run (Linux)" ${_xvfb_default})

set(_xvfb_arg)
if(NEXTTOONZ_GOLDEN_XVFB)
    find_program(XVFB_RUN xvfb-run)
    if(XVFB_RUN)
        set(_xvfb_arg --xvfb)
    else()
        message(WARNING "Golden tests: xvfb-run not found; GL-dependent scenes will fail")
    endif()
endif()

set(_stuff_dir ${CMAKE_SOURCE_DIR}/../../stuff)
set(_golden_work ${CMAKE_BINARY_DIR}/golden)

# On macOS the runnable tcomposer is the copy inside the app bundle, where
# the OpenToonz target also copies the shared libraries
# (the dylibs use @executable_path install names, see tests/CMakeLists.txt).
if(APPLE)
    set(_tcomposer "$<TARGET_FILE_DIR:OpenToonz>/tcomposer")
else()
    set(_tcomposer "$<TARGET_FILE:tcomposer>")
endif()

foreach(_scene ${_scenes})
    get_filename_component(_name ${_scene} NAME_WE)

    # output_*: the output settings the application and tcomposer treated
    # differently (known issue 104), and still do for the background of a
    # movie without an alpha channel. The engine's tests pin what each of
    # them renders (engine/test_application_render.cpp).
    if(_name MATCHES "^output_")
        continue()
    endif()

    # Scenes whose output depends on more than the code under test. Their
    # goldens come from Linux (Mesa llvmpipe for the GLSL ones)
    # and they are compared there only:
    #   fx_sweep_font_*   text fxs draw with the system's fonts
    #   fx_sweep_gpu_*    GLSL shader fxs: the result is the driver's. The
    #                     ones with input ports (fx_sweep_gpuin_*) are
    #                     rendered on macOS too, where without transform
    #                     feedback they ask their inputs for the whole rect
    #                     (item 15), but their pixels are not compared: a
    #                     spin blur adds up to 2000 texture samples at
    #                     positions turned step by step, and the frame is
    #                     0.3% over the tolerance on an AMD GPU, 1.2% with
    #                     Apple's software renderer (the CI's machines)
    #   vector_styles     the special colour styles: drawn with OpenGL they
    #                     rasterised differently on every driver (item 18);
    #                     drawn with Skia, macOS and Linux still differ on
    #                     up to 2.8% of the pixels (by at most 49 levels),
    #                     spread over many of the styles and not yet traced
    # fx_sweep_rand_* is compared everywhere: its fxs draw from generators of
    # their own since item 18a, not from the C library's rand().
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" AND _name MATCHES
            "^(fx_sweep_font_|fx_sweep_gpu_|vector_styles$)")
        continue()
    endif()

    set(_comparison_arg)
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" AND _name MATCHES "^fx_sweep_gpuin_")
        set(_comparison_arg --rendered-only)
    endif()

    add_test(
        NAME golden_${_name}
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_golden.py
            --tcomposer ${_tcomposer}
            --stuff ${_stuff_dir}
            --project ${_fixture_root}
            --scene ${_scene}
            --expected ${CMAKE_CURRENT_SOURCE_DIR}/expected/${_name}
            --work ${_golden_work}/${_name}
            --json ${_golden_work}/${_name}.json
            ${_comparison_arg}
            ${_xvfb_arg}
    )
    set_tests_properties(golden_${_name} PROPERTIES
        LABELS "golden"
        TIMEOUT 900
    )
endforeach()

# The OpenGL fallback for vector levels with eight render threads gives
# what it gives with one (known issue 26), on the scenes whose frames came
# out different or crashed: within what four renders with one thread give,
# as a driver need not repeat itself exactly (run_gl_threads.py).
add_test(
    NAME golden_gl_threads
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_gl_threads.py
        --tcomposer ${_tcomposer}
        --stuff ${_stuff_dir}
        --project ${_fixture_root}
        --work ${_golden_work}/gl_threads
        ${_xvfb_arg}
        stage_showcase subxsheet pegbar_hierarchy vector_cmapped_fx
)
set_tests_properties(golden_gl_threads PROPERTIES
    LABELS "golden"
    TIMEOUT 1800
)

message(STATUS "Golden tests: registered ${_scenes}")
