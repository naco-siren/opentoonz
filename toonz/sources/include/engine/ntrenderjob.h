#pragma once

#include "engine/ntexport.h"
#include "engine/ntstatus.h"

namespace nt {

// One frame's outcome, as the render reports it.
struct FrameReport {
  int frame  = 0;   // the output frame, from 1 (the number in the file name)
  int column = -1;  // multimedia rendering: the column; otherwise -1
  bool done  = false;  // written; otherwise it failed
  // what was written (UTF-8): the frame's file; with a stereoscopic output
  // "<left file> and <right file>"; in multimedia rendering the output
  // path without a frame. Valid during the call.
  const char *file    = "";
  const char *message = "";  // why it failed (UTF-8); "" when none
};

typedef void (*FrameFunction)(void *context, const FrameReport &report);

// Where the frame reports arrive (decision Q11-B).
enum class CallbackThread : int {
  // through the main thread dispatcher, on the main thread, in the order
  // the frames ended; inside run() (which handles the main thread's events
  // while it waits). The default.
  main = 0,
  // on the render thread that finished the frame, as it finishes, possibly
  // several at once: the callback must be thread-safe and quick, and must
  // not wait for the main thread (command-line tools, tests).
  render = 1,
};

// Thread counts other than a number (RenderJob::setThreadCount).
enum : int {
  threadsFromSettings = 0,   // the scene's output settings (the default)
  threadsSingle       = -1,  // one
  threadsHalf         = -2,  // half the processors
  threadsAll          = -3,  // all the processors
};

// Tile sizes other than a number of megabytes (RenderJob::setMaxTileSize).
enum : int {
  tilesFromSettings = 0,  // the scene's output settings (the default)
  tilesNone         = -1,  // no tiling
  tilesLarge        = -2,
  tilesMedium       = -3,
  tilesSmall        = -4,
};

class Scene;

// Renders frames of a scene to files, as tcomposer did (step 11c); from
// step 11d also to pixel buffers, with start(), wait() and cancel(). Every
// setting the caller leaves alone comes from the scene's output settings.
// Made by Scene::newRenderJob(); deleted by the caller, before the scene.
class NT_ENGINE_API RenderJob final {
public:
  ~RenderJob();

  RenderJob(const RenderJob &)            = delete;
  RenderJob &operator=(const RenderJob &) = delete;

  // Where it writes (UTF-8), decoded ($scenename, +outputs, ...).
  const char *outputPath() const noexcept;

  // The frames, from 1, both included; to past the end means the end.
  void setRange(int from, int to) noexcept;
  void setStep(int step) noexcept;
  void setShrink(int shrink) noexcept;
  // a number (cut to 1 to the processors), or one of threads*
  void setThreadCount(int count) noexcept;
  // megabytes, or one of tiles*
  void setMaxTileSize(int size) noexcept;
  // 0 off, 1 a level per column, 2 per layer; -1 the settings' (default)
  void setMultimedia(int mode) noexcept;
  void setFrameCallback(FrameFunction function, void *context,
                        CallbackThread thread = CallbackThread::main) noexcept;

  // What the render will use, the settings' values resolved.
  int threadCount() const noexcept;
  int maxTileSize() const noexcept;  // megabytes; 0: no tiling
  int multimedia() const noexcept;

  // Renders, and returns when every frame has ended (written or failed).
  // ok when every frame was written; internal when some failed (and the
  // counts below say how many); invalidArgument when the range is empty or
  // the step is under 1 (nothing rendered); badInput when the output cannot
  // be written as asked (an AVI codec that does not take the camera's size,
  // on Windows).
  Status run() noexcept;

  int framesTotal() const noexcept;      // known once run() has started
  int framesDone() const noexcept;
  int framesFailed() const noexcept;

  struct Imp;

private:
  friend class Scene;
  Imp *m_imp;

  explicit RenderJob(Imp *imp) noexcept;
};

}  // namespace nt
