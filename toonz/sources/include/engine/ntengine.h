#pragma once

#include "engine/ntexport.h"
#include "engine/ntstatus.h"

namespace nt {

class Scene;

enum class LogLevel : int { info = 0, warning = 1, error = 2 };

typedef void (*LogFunction)(void *context, LogLevel level,
                            const char *message);
typedef void (*HookFunction)(void *context);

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
  // registered (toonzqt's PluginLoader), installGraphics after them
  // (TGLView::install(), the desktop OpenGL).
  HookFunction loadPlugins = nullptr;
  HookFunction installGraphics = nullptr;
  void *hookContext = nullptr;
};

// The engine: the core's setup for one process (the stuff directory,
// projects, image formats, fxs, the thread pool, the main thread
// dispatcher). At most one at a time, and one per process: the core's
// registries cannot be set up twice.
//
// In the build with Qt (until step 20), create() also makes the Qt
// application object if there is none, a QApplication as tcomposer's, and
// reuses the one there is if it is a QGuiApplication (decision Q11-D: a
// temporary desktop shim; the shader fxs need a GUI application object).
// It installs the Qt main thread dispatcher (TThread::init()), so the
// thread that calls create() is the main thread and must run Qt's events.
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
  // null.
  Scene *openScene(const char *path, Status *status) noexcept;

  // The stuff directory in use (UTF-8).
  const char *stuffDir() const noexcept;

private:
  struct Imp;
  Imp *m_imp;

  explicit Engine(Imp *imp) noexcept;
};

}  // namespace nt
