#pragma once

#include "engine/ntexport.h"
#include "engine/ntstatus.h"

namespace nt {

class CleanupJob;
class ConvertJob;
class Scene;

// What the engine is set up for (decisions Q11.1-A of 2026-11-27 and
// Q11.2-B of 2026-11-30). What each use sets up, and what it does not:
//
//                              render    scenes    levels
//   Qt application object      makes(1)  -(2)      -(2)
//   main thread dispatcher     yes       -         -
//   main loop (hasMainLoop)    true      false     false
//   stuff dir, system paths    yes       yes       yes (3)
//   Preferences, camera units  yes       lazily    lazily
//   projects                   yes       yes       -
//   library folders            yes       yes       yes
//   cache folder               yes       yes       -
//   image formats (5)          yes       yes       yes
//   sound formats (5)          yes       -         -
//   fxs (stdfx)                yes       -(4)      -(4)
//   installFxs hook            yes       -         -
//   colorfx's styles           yes       yes       yes
//   loadPlugins hook           yes       -         -
//   installGraphics hook       yes       yes       yes
//   scenes it opens            all       all       fileOnly
//   renders (RenderJob)        yes       -         -
//   conversions (ConvertJob)   yes       yes       yes
//   cleanups (CleanupJob)      yes       yes       -
//
// (1) a QApplication if there is none; (2) the shell's, if any; (3) no
// error when there is no stuff directory; (4) the stdfx library registers
// its fxs as it loads, so scenes with fxs read in every use; (5) not the
// ones through ffmpeg (gif, mp4, webm, apng, mov; mp3 and other audio):
// since step 13d of doc/nexttoonz_core_noqt.md the host registers those
// after making the engine, with initFfmpegIo() of the desktop's ffmpegio
// (tcomposer all of them, tconverter and tcleanup the movies).
enum class EngineUse : int {
  // Everything tcomposer set up. Scenes in projects, renders.
  render = 0,
  // Reading and writing levels only, as tconverter (and later the light
  // uses on the iPad), the program's folder found without an application
  // object. Scenes open as files only (SceneOpen::fileOnly), for their
  // output settings.
  levels = 1,
  // Scenes in projects without rendering them, as tcleanup: open, clean up,
  // save. It registers colorfx's styles, which tcleanup did not, so that
  // the three uses read the same levels.
  scenes = 2,
};

// How Engine::openScene() reads a scene (decision Q11.1-B).
enum class SceneOpen : int {
  // in its project, as tcomposer: the project's folders, the file path
  // properties, the levels' premultiply options of old scenes
  inProject = 0,
  // the file alone, as tconverter's -s: no project is looked for, nothing
  // global is set; for the scene's settings (camera, output, frames), not
  // for rendering it
  fileOnly = 1,
  // in its project, without reading its levels (ToonzScene::
  // loadNoResources(), as tcleanup): the levels load when they are used
  noResources = 2,
};

enum class LogLevel : int { info = 0, warning = 1, error = 2 };

typedef void (*LogFunction)(void *context, LogLevel level,
                            const char *message);
typedef void (*HookFunction)(void *context);

// Who sets the core up (step 20.1b, decision Q20.1-A of 2026-12-13).
enum class EngineSetup : int {
  // create(), as the table above says
  byEngine = 0,
  // The program has done it, all the table says for EngineUse::render and in
  // its own order: the desktop application, whose main() does it between the
  // splash screen, the translations and the plugins. create() sets nothing
  // up. It looks whether the program has (the stuff directory, the library
  // folders, the image formats, the camera's units, TThread::init()), and
  // says what is missing (environment); it may be called again then. For
  // EngineUse::render, and without systemPaths and the hooks, which nobody
  // would use (invalidArgument). The program's image cache is not cleared
  // when the engine is deleted.
  byProgram = 1,
};

// How the engine is set up. Every field may stay at its default.
struct EngineConfig {
  // argv[0] of the program: where the portable stuff directory is looked
  // for, and the application's name.
  const char *programPath = nullptr;

  // Overrides of the system paths, as tcomposer's -TOONZROOT and the like:
  // name, folder, name, folder, ..., ended by a null name. For example
  // {"TOONZROOT", "/path/to/stuff", nullptr}.
  const char *const *systemPaths = nullptr;

  // Where the engine's messages go (UTF-8). Null: nowhere.
  LogFunction log = nullptr;
  void *logContext = nullptr;

  // What the engine does not link (decision Q11-F): the shell installs it.
  // Called once each during create(), on the calling thread, at the points
  // tcomposer did them: loadPlugins before the image formats and fxs are
  // registered (tnzfxplugins' PluginLoader), installGraphics after them
  // (TGLView::install(), the desktop OpenGL).
  HookFunction loadPlugins = nullptr;
  HookFunction installGraphics = nullptr;
  // The fxs the engine does not link (step 19e): called once during
  // create(), after installGraphics, where the engine declared the shader
  // fxs until then; the desktop shells declare them there
  // (installShaderFxs(), on OpenGL, tnzstdfxgl). A shell without OpenGL (the
  // iPad's) installs stdfx's placeholders there, so that scenes with fxs it
  // does not have open (FxPlaceholders::install()), and declares the shader
  // fxs the CPU draws (loadShaderInterfaces(), stdfx/shaderprograms.h).
  HookFunction installFxs = nullptr;
  void *hookContext = nullptr;

  // What it is for (the table above); loadPlugins is called for
  // EngineUse::render only.
  EngineUse use = EngineUse::render;

  EngineSetup setup = EngineSetup::byEngine;
};

// The engine: the core's setup for one process (the stuff directory,
// projects, image formats, fxs, the thread pool, the main thread
// dispatcher). At most one at a time, and one per process: the core's
// registries cannot be set up twice.
//
// The engine has no Qt (step 20f of doc/nexttoonz_core_noqt.md). What a
// desktop program does before create(): TnzQt::installServices() (tnzqt.h),
// and to render, a QGuiApplication or QApplication, which fonts and the
// shader fxs need (installShaderFxs(), as the installFxs hook, fails without
// one and create() then says so). create() for EngineUse::render calls
// TThread::init(), which makes the main thread dispatcher the program chose:
// the thread that calls create() is the main thread, and must run its events.
class NT_ENGINE_API Engine final {
public:
  // Null, and *status says why, on failure; *status is ok otherwise.
  // status may be null.
  static Engine *create(const EngineConfig &config, Status *status) noexcept;
  ~Engine();

  Engine(const Engine &)            = delete;
  Engine &operator=(const Engine &) = delete;

  // Opens a scene (path in UTF-8); null, and *status says why, on failure:
  // badInput when the file is not there, is in no project, or cannot be
  // read. The caller deletes the scene, before the engine. status may be
  // null. A levels engine opens files only (invalidArgument otherwise).
  // SceneOpen::noResources reads the scene as inProject does, but not its
  // levels.
  // With SceneOpen::fileOnly a file that reads only in part still gives a
  // scene, with a warning in the log (as tconverter's -s); badInput when
  // it does not exist or does not read at all.
  Scene *openScene(const char *path, Status *status,
                   SceneOpen how = SceneOpen::inProject) noexcept;

  // A job that converts the level at source into target (paths in UTF-8;
  // the target's extension says its format), as tconverter did (step
  // 11.1b). It reads the source's frames list here: null, and *status says
  // why, on failure (badInput: no such level, or it cannot be read;
  // invalidArgument: a target format that cannot be written, pli and 3gp).
  // The caller deletes it, before the engine.
  ConvertJob *newConvertJob(const char *source, const char *target,
                            Status *status) noexcept;

  // A cleanup of the tif beside a cleanup settings file (.cln; UTF-8), as
  // tcleanup's settings-file mode: the tif (or the sequence name..tif) is
  // loaded into a scene of the settings file's project when the job runs.
  // Null, and *status says why, on failure: badInput with tcleanup's
  // "Couldn't find the project" when it is in none; invalidArgument for a
  // levels engine. The caller deletes it, before the engine.
  CleanupJob *newCleanupJob(const char *settingsPath, Status *status) noexcept;

  EngineUse use() const noexcept;

  // The stuff directory in use (UTF-8).
  const char *stuffDir() const noexcept;

private:
  friend class SceneAccess;
  struct Imp;
  Imp *m_imp;

  explicit Engine(Imp *imp) noexcept;
  static Engine *createForLevels(const EngineConfig &config,
                                 const char *program, Status *status);
  static Engine *createForScenes(const EngineConfig &config,
                                 const char *program, Status *status);
  static Engine *createOnProgram(const EngineConfig &config, Status *status);
  Scene *openSceneFile(const char *path, Status *status) noexcept;
};

}  // namespace nt
