# NextToonz tests

This directory holds the automated tests introduced by the NextToonz plan
(`doc/nexttoonz_plan.md`, Phase 0). They are built when the CMake option
`WITH_TESTS` is on (the default) and run with `ctest` from the build
directory.

```
cmake --preset dev                   # from the repository root; the presets are in CMakePresets.json
cmake --build --preset dev
cd build/dev && ctest --output-on-failure
```

Each preset builds in `build/<preset>`. On a developer's machine the paths of
Python, OpenCV and Skia come from `local/cache` (`tools/setup/bootstrap.sh`;
`toonz/cmake/NextToonzLocal.cmake`); elsewhere give them with `-D`.

## Layout

| Path | What it is |
|---|---|
| `unit/<library>/` | The unit tests, one folder per library or subject: `unit/tnzcore/` the core libraries' (`tnzcore` and those around it), `unit/toonzlib/`, `unit/engine/`, ... (the `*_noqt`, `*_gl` and `*_text` folders are variants of the one without the suffix). |
| `golden/` | Golden-render tests: `tcomposer` renders the reference project and the frames are compared with `golden/expected/<scene>/`. |
| `fixtures/reference_project/` | The reference project: scenes, levels and palettes the golden tests render. Generated, but committed. |
| `fixtures/gen_reference_project.cpp` | The generator that builds the reference project through the toonzlib API. |
| `unit/tnzcanvas/` | GoogleTest unit tests of the canvas IR library (`tnzcanvas`): no rasteriser, no display, no other library. |
| `unit/tnzskia/` | Pixel tests of the Skia canvas backend (`tnzskia`): what each canvas call puts into the pixels. Built with `WITH_SKIA`. |
| `unit/tnzglcanvas/` | Tests of the OpenGL canvas backend (`tnzglcanvas`) and of how far it agrees with the Skia one. Built with `WITH_CANVAS_GL_TESTS` (the presets `dev`, `dev-debug` and `asan`, so also in the Sanitizers job): they need an OpenGL context. |
| `layout/` | Test of the layout (`doc/nexttoonz_layout.md`, step 9); ctest `layout.core_include_dirs` fails if a core library (`core/`) has a folder of the repository outside `core/` and `thirdparty/` on its include path, such as the UI libraries' headers in `toonz/sources/include`. |
| `hooks/` | Test of the git hooks that guard the fixtures (`.githooks/`, see "Protected fixtures"); ctest `hooks.fixture_guard`. |
| `ios/ios_gtest.sh` | Builds a GoogleTest binary for iPadOS with Xcode's clang and runs it in the iPad simulator of another Mac (`tools/ios/simulator.sh`; on GitHub, of the same one); used by the `run_ios.sh` of `unit/tnzcanvas/` and `unit/tnzskia/`, and by `unit/tnzcore/run_ios_noqt.sh`. |

## Unit tests

`nexttoonz_core_tests` links `tnzcore` and GoogleTest. GoogleTest is taken
from the system when a CMake package is found (`libgtest-dev` on Debian and
Ubuntu, `brew install googletest` on macOS) and fetched from GitHub
otherwise.

Where a migration step of `doc/nexttoonz_core_noqt.md` replaced Qt code, a
differential test (`unit/tnzcore/test_*_qt.cpp`, Qt build only) keeps the old code,
verbatim or in `unit/tnzcore/legacy/`, and compares it with the new one. The one for
`TFilePath` samples its corpus by default, because the old code is slow;
`NEXTTOONZ_FULL_DIFFERENTIAL=1` runs all of it (several minutes).

Library behaviours and bugs that the tests pin down as-is are listed in
`doc/nexttoonz_known_issues.md`; fix the test expectation together with the
library when you fix one of them.

Tests are discovered with `gtest_discover_tests`, so every `TEST()` shows up
as its own ctest entry:

```
ctest -R TFilePath
./bin/nexttoonz_core_tests --gtest_filter='TAffine.*'
```

## Building the core without Qt

The core libraries have no Qt (Phase 2 of the plan,
`doc/nexttoonz_core_noqt.md`). `-DWITH_QT=OFF` configures a build that does
not look for Qt at all: it has the core, the same libraries from the same
source lists as the full build (stdfx without its two OpenCV fxs,
`WITH_OPENCV_FXS`), the engine API, and the unit tests that need no Qt
(`NEXTTOONZ_CORE_NOQT_TEST_SOURCES` here, still registered as `core.*`, and
the `*_noqt` ones). The application, the command-line tools, the GL canvas
tests, the golden renders and the fixture generator are left out. Use a build directory
of its own; the third-party libraries are found as in the full build:

```
cmake --preset noqt                  # from the repository root: WITH_QT=OFF, WITH_SKIA=ON
cmake --build --preset noqt && (cd build/noqt && ctest)
```

`unit/tnzcore/run_ios_noqt.sh <simulator|device> <googletest source dir> <work dir> <skia dir, or - for the cache's>`
builds the same sources and tests for iPadOS (with `ios_gtest.sh`, reading
the two lists from the CMake files) and runs them in the iPad simulator, by
default on the Mac `brix` (`tools/brix/README.md`).

There is no Qt include directory in that build, so a listed source that
reaches a Qt header through any include fails to compile, and the library
does not link if it needs a symbol of an unlisted source. Each migration
step adds what it moved off Qt to those lists.

## Sample files (not in the repository)

The scratch copy of the reference project, for looking at the application by
hand, lives in `samples/reference_project` at the root of the main checkout.
The directory is not part of the repository: it is ignored through
`.git/info/exclude`, which every worktree shares. Each machine needs that one
line once:

```
echo /samples/ >> "$(git rev-parse --git-common-dir)/info/exclude"
```

Do not open `tests/fixtures/reference_project` in the application: it writes
backups and scene icons into the project, and the tests read that project.
Work on a copy, `samples/reference_project`; "Protected fixtures" below says
how to refresh it.

Pictures made for a review are in the repository, under `doc/review/`
(its README has the rules: finished pictures only, 300 KB each, a budget per
topic). Raw outputs of comparisons go to the machine-local `local/runs/`
(`doc/nexttoonz_layout.md` 4.8).

## Protected fixtures

The reference project and the expected results are what every refactor is
checked against, so a change to them that nobody meant would pass for the
truth. Two things make such changes easy: OpenToonz writes `<file>.bak`
backups and a `sceneIcons/` folder into a project it opens, and the
generator rewrites every scene, with lines reordered, each time it runs.
Hooks and a CI check therefore refuse changes to:

| Path | What |
|---|---|
| `fixtures/reference_project/**` | the reference project |
| `golden/expected/**` | the golden frames |
| `**/*_hashes*.inc` (under `tests/`) | checksum tables of tests, such as `unit/tnzcore/test_vector_noqt_hashes_<platform>.inc` |
| `<suite>/data/**` | data a test pins, such as `unit/toonzlib/data/lzo_before/` (a tlv the LZO library compressed, as in the files users have) and `unit/tnzcore/data/lzo/` (a frame compressed by two versions of it) |

unless the commit says that it means them, and refuse outright, whatever the
commit says, the artifacts of opening the project under the first two:
`*.bak`, `*.bak<N>`, `sceneIcons/` and `.DS_Store`. The list lives in
`.githooks/fixture-guard.sh`.

A test suite's `data/` folder is only for data a test pins (bytes written
before a change, outputs of other platforms): anything put there is
protected, so scratch output goes to the build tree or `local/runs/`.

Install the hooks once per clone, from its root (every worktree of the clone
gets them; running it again changes nothing):

```
tools/setup-hooks.sh                # tools/setup-hooks.sh --uninstall removes them
```

It puts two small shims, `pre-commit` and `commit-msg`, into the clone's
hooks directory, `$(git rev-parse --git-common-dir)/hooks`; they run
`.githooks/pre-commit` and `.githooks/commit-msg` of the worktree being
committed in, and do nothing in a worktree whose branch has no `.githooks/`.
The setup does not set `core.hooksPath`: git would then stop running the Git
LFS hooks of that directory, and since the path is resolved in each
worktree, a worktree on a branch without `.githooks/` would run no hook at
all. The Git LFS hooks (`pre-push`, `post-checkout`, `post-commit`,
`post-merge`) are left as they are.

The CI workflow `workflow_fixture_guard.yml` applies the same rules to every
commit of a pull request and of a push to `nexttoonz/**`, so a commit made
with `--no-verify`, or in a clone without the hooks, is still caught.

### Updating them on purpose

1. Regenerate the project ("Regenerating the reference project") or the
   goldens (`run_golden.py --update`, "Golden renders"), and look at the
   result.
2. Stage only what you mean to change. The generator is not deterministic,
   so it rewrites scenes you did not touch; put those back:

   ```
   git status --short -- tests/fixtures/reference_project
   git add -- tests/fixtures/reference_project/scenes/new_scene.tnz ...
   git restore -- tests/fixtures/reference_project   # the rest
   ```

3. Say why in the message: a line `Fixtures-Update: <reason>` anywhere below
   the subject, usually with the other trailers at the end:

   ```
   tests: a scene for mask columns

   Fixtures-Update: new scene mask_basic, its level and its goldens
   ```

Without that line, `commit-msg` refuses the commit and lists the files (the
message is kept in `.git/COMMIT_EDITMSG`). The line in a merge commit also
covers the commits that merge brings in, and on a pull request the label
`fixtures-update` covers all of its commits. For an older commit that lacks
the line, reword it (`git commit --amend` for the last one). The hooks only
see what is staged: an amend is checked for what it adds, not for what the
commit already changed, and `--no-verify` skips them; CI checks the commits
as they are.

The test of all this is `hooks/test_fixture_guard.sh` (ctest
`hooks.fixture_guard`, label `hooks`; also run by the CI workflow): it makes
a throwaway repository, installs the hooks there and commits into it.

### The scratch copy and a stray change

To refresh the copy for OpenToonz, from the root of the main checkout:

```
rm -rf samples/reference_project
cp -R tests/fixtures/reference_project samples/reference_project
```

If the fixture itself was opened, or regenerated by mistake, throw the
changes away:

```
git restore --staged --worktree -- tests/fixtures/reference_project
git clean -n -- tests/fixtures/reference_project   # then -f
```

## Vector images without OpenGL

Since migration step 2 of `doc/nexttoonz_canvas_ir.md`, styles draw through
the canvas interface: solid colours and constant lines, then patterns,
textures, vector and MyPaint brushes (step 3), the sixteen region styles of
colorfx (step 4) and its 25 stroke styles (step 5): every style a release
build registers. Since step 6 the other places that draw a vector drawing,
or one stroke or region of it, into a raster (the conversion to a Toonz
raster image, `TVectorImage::render`, style and level icons, export, the
tracker, meshify, the script rasterizer) ask the CPU rasteriser first too,
since step 7 so do the two effects that drew meshes through OpenGL (the
plastic deformer and the flow paint brush), and since step 8 so does the
camera-stand render of a frame (`ToonzScene::renderFrame`: scene icons,
xsheet thumbnails, printing). Since step 9 this is the default in a build with Skia: renders draw vectors
on the CPU, and `NEXTTOONZ_VECTOR_RASTERIZER=gl` goes back to `TOfflineGL`,
where the migrated styles reach OpenGL through `tnzglcanvas` and come out bit
for bit as before step 2. A build without Skia always uses OpenGL.

In a build with `-DWITH_SKIA=ON`, two environment variables change how
renders (tcomposer, tconverter, the application's renders and icons) draw
vectors:

```
NEXTTOONZ_VECTOR_RASTERIZER=gl     rasterise vector levels with OpenGL, as
                                   before step 9; without it they are drawn
                                   with Skia (an image that uses a style
                                   that is not on the canvas, none of the
                                   registered ones any more, would still go
                                   through OpenGL, as a whole), and so are
                                   the meshes of the plastic deformer and
                                   the flow paint brush, scene icons and
                                   thumbnails
NEXTTOONZ_STROKE_GROW=0            draw solid strokes at their true width
                                   instead of grown by half a pixel, which
                                   is the default and the weight they have
                                   through OpenGL
```

The golden baselines of the scenes with vectors are Skia renders, so their
golden tests fail with the first variable set, and in a build without
Skia; that is expected, and the way to get OpenGL pictures to compare:

```
NEXTTOONZ_VECTOR_RASTERIZER=gl python3 ../../tests/golden/run_golden.py \
    --tcomposer <tcomposer> --stuff ../../stuff \
    --project ../../tests/fixtures/reference_project \
    --scene scenes/vector_basic.tnz \
    --expected ../../tests/golden/expected/vector_basic --work <dir>
```

`unit/tnzcore/test_vector_canvas.cpp` covers the same code without a rasteriser: it
records what drawing an image asks of a canvas and compares the text.
`unit/toonzlib/test_style_canvas.cpp` does the same for the styles that draw with
a picture or another vector image (patterns, vector brushes, textures,
MyPaint brushes), taken from the reference project's `vec_styles` level.
`unit/toonzlib/test_region_style_canvas.cpp` does it for the region styles of
colorfx, made by their tags; its last test also rasterises all sixteen
without OpenGL (in a build that has Skia) and checks that each covers about
the area of the region. `unit/toonzlib/test_stroke_style_canvas.cpp` is the same
for the stroke styles of colorfx. `unit/toonzlib/test_offscreen_canvas.cpp`
runs the functions of step 6 with the CPU rasteriser selected; with no
window system there is no OpenGL context, so none of them can fall back on
one there. The two effects of step 7 are covered by the golden scenes
`plastic_basic` and `fx_sweep_iwa_a` (by default, through OpenGL); what they
need of the canvas (a textured mesh drawn over a raster, an image shrunk a
great deal and sampled from its mipmaps) by `unit/tnzcore/test_vector_canvas.cpp`,
`unit/tnzskia/test_skia_meshes.cpp` and `unit/tnzglcanvas/test_backends_agree.cpp`.
`unit/toonzlib/test_camstand_canvas.cpp` draws two frames of eight reference
scenes the way `renderFrame` does with the CPU rasteriser selected, and
checks that the painter did not have to give up on its raster (and go back
to OpenGL) and that `renderFrame` puts the same pixels over its background.
`unit/toonzlib/test_viewer_picture.cpp` draws three scenes as the iPad demo
shell's viewer does, with what is around the camera, at three views each.
`unit/tnztools_gl` (label `canvas_gl`, needs a window system) pins what ten
tools and four scenes draw on the viewer with OpenGL: a hash per picture and
OpenGL driver in `data/tools.txt`. On a driver that has none it only checks
that something is drawn, twice the same; `NEXTTOONZ_PINNED_WRITE=1` records
them, `NEXTTOONZ_TOOL_PICTURES=<folder>` writes the pictures.

`unit/tnztools` (label `tnztools`) runs the tools without Qt, in the build
with Qt, the one without and on the iPad simulator: the canvas calls of 82
states, a hash each in `data/tool_records.txt`, the same everywhere
(`NEXTTOONZ_PINNED_WRITE=1` records them); questions that are answered later;
the soft brush and eraser with undo. `nexttoonz_tools_qt_tests` prints how far
the core's own soft brush is from the QPainter one the Qt program installs.

## Canvas tests

`nexttoonz_canvas_tests` links `tnzcanvas` and nothing else of the tree.
`tnzcanvas` is the path-level canvas IR of `doc/nexttoonz_canvas_ir.md`: the
interface drawing code calls (`TCanvas`), its value types, and a recorder
that keeps the calls and prints them as text. The tests compare that text,
so they say which operations a piece of drawing code emits without
rasterising anything:

```
ctest -L canvas
./toonz/sources/tests/unit/tnzcanvas/nexttoonz_canvas_tests --gtest_filter='CanvasDisplayList.*'
```

`tnzcanvas` is the first library that also has to build for iPadOS, so it
may use the C++ standard library only. The test
`canvas.sources_are_self_contained` reads its sources and fails on any other
`#include` (Qt, OpenGL, tnzcore). To run the same tests in the iPad
simulator, or to check that they link for a real iPad:

```
../../tests/unit/tnzcanvas/run_ios.sh simulator _deps/googletest-src ./ios-work
../../tests/unit/tnzcanvas/run_ios.sh device    _deps/googletest-src ./ios-work
```

The simulator used is our own, "NextToonz iPad", made when it is missing, or
the one named by `NEXTTOONZ_IOS_SIMULATOR` (`tools/ios/simulator.sh`): never one
that merely happens to be there or on, which may be another program's.
`_deps/googletest-src` is there when CMake fetched GoogleTest; with a system
GoogleTest, pass a checkout of its sources instead.

### The Skia backend

`nexttoonz_canvas_skia_tests` links `tnzskia`, the canvas that rasterises on
the CPU with Skia, and checks pixels: coverage at edges, what growing a
shape does to a seam and to a hole, line widths and dashes under a
transform, dots, meshes painted once where they overlap, clips to paths and
to meshes, a fill that is also a clip, images and gradients.
It is built only with `-DWITH_SKIA=ON`, which needs Skia itself:
`-DNEXTTOONZ_SKIA_PACK_DIR=<unpacked skia-pack archive>` for the prebuilt
one (`ci-scripts/skia/skia_pack.sh`), see `doc/nexttoonz_phase1_skia.md`.

```
ctest -L canvas_skia
../../tests/unit/tnzskia/run_ios.sh simulator - _deps/googletest-src ./ios-work
../../tests/unit/tnzskia/run_ios.sh device    - _deps/googletest-src ./ios-work
```

"-" is the Skia package in the machine-local cache, which every worktree
shares (`tools/setup/skia_pack_dir.sh`, which prints the command that fetches a
missing one); the directory of an unpacked package can be given instead.

`SkiaCanvasPicture.RenderingIsRepeatable` prints a hash of a small picture
that uses every call; it is the number to compare between machines and
between builds of Skia. `NEXTTOONZ_CANVAS_SKIA_DUMP=<file>` makes it write
the pixels. `tnzskia` may include Skia's headers besides the standard
library and the canvas headers, and nothing else:
`canvas_skia.sources_are_self_contained` checks that.

### The OpenGL backend, and the two compared

`nexttoonz_canvas_gl_tests` links `tnzglcanvas`, the canvas that draws with
the fixed-function OpenGL of the old vector renderer, and draws into a
`TOfflineGL`. It is built with `-DWITH_CANVAS_GL_TESTS=ON` and needs what
the golden tests need: a window system that gives an OpenGL context (on
Linux, ctest runs each test under `xvfb-run`; to start the program by hand,
do the same with `QT_QPA_PLATFORM=xcb`). On macOS the binary stays in the
background; it opens no window.

```
ctest -L canvas_gl
./toonz/sources/tests/unit/tnzglcanvas/nexttoonz_canvas_gl_tests --gtest_filter='CanvasBackends.*'
```

The `GlCanvas` tests check what any driver should agree on: the inside of
shapes, premultiplied results, clips, where images and gradients land. One
of them draws the way the old code does (`TGlCanvas::State::Callers`): there
the non-zero rule fills by positive winding, as the old tessellator did.

The `CanvasBackends` tests (built when `WITH_SKIA` is on as well) record a
picture once and replay it through both canvases. The two are not meant to
match pixel for pixel, since OpenGL softens outlines with a line or a band
where Skia computes coverage; each test prints how far apart they are and
fails beyond about twice what this was on the machine it was written on:

```
regions                mean  1.43  over 32:  0.23%  over 96:  0.00%  largest  56
```

That is the mean of the largest channel difference per pixel, the share of
pixels that differ by more than 32 and by more than 96 (of 255), and the
largest difference. `NEXTTOONZ_CANVAS_GL_DUMP=<directory>` keeps both
pictures of every test as raw BGRA.

## toonzlib tests

`nexttoonz_toonzlib_tests` links toonzlib, image, stdfx and colorfx and
initialises them the way tcomposer does (a scratch copy of `stuff/`, image
and fx registries, shader interfaces, the project manager pointed at the
reference project). It covers level formats (pli, tlv, png) and the palette
format with fixture-content and round-trip tests, loading and re-saving
every reference scene, and xsheet operations. The discovered tests carry
the prefix `toonzlib.` and the label `toonzlib`:

```
ctest -L toonzlib
./bin/nexttoonz_toonzlib_tests --gtest_filter='SceneLoad*'
```

## Golden renders

Each scene in `fixtures/reference_project/scenes/` becomes a ctest named
`golden_<scene>`. The test driver `golden/run_golden.py`:

1. copies `stuff/` and the reference project into
   `<build>/golden/<scene>/`, so nothing is written into the source tree;
2. runs `tcomposer` single-threaded with that copy as `TOONZROOT`;
3. compares every frame with `golden/expected/<scene>/` using
   `golden/compare_images.py`, and writes diff images into
   `<build>/golden/<scene>/diff/` on failure.

Comparison is tolerant, not bit-exact: a frame fails when more than 0.5% of
its pixels differ by more than 2 in any channel, colours taken premultiplied
by alpha (the PNG files are unpremultiplied, which turns a difference of a
level or two along an antialiased edge into tens). The tolerance absorbs
the differences between platforms while still catching real regressions
(a missing stroke, a wrong colour or a blank frame changes far more
pixels). On failure the log also reports how many non-blank pixels each
image has, so a frame that rendered empty is recognisable without
downloading it.

Where the baselines come from (step 9 of `doc/nexttoonz_canvas_ir.md`):
the scenes whose frames Skia changes (every scene with vectors, and the
effects whose input has vectors) are Skia renders made on an x86_64 Mac,
and Linux agrees with them within the tolerance (the largest difference is
0.24% of a frame's pixels); `vector_styles`, compared on Linux only, is a
Linux Skia render. The other scenes keep the baselines that came from the
Ubuntu clang CI job, which every platform matched already. So a baseline
can now be made on a development machine with `--update`, as long as the
build has Skia; CI builds without Skia (`WITH_SKIA` is off by default) draw
vectors with OpenGL and do not match them.

On Linux the renders run under `xvfb-run` with Mesa's software rasteriser
because the OpenGL paths (GLSL effects, and vectors without Skia) need a
display (`NEXTTOONZ_GOLDEN_XVFB`, on by
default on Linux). This needs `xvfb`, `mesa-utils`, `libgl1-mesa-dri`,
`python3-numpy` and `python3-pil`.

Run one scene by hand, or refresh its goldens after an intentional change:

```
python3 ../../tests/golden/run_golden.py \
    --tcomposer ./bin/tcomposer --stuff ../../stuff \
    --project ../../tests/fixtures/reference_project \
    --scene scenes/vector_basic.tnz \
    --expected ../../tests/golden/expected/vector_basic \
    --work ./golden/vector_basic --xvfb [--update]
```

Review the new frames before committing updated goldens; they are the
source of truth for every later refactor. The commit needs a
`Fixtures-Update:` line ("Protected fixtures").

## Sanitizers

`workflow_sanitizers.yml` builds the unit tests and tcomposer with the
`asan` preset (AddressSanitizer with leak detection, and
UndefinedBehaviorSanitizer) and runs the whole suite, golden scenes
included. To do the same on a Linux machine:

```
cmake --preset asan -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++   # from the repository root
cd build/asan
export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1
export LSAN_OPTIONS=suppressions=$PWD/../../tests/lsan.supp:print_suppressions=0
export UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1
ninja nexttoonz_core_tests nexttoonz_toonzlib_tests tcomposer
ctest --output-on-failure
```

`lsan.supp` lists the leaks the library is known to have, each with its
number in `doc/nexttoonz_known_issues.md`. A leak that is not listed fails
the test that hit it. Fix a new leak, or record it as a known issue before
adding an entry. One entry is by test name: the three tests that call
`TVectorImage::removeStroke()` (known issue 10); a new test that calls it
needs to be added there.

Leak detection does not work with Apple's clang; on macOS, `leaks --atExit
-- ./nexttoonz_core_tests` (with `MallocStackLogging=1` for stacks) gives a
similar report.

ThreadSanitizer runs on the core tests of the build without Qt (they include
the vector images, styles and pli files since step 8d of
doc/nexttoonz_core_noqt.md, and `VectorWithoutQt.PliFilesAreDrawnTheSameInEightThreads`
reads and draws them in eight threads at once). On macOS:

```
cmake --preset noqt-tsan             # from the repository root: Debug, -fsanitize=thread, without Qt, Skia
ninja -C build/noqt-tsan nexttoonz_core_tests
TSAN_OPTIONS=halt_on_error=1 ./build/noqt-tsan/toonz/sources/tests/nexttoonz_core_tests
```

It reports nothing; any report is a new race (known issue 33 lists the ones
it found and that were fixed). The checksums of the vector tests are the
same in this Debug build.

The build with Qt has a ThreadSanitizer variant too, for the threading of
step 9 (doc/nexttoonz_core_noqt.md, 8.18): the core and toonzlib tests, and
tcomposer rendering scenes in several threads. It lives in the checkout's
`build/tsan-qt` (doc/nexttoonz_layout.md, 4.8). Configure it with the
options of the ordinary build plus the sanitizer:

```
cmake -S . -B build/tsan-qt -G Ninja \
    -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DCMAKE_CXX_FLAGS="-DGL_SILENCE_DEPRECATION -fsanitize=thread -g" \
    -DCMAKE_C_FLAGS="-fsanitize=thread -g" \
    -DCMAKE_EXE_LINKER_FLAGS=-fsanitize=thread \
    -DCMAKE_SHARED_LINKER_FLAGS=-fsanitize=thread \
    -DCMAKE_MODULE_LINKER_FLAGS=-fsanitize=thread \
    <the -D options of the ordinary build: Qt, OpenCV, Boost, Skia>
ninja -C build/tsan-qt tcomposer nexttoonz_core_tests nexttoonz_toonzlib_tests \
    nexttoonz_thread_tests
SUPP=$PWD/tests/tsan_qt.supp
TSAN_OPTIONS="halt_on_error=1 suppressions=$SUPP" ./build/tsan-qt/toonz/sources/tests/nexttoonz_core_tests
TSAN_OPTIONS="halt_on_error=1 suppressions=$SUPP" ./build/tsan-qt/toonz/sources/tests/unit/thread/nexttoonz_thread_tests
(cd build/tsan-qt/toonz/sources/tests/unit/toonzlib && TSAN_OPTIONS="halt_on_error=1 suppressions=$SUPP" ./nexttoonz_toonzlib_tests)
```

The test binaries report nothing. tcomposer is not in an application bundle
here and loads its libraries from beside itself (`@executable_path`): copy it
and the build's `*.dylib` into one folder first (run from the build folder
it cannot find them, and dyld aborts).

On macOS, ThreadSanitizer ends a run that reported anything with `abort()`
(`abort_on_error=1` is its default there, unlike Linux), and every abort
leaves a crash report in `~/Library/Logs/DiagnosticReports` and may put up
the crash dialog: one pass over the reference scenes left 28 of them. So
always pass `abort_on_error=0` (and `exitcode=0` if a script should not
treat the reports as failures), with `log_path=<dir>/tsan` to keep each
process's reports in a file instead of on standard error:

```
TSAN_OPTIONS="halt_on_error=0 abort_on_error=0 exitcode=0 log_path=/tmp/tsan" \
    <folder>/tcomposer <scene>.tnz -o <out>.png -nthreads 8 -TOONZROOT <stuff>
```

On macOS a ThreadSanitizer run can also hang in the sanitizer's own
runtime: every thread waits on an `os_unfair_lock` inside `__tsan::SlotLock`
or the internal allocator, and the runtime's background thread spins in
`ScopedErrorReportLock::Lock()`. It was seen in 2 of 20 renders of
`toonz_raster_basic` with `-nthreads 8` (step 10c of
doc/nexttoonz_core_noqt.md); the same render never hangs without the
sanitizer. Give each run a timeout (`AB_TIMEOUT` of the A/B tool), take a
`sample <pid>` of a run that hangs, and run it again; a hang whose stacks
are in our own locks instead is a real deadlock.

ThreadSanitizer does not see the locking of Qt, which is not instrumented:
data under a `QMutex` or handed over through `QWaitCondition` or `QThread`
shows up as races that are probably not (section 8.19 of
doc/nexttoonz_core_noqt.md). Data under `TThread::Mutex` or a C++ library
lock is seen correctly.

Pass `suppressions=<checkout>/tests/tsan_qt.supp` too. It
holds what is Qt's own synchronization only (a queued signal's arguments,
copied by the emitting thread and read by the receiving one), each with a
comment; a race in our code is fixed or recorded as a known issue, never
suppressed. With it the thread tests report nothing; renders still report
old races in the render code (known issues 38 to 43), and anything else is
new.

## Checksum tables of the vector tests

`unit/tnzcore/test_vector_noqt.cpp` compares what it computes, writes and draws
with checksums in `unit/tnzcore/test_vector_noqt_hashes_<table>.inc`:

| table | holds |
|---|---|
| `common` | the structure of the vector data (integers only), the same everywhere |
| `macos` | macOS x86_64 and the iPad simulator on an Intel Mac |
| `macos_arm64` | macOS arm64 |
| `linux` | Linux with the Skia of vcpkg |

The pictures depend on the platform's Skia and the exact coordinates on the
processor, so they are per table; a platform without a table skips the
test. `NEXTTOONZ_PRINT_HASHES=1` prints every checksum in the tables' format
to standard output (the build with Qt prints them all); with
`NEXTTOONZ_HASHES_FILE=<file>` each test also adds its checksums to that
file, which the macOS workflow keeps as an artifact when a test fails, so a
new platform's table can come from CI. The tables are protected fixtures:
a commit that changes them needs `Fixtures-Update:` (see above).

## Regenerating the reference project

```
cd build/dev
ninja nexttoonz_gen_fixtures
./bin/nexttoonz_gen_fixtures ../../stuff ../../tests/fixtures/reference_project
```

The generator deletes and recreates the project folder. The result is not
byte for byte the same from one run to the next: the order of the terminal
fxs and of the cast in some scenes, and the bytes of the mesh, change. When
adding a scene, add only its own files and leave the others as they were
("Updating them on purpose" under "Protected fixtures"). It works on a scratch copy of `stuff/`; the `TOONZROOT not
set` messages it prints come from `TEnv` looking for an installed
configuration and are harmless.

Scenes in the reference project (320x180). The first twelve are 8 frames
each:

| Scene | Covers |
|---|---|
| `vector_basic` | pli level, region fill, stroke rendering, per-frame images |
| `toonz_raster_basic` | tlv level, ink and paint, tone ramp |
| `raster_png_basic` | full-colour png level, premultiplied compositing |
| `pegbar_hierarchy` | pegbar parenting, keyframe interpolation, camera zoom |
| `fx_blur_over_colorcard` | zerary fx column, fx inserted in the dag |
| `subxsheet` | child level, nested xsheet, frame offsets |
| `checkerboard_camera` | asset-free generator fx, camera pan and rotation |
| `sound_column` | sound column (wav loaded via `ToonzScene::loadLevel`) next to a vector level |
| `particles_basic` | particlesFx zerary column with the default sprite (needs GL), over a colour card |
| `fx_gallery_cpu` | fx chains: linearGradientFx background, glowFx then inoBlurFx, radialBlurFx |
| `shader_fx` | GLSL shader fx (`sunflare.xml` from `stuff/library/shaders`) with an animated parameter |
| `plastic_basic` | mesh level from `buildMesh`, mesh column parenting, animated plastic skeleton, PlasticDeformerFx |

Those twelve scenes each isolate one feature with a simple drawing. The
scenes below do the opposite: they pack many independent features into
every frame, so that a regression anywhere shows up somewhere.

| Scene | Frames | Covers |
|---|---|---|
| `fx_sweep_base_a`, `fx_sweep_std_a`..`e`, `fx_sweep_ino_a`..`c`, `fx_sweep_iwa_a`..`b` | up to 16 each | every registered fx that renders on the CPU, by family, one per frame, applied to the test cards |
| `fx_sweep_font_a` | 2 | the fxs that draw text (system fonts) |
| `fx_sweep_rand_a` | 2 | the fxs that take random numbers (from the C library's `rand()` until known issue 18a; from generators of their own since, the same on every platform and with any number of threads) |
| `fx_sweep_gpu_a` | 5 | GLSL shader fxs without inputs |
| `fx_sweep_gpuin_a` | 4 | GLSL shader fxs with inputs (on macOS, without transform feedback, known issue 15) |
| `vector_styles` | 7 | every registered colour style class, eight per frame, on a stroke and a region |
| `vector_cmapped_fx` | 4 | vector levels under the fxs that work on palette indices (palette filter on lines, palette filter on areas deleting every line, calligraphic, outBorder): the renderer converts each vector frame to a Toonz raster image first (`ToonzImageUtils::vectorToToonzImage`) |
| `animated_palette_tlv_aa`, `animated_palette_tlv`, `animated_palette_pli` | 8 each | an animated palette (known issue 41): one style keyed to a different colour on every frame fills the same shape, on a tlv level with antialias softness 1, the same without it, and a pli level; every frame must show its own keyframe's colour, with any number of render threads |
| `animated_palette_pli_cmapped` | 8 | the same animated palette on a vector level under a palette filter on lines, which turns the frame into a Toonz raster image first and keeps the level's palette (known issue 49) |
| `texture_sequence_tlv` | 8 | a Toonz raster level whose palette has no animation, filled with a texture style whose texture is an image sequence (`extras/texture_seq..png`, one colour per frame); frame f must show texture frame f with any number of render threads (known issue 48) |
| `output_stretch`, `output_stereo`, `output_opaque` | 4 each | the output settings the application and tcomposer treated differently (known issue 104, fixed for the first two): a time stretch over part of the scene, the two eyes of a stereoscopic render, a movie type without an alpha channel over a translucent background. No goldens: `unit/engine/test_application_render.cpp` pins what each of the two renders |
| `stage_showcase` | 12 | keyframe interpolation types, rotation, non-uniform scale, shear, a two-level pegbar hierarchy, a motion path, stacking order, column opacity, colour filter and visibility, cell timing |

`fx_sweep_font_*`, `fx_sweep_gpu_*` and `vector_styles` depend on the
system's fonts or OpenGL driver (known issue 18), so they are compared on
Linux only, where the goldens come from. `fx_sweep_gpuin_*` is rendered
everywhere, but elsewhere than on Linux only checked to be rendered
(`run_golden.py --rendered-only`): the pixels are the driver's too. The
other scenes are compared on every platform.

### What `stage_showcase` should look like

Every column carries one marker drawing and is named after what it
exercises. Column 1 is the colour card behind everything.

| Column | Where | What to expect over the 12 frames |
|---|---|---|
| `y_linear`, `y_speed`, `y_ease`, `y_ease_pct`, `y_expo`, `y_expr`, `y_const` | row of seven dots on the left | all rise from the same height to the same height, each along its own interpolation; `y_const` stays put until the last frame |
| `rot_scale` | first flag, top middle | turns 300 degrees while getting wider and flatter |
| `shear` | second flag, top middle | slants to 45 degrees |
| `on_peg1`, `on_peg2` | square and small dot, upper right | the square turns with `Peg1`; the dot orbits `Peg2`, a child of `Peg1` that turns the other way |
| `path_aim` | flag, lower left | follows a sine-shaped motion path, pointing along it |
| `so_5`, `so_2_to_8` | square and large dot, bottom middle | the dot is behind the square for frames 1 to 6 and in front of it from frame 7 |
| `opacity_110` | top square of three, bottom right of centre | half transparent (110 of 255) |
| `filter_red` | middle square of three | tinted by the column's red colour filter |
| `no_render` | bottom square of three, twice the size | **missing from every render**: the column's render toggle is off, so it shows in the camera stand view only |
| `timing` | tally marks, far right | one to four bars on twos, nothing on frames 9 and 10, then three and two bars |

### Looking at a scene in NextToonz

Open a copy, not the fixtures themselves, so that saving cannot change
them, and give the app a copy of `stuff/` so it leaves any installed
configuration alone:

```
cp -R stuff /tmp/review/stuff
cp -R tests/fixtures/reference_project /tmp/review/reference_project
NextToonz -TOONZROOT /tmp/review/stuff /tmp/review/reference_project/scenes/stage_showcase.tnz
```

On macOS start it with `tools/sandbox/run_app.py` instead, which gives it
a copy of `stuff/` and a home of its own and keeps it away from the
settings in use (`tools/README.md`):
`tools/sandbox/run_app.py -- build/dev/toonz/sources/toonz/NextToonz.app/Contents/MacOS/NextToonz /tmp/review/reference_project/scenes/stage_showcase.tnz`.
When asked which project to use, choose "Change Project".

The viewer starts in the camera stand view, which draws the source
drawings only. Fxs, column opacity, colour filters and render toggles
take effect in the preview (the eye button in the viewer's title bar),
and that is what the goldens hold. The preview is rendered at the camera
resolution of 320x180, so it looks coarse when the viewer zooms in; the
camera stand view draws vectors at screen resolution and does not.

The sweeps are built from the fx registry (`TFx::listFxs`), so a new fx
gets a frame the next time the project is regenerated. Their inputs are
four test cards in `drawings/`:

- `card_main`: hue, luminance and alpha ramps, hard-edged primaries, a
  1 px grid, a half-transparent overlap, speckles, a 1 px checker, fine
  lines, a soft blob and a thin ring;
- `card_back`: the second input of two-input fxs (Back, Down, Source2);
- `card_ref`: the reference input (Reference, Matte, Depth, Flow, ...);
- `card_tz`: an ink-and-paint (Toonz raster) drawing for the fxs that work
  on palette indexes.

Most fxs run with their default parameters. The ones whose defaults leave
the input unchanged are listed with the parameters they get in
`sweepSetups()` in the generator. `extras/fx_sweep.txt` maps every output
frame to its fx and inputs and lists the fxs that are not swept, with the
reason; `extras/vector_styles.txt` does the same for the style cells.

`golden/contact_sheet.py` lays the frames of the sweeps out as labelled
sheets and flags frames that are blank, flat or the same as an input:

```
python3 ../../tests/golden/contact_sheet.py \
    --project ../../tests/fixtures/reference_project \
    --renders ../../tests/golden/expected --out ./sheets
```

Not covered yet: `externalPaletteFx` (needs a palette column),
`iwa_TiledParticlesFx` (needs its texture on earlier frames),
`iwa_MotionFlowFx` (renders flat: it does not see its column's motion in
the sweep), mask columns, depth and stereoscopic cameras, palette
animation, raster formats other than png and tlv, and output settings
(16-bit, shrink, resampling quality).

Things to know about the generator and the scene files:

- The generator needs no display or OpenGL. It reads
  `stuff/library/shaders` through `loadShaderInterfaces()` so shader fx
  can be instantiated, writes its WAV fixture byte by byte and registers a
  minimal WAV reader because it does not link the sound library, and builds
  the plastic meshing mask on the CPU because every vector rasteriser in
  the codebase still goes through `TOfflineGL`.
- `.tnz` output is not byte-deterministic: fx sets, terminal sets and cast
  folders are serialised in pointer order, so a regenerated scene can have
  lines reordered while describing the same graph. Compare renders, not
  bytes, until the Phase 2 persistence work orders them by id.
- `PlasticDeformer` drops a skeleton handle that lies exactly on a mesh
  edge (`TTextureMesh::faceContains` uses closed sign tests); the generator
  keeps joints off edges and throws if a joint is outside every face.
