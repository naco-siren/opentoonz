// The application's setup (initToonzEnv() and main() in toonz/main.cpp,
// TApp::init()), in its order, without its windows.

#include "program_setup.h"

#include "engine/ntengine.h"

#include "colorfx.h"
#include "tcolorstyles.h"
#include "tenv.h"
#include "tfiletype.h"
#include "tiio_std.h"
#include "timagecache.h"
#include "tnzimage.h"
#include "tnzsound.h"
#include "tpalette.h"
#include "traster.h"
#include "trasterimage.h"
#include "tsystem.h"
#include "tthread.h"
#include "tthreadmessage.h"
#include "tunit.h"
#include "tvectorbrushstyle.h"

#include "toonz/imagestyles.h"
#include "toonz/preferences.h"
#include "toonz/toonzfolders.h"
#include "toonz/tproject.h"

#ifdef NEXTTOONZ_WITH_QT
#include "stdfx/shaderfx.h"
#else
#include "stdfx/fxplaceholder.h"
#include "stdfx/shaderprograms.h"
#include "tgcddispatcher.h"
#endif

#include <clocale>
#include <cstdio>

DV_IMPORT_API void initStdFx();

namespace engine_test {
namespace {

ProgramSetup g_setup;

// getCurrentCameraSize() of tapp.cpp
double cameraSize() { return 16; }

nt::Status tryCreate(const nt::EngineConfig &config) {
  nt::Status status;
  if (nt::Engine *engine = nt::Engine::create(config, &status)) {
    fprintf(stderr, "program_setup: an engine where none was expected\n");
    delete engine;
  }
  return status;
}

}  // namespace

const ProgramSetup &programSetup() { return g_setup; }

nt::Engine *setUpAsTheApplication(const char *program,
                                  const std::string &stuff,
                                  nt::LogFunction log, nt::Status *status) {
  nt::EngineConfig config;
  config.log             = log;
  config.setup           = nt::EngineSetup::byProgram;
  g_setup.beforeAnything = tryCreate(config);

  // main()
  setlocale(LC_NUMERIC, "C");
  TEnv::setApplicationFileName(program);
  TSystem::hasMainLoop(true);

  // initToonzEnv()
  TEnv::setRootVarName("TOONZROOT");
  TEnv::setSystemVarPrefix("TOONZ");
  TEnv::setArgPathValue("TOONZROOT", stuff);
  TEnv::initUserStuffDir();
  Tiio::defineStd();
  initImageIo();
  initSoundIo();
  initStdFx();
#ifdef NEXTTOONZ_WITH_QT
  initStdFxGl();
#endif
  initColorFx();
  TFilePath library = ToonzFolder::getLibraryFolder();
  TRasterImagePatternStrokeStyle::setRootDir(library);
  TVectorImagePatternStrokeStyle::setRootDir(library);
  TVectorBrushStyle::setRootDir(library);
  TPalette::setRootDir(library);
  TImageStyle::setLibraryDir(library);
  for (const TFilePath &root : ToonzFolder::getProjectsFolders())
    TProjectManager::instance()->addProjectsRoot(root);
  TFilePath cacheDir = ToonzFolder::getCacheRootFolder();
  if (cacheDir.isEmpty()) cacheDir = TEnv::getStuffDir() + "cache";
  TImageCache::instance()->setRootDir(cacheDir);

  // main() and TApp::init()
  Preferences::instance();
  TMeasureManager::instance()->addCameraMeasures(cameraSize);
  g_setup.beforeThreads = tryCreate(config);
#if !defined(NEXTTOONZ_WITH_QT) && defined(__APPLE__)
  TThread::setMainThreadDispatcher(TThread::gcdMainThreadDispatcher());
#endif
  TThread::init();
#ifdef NEXTTOONZ_WITH_QT
  installShaderFxs(library + TFilePath("shaders"));
#else
  FxPlaceholders::install();
  loadShaderInterfaces(library + TFilePath("shaders"));
#endif

  // the marks: a format nobody reads here that is unknown again, and brushes
  // from another folder
  TFileType::declare("rgb", TFileType::UNKNOW_FILE);
  TVectorBrushStyle::setRootDir(library + "elsewhere");
  g_setup.brushes = TVectorBrushStyle::getRootDir();
  g_setup.zdepth  = TMeasureManager::instance()->get("zdepth");
  TThread::setDispatcherInstaller([] { ++g_setup.threadInits; });

  // what it refuses, now that nothing is missing
  nt::EngineConfig other = config;
  other.installFxs       = [](void *) {};
  g_setup.withAHook      = tryCreate(other);
  const char *paths[]    = {"TOONZROOT", stuff.c_str(), nullptr};
  other                  = config;
  other.systemPaths      = paths;
  g_setup.withPaths      = tryCreate(other);
  other                  = config;
  other.use              = nt::EngineUse::levels;
  g_setup.forLevels      = tryCreate(other);

  return nt::Engine::create(config, status);
}

bool deleteTheProgramsEngine(nt::Engine *engine) {
  const std::string id = "the program's";
  TRaster32P ras(4, 4);
  ras->fill(TPixel32::Red);
  TImageCache::instance()->add(id, TRasterImageP(ras));
  delete engine;
  const bool kept = TImageCache::instance()->isCached(id);
  if (!kept)
    fprintf(stderr, "the engine cleared the program's image cache\n");
  TImageCache::instance()->clear(true);
  return kept;
}

}  // namespace engine_test
