// The engine's setup and its scenes (step 11b of doc/nexttoonz_core_noqt.md).
// What create() does is what tcomposer's main() did before the render,
// in the same order, without what belongs to the shell (the command line,
// the render farm, -tmsg, tcomposer.log, the out-of-memory exit). For
// EngineUse::levels (step 11.1b) it is what tconverter's main() did, and
// the colour styles' registries besides.

#include "engine/ntengine.h"
#include "engine/ntrenderjob.h"
#include "engine/ntscene.h"
#include "ntengine_p.h"

#include "tconvert.h"
#include "tenv.h"
#include "texception.h"
#include "tfilepath.h"
#include "tfilepath_io.h"
#include "tfiletype.h"
#include "timagecache.h"
#include "tiio_std.h"
#include "tnzimage.h"
#include "tnzsound.h"
#include "tpalette.h"
#include "trasterfx.h"
#include "tsimplecolorstyles.h"
#include "tsystem.h"
#include "tthread.h"
#include "tthreadmessage.h"
#include "tunit.h"
#include "tvectorbrushstyle.h"

#include "colorfx.h"
#include "toutputproperties.h"
#include "toonz/filepathproperties.h"
#include "toonz/imagestyles.h"
#include "toonz/levelproperties.h"
#include "toonz/levelset.h"
#include "toonz/txshsimplelevel.h"
#include "toonz/preferences.h"
#include "toonz/sceneproperties.h"
#include "toonz/tcamera.h"
#include "toonz/toonzfolders.h"
#include "toonz/toonzscene.h"
#include "toonz/tproject.h"

#include <clocale>
#include <exception>
#include <stdexcept>
#include <memory>
#include <string>
#include <vector>

DV_IMPORT_API void initStdFx();

namespace nt {

namespace detail {

namespace {
double g_cameraSize          = 0;
ToonzScene *g_currentScene   = nullptr;
double cameraSize() { return g_cameraSize; }
}  // namespace

void report(Status *status, Code code, const std::string &message) {
  if (status) *status = Status(code, message.c_str());
}

void log(const EngineConfig &config, LogLevel level,
         const std::string &message) {
  if (config.log) config.log(config.logContext, level, message.c_str());
}

TFilePath fromUtf8(const char *path) { return TFilePath(::to_wstring(path)); }

std::string toUtf8(const TFilePath &path) {
  return ::to_string(path.getWideString());
}

void setCameraSize(double size) { g_cameraSize = size; }

void setCurrentScene(ToonzScene *scene) {
  g_currentScene = scene;
  TImageStyle::setCurrentScene(scene);
}

ToonzScene *currentScene() { return g_currentScene; }

}  // namespace detail

using namespace detail;

namespace {

bool g_created = false;

// As tcomposer: scenes older than 1.5 asked for PNG levels to be
// premultiplied, which PNG files now are on loading.
void unsetPremultiplyOptionsInPngLevels(ToonzScene *scene,
                                        const EngineConfig &config) {
  if (scene->getVersionNumber() >= VersionNumber(71, 1))  // 1.4 = 71.0
    return;
  std::string names;
  std::vector<TXshLevel *> levels;
  scene->getLevelSet()->listLevels(levels);
  for (TXshLevel *level : levels) {
    if (!level || !level->getSimpleLevel()) continue;
    TFilePath path = level->getPath();
    if (path.isEmpty() || path.getType() != "png") continue;
    LevelProperties *properties = level->getSimpleLevel()->getProperties();
    if (properties->doPremultiply()) {
      properties->setDoPremultiply(false);
      if (!names.empty()) names += ", ";
      names += ::to_string(level->getName());
    }
  }
  if (!names.empty())
    log(config, LogLevel::info,
        "The Premultiply options in the following levels are disabled, "
        "since PNG files are premultiplied on loading in the current "
        "version:" +
            names);
}

}  // namespace

//==============================================================================

namespace {

void applySystemPaths(const EngineConfig &config) {
  if (!config.systemPaths) return;
  for (const char *const *p = config.systemPaths; p[0]; p += 2) {
    if (!p[1])
      throw std::invalid_argument(std::string("the system path ") + p[0] +
                                  " is given without its folder");
    if (!TEnv::setArgPathValue(p[0], p[1]))
      log(config, LogLevel::warning,
          std::string("The qualifier ") + p[0] +
              " is not a valid key name. Skipping.");
  }
}

// Where the colour styles that draw from files find them (tcomposer's
// order).
void setLibraryFolders() {
  TFilePath library = ToonzFolder::getLibraryFolder();
  TRasterImagePatternStrokeStyle::setRootDir(library);
  TVectorImagePatternStrokeStyle::setRootDir(library);
  TVectorBrushStyle::setRootDir(library);
  TPalette::setRootDir(library);
  TImageStyle::setLibraryDir(library);
}

}  // namespace

// EngineUse::levels: tconverter's setup, in its order (no application
// object, no dispatcher, no main loop), and the registry of colorfx's
// stroke and region styles, which tconverter lacked (a level with one did
// not read: "Unknown color style id"; toonzlib's register themselves as
// the library loads). LZO for tlv levels is in the process since step 13a
// (tcodec.cpp); before, its helpers were found beside the program without
// an application object.
Engine *Engine::createForLevels(const EngineConfig &config,
                               const char *program, Status *status) {
  TEnv::setRootVarName("TOONZROOT");
  TEnv::setSystemVarPrefix("TOONZ");
  TEnv::setApplicationFileName(program);
  TEnv::initUserStuffDir();
  try {
    applySystemPaths(config);
  } catch (std::invalid_argument &e) {
    report(status, Code::invalidArgument, e.what());
    return nullptr;
  }

  Tiio::defineStd();
  TSystem::hasMainLoop(false);
  initImageIo();
  if (config.installGraphics) config.installGraphics(config.hookContext);

  initColorFx();
  setLibraryFolders();

  Imp *imp        = new Imp;
  imp->m_config   = config;
  imp->m_stuffDir = toUtf8(TEnv::getStuffDir());
  return new Engine(imp);
}

Scene::Imp::~Imp() {
  if (!m_adopted && currentScene() == m_scene) setCurrentScene(nullptr);
}

//------------------------------------------------------------------------------

Engine::Engine(Imp *imp) noexcept : m_imp(imp) {}

Engine::~Engine() {
  try {
    if (m_imp->m_config.setup == EngineSetup::byEngine)
      TImageCache::instance()->clear(true);
  } catch (...) {
  }
  delete m_imp;
}

// EngineUse::scenes: tcleanup's setup, in its order (no application object
// of its own, no dispatcher, no main loop, no fxs, no sound): the stuff
// directory (an error without it, as tcleanup's fatalError), the projects,
// the library folders, the cache folder, the image formats and the
// graphics hook; and the registry of colorfx's styles, as the levels use
// (decision of 2026-11-30: the three uses read the same levels).
Engine *Engine::createForScenes(const EngineConfig &config,
                                const char *program, Status *status) {
  TEnv::setRootVarName("TOONZROOT");
  TEnv::setSystemVarPrefix("TOONZ");
  TEnv::setApplicationFileName(program);
  TEnv::initUserStuffDir();


  TSystem::hasMainLoop(false);
  try {
    applySystemPaths(config);
  } catch (std::invalid_argument &e) {
    report(status, Code::invalidArgument, e.what());
    return nullptr;
  }

  TFilePath stuff = TEnv::getStuffDir();
  if (stuff == TFilePath()) {
    report(status, Code::environment,
           "Undefined: \"" + ::to_string(TEnv::getRootVarPath()) + "\"");
    return nullptr;
  }
  if (!TFileStatus(stuff).isDirectory()) {
    report(status, Code::environment,
           "Directory \"" + ::to_string(stuff) +
               "\" not found or not readable");
    return nullptr;
  }

  TFilePathSet projectRoots = ToonzFolder::getProjectsFolders();
  for (const TFilePath &root : projectRoots)
    TProjectManager::instance()->addProjectsRoot(root);

  setLibraryFolders();

  TFilePath cacheRoot = ToonzFolder::getCacheRootFolder();
  if (cacheRoot.isEmpty()) cacheRoot = TEnv::getStuffDir() + "cache";
  TImageCache::instance()->setRootDir(cacheRoot);

  // tcleanup's order: the formats, then the standard ones
  initImageIo();
  Tiio::defineStd();
  if (config.installGraphics) config.installGraphics(config.hookContext);

  initColorFx();

  Imp *imp        = new Imp;
  imp->m_config   = config;
  imp->m_stuffDir = toUtf8(stuff);
  return new Engine(imp);
}

// EngineSetup::byProgram: the application's main() and TApp did what
// create() does below. Each thing looked for here is one whose lack would
// otherwise show far from its cause.
Engine *Engine::createOnProgram(const EngineConfig &config, Status *status) {
  if (config.use != EngineUse::render) {
    report(status, Code::invalidArgument,
           "a program that sets the core up makes an engine for renders");
    return nullptr;
  }
  if (config.systemPaths || config.loadPlugins || config.installGraphics ||
      config.installFxs) {
    report(status, Code::invalidArgument,
           "the system paths and the hooks are for an engine that sets the "
           "core up");
    return nullptr;
  }
  auto missing = [status](const char *what) {
    report(status, Code::environment,
           std::string("the program has not set up ") + what);
    return nullptr;
  };
  const TFilePath stuff = TEnv::getStuffDir();
  if (stuff == TFilePath() || !TFileStatus(stuff).isDirectory())
    return missing("the stuff directory");
  if (TVectorBrushStyle::getRootDir().isEmpty())
    return missing("the library folders");
  if (TFileType::getInfoFromExtension("png") == TFileType::UNKNOW_FILE)
    return missing("the image formats");
  if (!TMeasureManager::instance()->get("zdepth"))
    return missing("the camera's units (addCameraMeasures())");
  if (!TThread::mainThreadDispatcher()->isMainThread()) {
    report(status, Code::environment,
           "the engine is made on the main thread");
    return nullptr;
  }
  if (!TThread::isInitialized())
    return missing("the threads (TThread::init())");

  Imp *imp        = new Imp;
  imp->m_config   = config;
  imp->m_stuffDir = toUtf8(stuff);
  return new Engine(imp);
}

Engine *Engine::create(const EngineConfig &config, Status *status) noexcept {
  if (status) *status = Status();
  if (g_created) {
    report(status, Code::invalidArgument,
           "an engine was already created in this process");
    return nullptr;
  }
  if (config.setup == EngineSetup::byProgram) {
    Engine *engine = nullptr;
    try {
      engine = createOnProgram(config, status);
    } catch (...) {
      report(status, Code::internal, "unknown exception while looking at the "
                                     "program's setup");
    }
    g_created = engine != nullptr;
    return engine;
  }
  if (config.setup != EngineSetup::byEngine) {
    report(status, Code::invalidArgument, "unknown engine setup");
    return nullptr;
  }
  g_created = true;

  try {
    const char *program = config.programPath ? config.programPath : "nexttoonz";
    if (config.use == EngineUse::levels)
      return createForLevels(config, program, status);
    if (config.use == EngineUse::scenes)
      return createForScenes(config, program, status);
    if (config.use != EngineUse::render) {
      report(status, Code::invalidArgument, "unknown engine use");
      return nullptr;
    }

    setlocale(LC_NUMERIC, "C");
    TThread::init();

    TEnv::setRootVarName("TOONZROOT");
    TEnv::setSystemVarPrefix("TOONZ");
    TEnv::setApplicationFileName(program);
    TEnv::initUserStuffDir();

    try {
      applySystemPaths(config);
    } catch (std::invalid_argument &e) {
      report(status, Code::invalidArgument, e.what());
      return nullptr;
    }

    TSystem::hasMainLoop(true);

    TFilePath stuff = TEnv::getStuffDir();
    if (stuff == TFilePath()) {
      report(status, Code::environment,
             "Undefined: \"" + ::to_string(TEnv::getRootVarPath()) + "\"");
      return nullptr;
    }
    if (!TFileStatus(stuff).isDirectory()) {
      report(status, Code::environment,
             "Directory \"" + ::to_string(stuff) +
                 "\" not found or not readable");
      return nullptr;
    }

    Preferences::instance();  // the standard (linear) units
    TMeasureManager::instance()->addCameraMeasures(detail::cameraSize);

    TFilePathSet projectRoots = ToonzFolder::getProjectsFolders();
    for (const TFilePath &root : projectRoots)
      TProjectManager::instance()->addProjectsRoot(root);

    setLibraryFolders();

    TFilePath cacheRoot = ToonzFolder::getCacheRootFolder();
    if (cacheRoot.isEmpty()) cacheRoot = TEnv::getStuffDir() + "cache";
    TImageCache::instance()->setRootDir(cacheRoot);

    if (config.loadPlugins) config.loadPlugins(config.hookContext);

    // as tcomposer did, Tiio::defineStd() twice
    Tiio::defineStd();
    initImageIo();
    Tiio::defineStd();
    initSoundIo();
    initStdFx();
    initColorFx();

    if (config.installGraphics) config.installGraphics(config.hookContext);

    // the shader fxs, the shell's (step 19e)
    try {
      if (config.installFxs) config.installFxs(config.hookContext);
    } catch (TException &e) {
      report(status, Code::environment, ::to_string(e.getMessage()));
      return nullptr;
    }

    Imp *imp        = new Imp;
    imp->m_config   = config;
    imp->m_stuffDir = toUtf8(stuff);
    return new Engine(imp);
  } catch (TException &e) {
    report(status, Code::internal, ::to_string(e.getMessage()));
  } catch (std::exception &e) {
    report(status, Code::internal, e.what());
  } catch (...) {
    report(status, Code::internal, "unknown exception while setting up");
  }
  return nullptr;
}

const char *Engine::stuffDir() const noexcept {
  return m_imp->m_stuffDir.c_str();
}

EngineUse Engine::use() const noexcept { return m_imp->m_config.use; }

//------------------------------------------------------------------------------

Scene *Engine::openScene(const char *path, Status *status,
                         SceneOpen how) noexcept {
  if (status) *status = Status();
  if (!path || !*path) {
    report(status, Code::invalidArgument, "no scene path");
    return nullptr;
  }
  const EngineConfig &config = m_imp->m_config;
  if (how == SceneOpen::fileOnly) return openSceneFile(path, status);
  if (how != SceneOpen::inProject && how != SceneOpen::noResources) {
    report(status, Code::invalidArgument, "unknown way to open a scene");
    return nullptr;
  }
  if (config.use == EngineUse::levels) {
    report(status, Code::invalidArgument,
           "a levels engine opens scenes as files only");
    return nullptr;
  }
  try {
    TFilePath fp = fromUtf8(path);
    try {
      fp = TSystem::toLocalPath(fp);
    } catch (...) {
    }
    log(config, LogLevel::info, "Loading " + fp.getName());

    auto project = TProjectManager::instance()->loadSceneProject(fp);
    if (!project) {
      log(config, LogLevel::error, "Couldn't find the project");
      report(status, Code::badInput, "Couldn't find the project");
      return nullptr;
    }
    log(config, LogLevel::info, "project: " + project->getName().getName());
    FilePathProperties *fpProp = project->getFilePathProperties();
    TFilePath::setFilePathProperties(
        fpProp->useStandard(), fpProp->acceptNonAlphabetSuffix(),
        fpProp->letterCountForSuffix(), fpProp->noSeparatorFormatAllowed());

    std::unique_ptr<ToonzScene> scene(new ToonzScene());
    if (how == SceneOpen::noResources) {
      // as tcleanup: no check that the file is there first, the scene
      // without its levels, nothing else changed
      setCurrentScene(scene.get());
      try {
        scene->loadNoResources(fp);
      } catch (...) {
        setCurrentScene(nullptr);
        TImageCache::instance()->clear(true);
        report(status, Code::badInput, "can't read " + toUtf8(fp));
        return nullptr;
      }
    } else {
      if (!TSystem::doesExistFileOrLevel(fp)) {
        report(status, Code::badInput, "scene not found: " + toUtf8(fp));
        return nullptr;
      }
      setCurrentScene(scene.get());
      try {
        scene->load(fp);
      } catch (TException &e) {
        setCurrentScene(nullptr);
        log(config, LogLevel::error, ::to_string(e.getMessage()));
        report(status, Code::badInput, ::to_string(e.getMessage()));
        return nullptr;
      } catch (...) {
        // as tcomposer: a warning, and the scene is used as it loaded
        log(config, LogLevel::warning,
            "There were problems loading the scene " + ::to_string(fp) +
                ".\n Some files may be missing.");
      }
      unsetPremultiplyOptionsInPngLevels(scene.get(), config);
      log(config, LogLevel::info, "scene loaded");

      setCameraSize(scene->getCurrentCamera()->getSize().lx);
    }

    Scene::Imp *imp     = new Scene::Imp;
    imp->m_name         = fp.getName();
    imp->m_path         = path;
    imp->m_projectName  = project->getName().getName();
    imp->m_outputPath   = toUtf8(defaultOutputPath(scene.get()));
    imp->m_scene        = scene.get();
    imp->m_ownScene     = std::move(scene);
    imp->m_config       = &m_imp->m_config;
    return new Scene(imp);
  } catch (TException &e) {
    report(status, Code::internal, ::to_string(e.getMessage()));
  } catch (std::exception &e) {
    report(status, Code::internal, e.what());
  } catch (...) {
    report(status, Code::internal, "unknown exception while opening a scene");
  }
  return nullptr;
}

// SceneOpen::fileOnly: tconverter's -s, ToonzScene::loadTnzFile() alone.
Scene *Engine::openSceneFile(const char *path, Status *status) noexcept {
  const EngineConfig &config = m_imp->m_config;
  try {
    TFilePath fp = fromUtf8(path);
    if (!TSystem::doesExistFileOrLevel(fp)) {
      report(status, Code::badInput, "scene not found: " + toUtf8(fp));
      return nullptr;
    }
    std::unique_ptr<ToonzScene> scene(new ToonzScene());
    try {
      scene->loadTnzFile(fp);
    } catch (...) {
      // as tconverter: a warning, and the scene is used as it loaded
      log(config, LogLevel::warning,
          "There were problems loading the scene " + ::to_string(fp) +
              ".\n Some files may be missing.");
    }
    Scene::Imp *imp  = new Scene::Imp;
    imp->m_name      = fp.getName();
    imp->m_path      = path;
    imp->m_scene     = scene.get();
    imp->m_ownScene  = std::move(scene);
    imp->m_config    = &m_imp->m_config;
    imp->m_fileOnly  = true;
    return new Scene(imp);
  } catch (TException &e) {
    report(status, Code::internal, ::to_string(e.getMessage()));
  } catch (std::exception &e) {
    report(status, Code::internal, e.what());
  } catch (...) {
    report(status, Code::internal, "unknown exception while opening a scene");
  }
  return nullptr;
}

//==============================================================================

Scene::Scene(Imp *imp) noexcept : m_imp(imp) {}

Scene::~Scene() { delete m_imp; }

const char *Scene::name() const noexcept { return m_imp->m_name.c_str(); }
const char *Scene::path() const noexcept { return m_imp->m_path.c_str(); }
const char *Scene::projectName() const noexcept {
  return m_imp->m_projectName.c_str();
}

int Scene::frameCount() const noexcept {
  return m_imp->m_scene->getFrameCount();
}

CameraInfo Scene::camera() const noexcept {
  CameraInfo info;
  TCamera *camera = m_imp->m_scene->getCurrentCamera();
  if (!camera) return info;
  TDimension res = camera->getRes();
  TDimensionD size = camera->getSize();
  TPointD dpi      = camera->getDpi();
  info.xRes   = res.lx;
  info.yRes   = res.ly;
  info.width  = size.lx;
  info.height = size.ly;
  info.xDpi   = dpi.x;
  info.yDpi   = dpi.y;
  return info;
}

OutputInfo Scene::output() const noexcept { return outputOf(m_imp); }

TFilePath detail::defaultOutputPath(ToonzScene *scene) {
  TFilePath out = scene->getProperties()->getOutputProperties()->getPath();
  if (out == TFilePath())
    out = TFilePath("+outputs") + "$scenename.tif";
  else if (out.getName() == "")
    out =
        (out.getParentDir() + scene->getSceneName()).withType(out.getType());
  out = scene->decodeFilePath(out);
  try {
    out = TSystem::toLocalPath(out);
  } catch (...) {
  }
  return out;
}

OutputInfo detail::outputOf(const Scene::Imp *imp) {
  OutputInfo info;
  ToonzScene *scene     = imp->m_scene;
  TOutputProperties *op = scene->getProperties()->getOutputProperties();
  int from, to, step;
  op->getRange(from, to, step);
  if (from == 0 && to == -1) {
    from = 1;
    to   = scene->getFrameCount();
  } else {
    ++from;
    ++to;
  }
  const TRenderSettings &rs = op->getRenderSettings();
  info.from             = from;
  info.to               = to;
  info.step             = step;
  info.shrink           = rs.m_shrinkX;
  info.bpp              = rs.m_bpp;
  info.frameRate        = op->getFrameRate();
  info.multimedia       = op->getMultimediaRendering();
  info.threadIndex      = op->getThreadIndex();
  info.maxTileSizeIndex = op->getMaxTileSizeIndex();
  info.path             = imp->m_outputPath.c_str();
  return info;
}

}  // namespace nt
