#pragma once

#include "engine/ntexport.h"
#include "engine/ntstatus.h"

namespace nt {

class CleanupJob;
class RenderJob;

// The current camera.
struct CameraInfo {
  int xRes      = 0;  // pixels
  int yRes      = 0;
  double width  = 0;  // inches, as the scene stores them
  double height = 0;
  double xDpi   = 0;
  double yDpi   = 0;
};

// The scene's output settings ("main" output), as tcomposer reads them
// when its command line does not say otherwise.
struct OutputInfo {
  int from  = 1;  // the frames to render, from 1, both included
  int to    = 0;  // (the whole scene when the settings give no range)
  int step  = 1;
  int shrink = 1;
  int bpp    = 32;  // 32, 64 or 128
  double frameRate = 0;
  int multimedia   = 0;  // 0 off, 1 columns, 2 layers
  int threadIndex  = 0;  // 0 one thread, 1 half the processors, 2 all
  int maxTileSizeIndex = 0;  // 0 none, 1 large, 2 medium, 3 small
  // where it writes (UTF-8, decoded: absolute, the scene's name in it);
  // +outputs/<scene>.tif when the settings give none. Owned by the scene.
  // "" for a scene opened as a file only (SceneOpen::fileOnly): the
  // project's folders that decode it are not known.
  const char *path = nullptr;
};

// How Scene::save() saves (step 20.1b).
struct SaveOptions {
  // the scene's icon (sceneIcons/<scene> .png); without it nothing is drawn,
  // as the application's automatic saves
  bool icon = true;
};

// An open scene. Read-only in this first version (section 9.1): later
// versions add views (palettes, levels, xsheet) to it without changing
// what is here.
class NT_ENGINE_API Scene final {
public:
  ~Scene();

  Scene(const Scene &)            = delete;
  Scene &operator=(const Scene &) = delete;

  // The strings are owned by the scene, UTF-8, never null.
  const char *name() const noexcept;         // the file's name, no extension
  const char *path() const noexcept;         // as opened
  // the project it belongs to; "" when opened as a file only
  const char *projectName() const noexcept;

  int frameCount() const noexcept;
  CameraInfo camera() const noexcept;
  OutputInfo output() const noexcept;

  // A job that renders this scene to files (step 11c): to outputPath
  // (UTF-8; $scenename, +outputs and the like are decoded) or, when it is
  // null, where the output settings say (output().path). The caller deletes
  // it, before the scene. Null, and *status says why, on failure
  // (invalidArgument for a scene opened as a file only).
  RenderJob *newRenderJob(const char *outputPath, Status *status) noexcept;

  // Saves the scene to path (UTF-8; null or "": where it was opened from),
  // as the app and tcleanup save it: the old file kept as .bak, the scene
  // icon made (through the installGraphics hook's OpenGL where the CPU
  // cannot draw it). Not for a scene opened as a file only
  // (invalidArgument). When it cannot be written: environment, with the
  // message, when that is the system's (a read-only scene, no such folder:
  // the core's TSystemException), internal otherwise.
  Status save(const char *path) noexcept;
  Status save(const char *path, const SaveOptions &options) noexcept;

  // A cleanup of the scene's scanned and full raster levels (step 11.2b),
  // as tcleanup did; it writes the levels, and leaves saving the scene to
  // the caller. Not for a scene opened as a file only, nor in a levels
  // engine (invalidArgument). The caller deletes it, before the scene.
  CleanupJob *newCleanupJob(Status *status) noexcept;

  struct Imp;

private:
  friend class Engine;
  friend class ConvertJob;
  friend class SceneAccess;
  Imp *m_imp;

  explicit Scene(Imp *imp) noexcept;
};

}  // namespace nt
