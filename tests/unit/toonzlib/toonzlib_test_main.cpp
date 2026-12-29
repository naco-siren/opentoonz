// main() and the global environment of nexttoonz_toonzlib_tests.
//
// The libraries are initialised the same way as in
// tests/fixtures/gen_reference_project.cpp: a QCoreApplication, a scratch
// copy of stuff/ used as TOONZROOT (Preferences and the project manager
// write into it), the standard image readers/writers and the standard fx.
//
// ctest runs every test in its own process (gtest_discover_tests), so the
// set-up below runs once per test there; keep it cheap.

// nexttoonz_plugin_tests (step 21f): as the fx tests, with a QApplication
// for the widgets
#ifdef NEXTTOONZ_PLUGIN_TESTS
#define NEXTTOONZ_FX_TESTS
#endif
// nexttoonz_script_tests (step 19a) and nexttoonz_fx_tests (step 19c)
// render with stdfx loaded: a QGuiApplication, and the thread pool
#if defined(NEXTTOONZ_SCRIPT_TESTS) || defined(NEXTTOONZ_FX_TESTS)
#define NEXTTOONZ_RENDERING_GUI_TESTS 1
#endif

#include "tnzqt.h"
#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "tenv.h"
#include "tsystem.h"
#include "tthread.h"
#include "tfilepath.h"
#include "tiio_std.h"
#include "tnzimage.h"
#include "ffmpegio.h"
#include "colorfx.h"
#include "tglview.h"
#ifdef NEXTTOONZ_TOONZLIB_GL_TESTS
#include "toonz/toonzglview.h"
#ifdef __linux__
#include <GL/glut.h>
#endif
#endif
#ifdef NEXTTOONZ_FX_TESTS
// stdfx without the desktop's GPU fxs (tnzstdfxgl, step 19e): they load as
// placeholders, as in the programs without them
#include "stdfx/fxplaceholder.h"
#else
#include "stdfx/shaderfx.h"
#endif
#include "tpalette.h"
#include "tsimplecolorstyles.h"
#include "tvectorbrushstyle.h"
#include "toonz/imagestyles.h"
#include "toonz/preferences.h"
#include "toonz/tproject.h"

#include <QCoreApplication>
#if defined(NEXTTOONZ_TOONZLIB_GL_TESTS) || \
    defined(NEXTTOONZ_TOONZLIB_TEXT_TESTS) || defined(NEXTTOONZ_RENDERING_GUI_TESTS)
#include <QGuiApplication>
#include <QOpenGLContext>
#endif
#if defined(NEXTTOONZ_PLUGIN_TESTS) || defined(NEXTTOONZ_TOOLS_GL_TESTS)
#include <QApplication>
#endif
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStringList>
#include <QTemporaryDir>

#include <cstdio>
#include <cstdlib>
#include <string>

DV_IMPORT_API void initStdFx();

#if defined(NEXTTOONZ_TOOLS_GL_TESTS) && defined(__APPLE__)
void useDarkAppearance();  // tests/unit/tnztools_gl/dark_appearance.mm
#endif

namespace {

// Process-wide scratch directory; created in main() before the tests run
// and removed when main() returns.
QTemporaryDir *g_scratchRoot = nullptr;
std::string g_argv0;

TFilePath scratchRoot() {
  return TFilePath(g_scratchRoot->path().toStdWString());
}

// Copies stuff/ into the scratch directory, minus read-only assets none of
// these tests use: doc/ and library/ except library/shaders/ (brushes,
// textures, particles... are ~26 MB of the ~29 MB). Copying everything made
// every ctest process (one per test) spend ~2.5 s in set-up. Add a folder
// back here if a test starts to need it.
void copyStuff(const TFilePath &dst, const TFilePath &src) {
  static const QStringList kSkipped = {"doc", "library"};
  TSystem::mkDir(dst);
  QDir srcDir(QString::fromStdWString(src.getWideString()));
  const QFileInfoList entries =
      srcDir.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot);
  for (const QFileInfo &fi : entries) {
    if (kSkipped.contains(fi.fileName())) continue;
    const TFilePath to = dst + TFilePath(fi.fileName().toStdWString());
    if (fi.isDir())
      TSystem::copyDir(to, TFilePath(fi.filePath().toStdWString()));
    else
      QFile::copy(fi.filePath(), QString::fromStdWString(to.getWideString()));
  }
  // Shader fx interfaces (see loadShaderInterfaces() below).
  TSystem::mkDir(dst + "library");
  TSystem::copyDir(dst + "library" + "shaders", src + "library" + "shaders");
}

class ToonzlibEnvironment final : public ::testing::Environment {
public:
  void SetUp() override {
    ASSERT_NE(g_scratchRoot, nullptr);
    ASSERT_TRUE(g_scratchRoot->isValid());

    const TFilePath stuffSource(
        QString::fromUtf8(NEXTTOONZ_STUFF_DIR).toStdWString());
    ASSERT_TRUE(TFileStatus(stuffSource).doesExist())
        << "stuff dir not found: " << NEXTTOONZ_STUFF_DIR;
    ASSERT_TRUE(TFileStatus(nexttoonz_test::fixtureProjectFile()).doesExist())
        << "reference project not found: " << NEXTTOONZ_FIXTURE_DIR;

    const TFilePath stuff = scratchRoot() + "stuff";
    copyStuff(stuff, stuffSource);

    TEnv::setRootVarName("TOONZROOT");
    TEnv::setSystemVarPrefix("TOONZ");
    TEnv::setApplicationFileName(g_argv0.c_str());
    TEnv::setStuffDir(stuff);

    Tiio::defineStd();
    initImageIo();
    // the sprite sheet, as the desktop hosts register it (step 14d)
    initSpriteSheetIo();
    initStdFx();
    initColorFx();
    // As tcomposer does.
    TGLView::install();
#ifdef NEXTTOONZ_TOONZLIB_GL_TESTS
    // toonzlib's OpenGL (step 17.1d), as tcomposer; the toonzlib tests leave
    // it out: they are toonzlib without OpenGL (test_without_opengl.cpp)
    ToonzGlView::install();
#endif
#ifdef NEXTTOONZ_FX_TESTS
    FxPlaceholders::install();
#else
    // the GPU fxs (tnzstdfxgl, out of stdfx since step 19e), as the desktop
    // programs; shader fx are declared from their interface files, as
    // tcomposer and the generator do; scenes/shader_fx.tnz cannot be loaded
    // otherwise.
    initStdFxGl();
    loadShaderInterfaces(stuff + "library" + "shaders");
#endif
    Preferences::instance();
#ifdef NEXTTOONZ_RENDERING_GUI_TESTS
    // they render (TRenderer, the thread pool): as the application
    TThread::init();
#endif
    // Colour styles that draw with an asset (pattern strokes, vector
    // brushes, textures) look it up under the library, as in tcomposer. The
    // scratch copy only has the shaders, so read the assets from the source
    // tree; nothing writes there.
    const TFilePath library = stuffSource + "library";
    TRasterImagePatternStrokeStyle::setRootDir(library);
    TVectorImagePatternStrokeStyle::setRootDir(library);
    TVectorBrushStyle::setRootDir(library);
    TPalette::setRootDir(library);
    TImageStyle::setLibraryDir(library);

    // Make the reference project the current project, as the generator
    // does. Scenes find their own project through scenes.xml anyway; this
    // matters for scenes created from scratch (initializeScene).
    TProjectManager *pm = TProjectManager::instance();
    pm->addProjectsRoot(nexttoonz_test::fixtureProjectDir().getParentDir());
    pm->setCurrentProjectPath(nexttoonz_test::fixtureProjectFile());
  }
};

}  // namespace

namespace nexttoonz_test {

TFilePath fixtureProjectDir() {
  return TFilePath(
      QDir::cleanPath(QString::fromUtf8(NEXTTOONZ_FIXTURE_DIR)).toStdWString());
}

TFilePath fixturePath(const std::string &relativePath) {
  return fixtureProjectDir() + TFilePath(relativePath);
}

TFilePath fixtureProjectFile() {
  return fixtureProjectDir() + "reference_project_otprj.xml";
}

TFilePath makeScratchDir(const std::string &name) {
  TFilePath dir = scratchRoot() + "work" + name;
  if (TFileStatus(dir).doesExist()) TSystem::rmDirTree(dir);
  TSystem::mkDir(dir);
  return dir;
}

TFilePath copyFixtureProject(const std::string &scratchName) {
  // Keep the folder name: TProjectManager looks for
  // <folder>/<folder>_otprj.xml.
  TFilePath project = makeScratchDir(scratchName) + "reference_project";
  TSystem::copyDir(project, fixtureProjectDir());
  return project;
}

void expectPinnedText(const std::string &dir, const std::string &name,
                      const std::string &text) {
  const QString folder =
      QString::fromUtf8(NEXTTOONZ_TOONZLIB_DATA_DIR) + "/" +
      QString::fromStdString(dir);
  const QString path = folder + "/" + QString::fromStdString(name) + ".txt";
  if (qEnvironmentVariableIsSet("NEXTTOONZ_PINNED_WRITE")) {
    QDir().mkpath(folder);
    QFile f(path);
    ASSERT_TRUE(f.open(QIODevice::WriteOnly)) << path.toStdString();
    f.write(text.data(), qint64(text.size()));
    return;
  }
  QFile f(path);
  ASSERT_TRUE(f.open(QIODevice::ReadOnly)) << path.toStdString();
  const QByteArray pinned = f.readAll();
  EXPECT_EQ(text, std::string(pinned.constData(), size_t(pinned.size())))
      << dir << "/" << name;
}

}  // namespace nexttoonz_test

int main(int argc, char **argv) {
  TnzQt::installServices();
#if !defined(NEXTTOONZ_TOONZLIB_GL_TESTS) && \
    !defined(NEXTTOONZ_TOONZLIB_TEXT_TESTS) && \
    !defined(NEXTTOONZ_RENDERING_GUI_TESTS)
  // test_preferences_ini.cpp runs this binary again as its probe
  if (argc > 1 && std::string(argv[1]) == "--preferences-probe") {
    QCoreApplication app(argc, argv);
    return nexttoonz_test::runPreferencesProbe(argc, argv);
  }
  ::testing::InitGoogleTest(&argc, argv);
  QCoreApplication app(argc, argv);
#elif defined(NEXTTOONZ_TOONZLIB_TEXT_TESTS) || defined(NEXTTOONZ_RENDERING_GUI_TESTS)
  // nexttoonz_toonzlib_text_tests (tests/unit/toonzlib_text, step 18a),
  // nexttoonz_script_tests (tests/unit/script, step 19a) and nexttoonz_fx_tests
  // (tests/unit/fx, step 19c): the same environment
  // with a QGuiApplication, for fonts and the shader fxs a render starts,
  // on Qt's offscreen platform unless told otherwise (no window system: CI
  // runs these)
  ::testing::InitGoogleTest(&argc, argv);
  if (::testing::GTEST_FLAG(list_tests)) return RUN_ALL_TESTS();
  qputenv("QT_MAC_DISABLE_FOREGROUND_APPLICATION_TRANSFORM", "1");
#ifdef NEXTTOONZ_RENDERING_GUI_TESTS
  // a render starts the shader fxs' OpenGL context, which the
  // offscreen platform has on Linux and not on macOS: there the default
  // platform, as the engine tests
#ifdef __linux__
  if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM"))
    qputenv("QT_QPA_PLATFORM", "offscreen");
#endif
#else
  if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM"))
    qputenv("QT_QPA_PLATFORM", "offscreen");
#endif
#ifdef NEXTTOONZ_PLUGIN_TESTS
  QApplication app(argc, argv);
#else
  QGuiApplication app(argc, argv);
#endif
#ifdef NEXTTOONZ_RENDERING_GUI_TESTS
  // the object the shader fxs' context hangs from (shaderfx.cpp), as
  // tcomposer and the engine make it
  QObject *mainScope = new QObject(&app);
  mainScope->setObjectName("mainScope");
#endif
#else
  // nexttoonz_toonzlib_gl_tests (tests/unit/toonzlib_gl, step 17.1a): the same
  // environment with a QGuiApplication, for OpenGL contexts. Listing the
  // tests (which the build does) needs no window system; on macOS the
  // variable keeps the test out of the Dock. nexttoonz_tools_gl_tests
  // (tests/unit/tnztools_gl) with a QApplication.
  ::testing::InitGoogleTest(&argc, argv);
  if (::testing::GTEST_FLAG(list_tests)) return RUN_ALL_TESTS();
  qputenv("QT_MAC_DISABLE_FOREGROUND_APPLICATION_TRANSFORM", "1");
#ifdef NEXTTOONZ_TOOLS_GL_TESTS
  QApplication app(argc, argv);
#ifdef __APPLE__
  useDarkAppearance();
#endif
#else
  QGuiApplication app(argc, argv);
#endif
  // as the programs do: the object the shader fxs' context hangs from
  // (shaderfx.cpp), and GLUT, whose letters freeglut draws only after this
  QObject *mainScope = new QObject(&app);
  mainScope->setObjectName("mainScope");
#ifdef __linux__
  glutInit(&argc, argv);
#endif
  {
    QOpenGLContext context;
    if (!context.create()) {
      std::fprintf(stderr,
                   "No OpenGL context on this Qt platform. These tests need "
                   "a window system; on Linux run them under xvfb-run with "
                   "QT_QPA_PLATFORM=xcb.\n");
      return 1;
    }
  }
#endif

  QTemporaryDir scratch(QDir::tempPath() + "/nexttoonz_toonzlib_tests-XXXXXX");
  g_scratchRoot = &scratch;
  g_argv0       = argv[0];

  ::testing::AddGlobalTestEnvironment(new ToonzlibEnvironment);
  const int result = RUN_ALL_TESTS();

#ifdef NEXTTOONZ_TOOLS_GL_TESTS
  // Not through the end of the globals: a worker that ends after Qt's crashes,
  // and TThread::shutdown(), which waits for them, runs what tools have queued
  // for scenes that are gone.
  scratch.remove();
  std::fflush(nullptr);
  std::_Exit(result);
#endif
  g_scratchRoot = nullptr;
  return result;
}
