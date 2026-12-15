#pragma once

#include "engine/ntexport.h"
#include "engine/ntpixelbuffer.h"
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

  // With Output::buffers or filesAndBuffers (step 11d, decisions of
  // 2026-11-27): the frame as the image writer gets it, or would get it
  // for the output path's format, which `format` names ("png", "tif", ...).
  // Valid during the call. Null, with the reason in noBuffer, for a float
  // frame (RGBA32f, not in this version) and in multimedia rendering.
  const char *format                 = "";
  const PixelBuffer *buffer          = nullptr;  // the left one if stereo
  const PixelBuffer *bufferRight     = nullptr;  // stereoscopic outputs
  const char *bufferPixels           = "";  // pixelHash(*buffer)
  const char *bufferPixelsRight      = "";
  const char *noBuffer               = "";
};

// What a render produces.
enum class Output : int {
  files           = 0,  // the output path's files (the default)
  buffers         = 1,  // pixel buffers in the frame reports, no file
  filesAndBuffers = 2,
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

// Whose way of rendering a scene: the application's Render command, or
// tcomposer (the batches, the farm). Both take the range as the scene's
// frames, stretched afterwards, round what the stretch gives up, and render
// the right eye half a frame later than the left one (known issue 104:
// tcomposer took the range as frames of the stretched scene, and its right
// eye at the left one's instant; decision of 2026-12-14). They still differ
// in what follows.
enum class RenderWay : int {
  tcomposer = 0,
  // - A movie type without transparency (avi, 3gp, mp4) gets the scene's
  //   background colour opaque; the scene's own is unchanged when start()
  //   returns. Any other type's writer gets it for the pictures without
  //   transparency (jpg), until the render ends.
  // - The fxs' cache (TPassiveCacheManager) is left as it is: tcomposer's
  //   turns it off for the rest of the process.
  // - After a cancel(), the frames that were computed but no longer written
  //   are reported too, as failed.
  // setShrink() is the only setting it does not take from the scene's as it
  // is: without it, the scene's two shrinks.
  application = 1,
};

// Before each frame of the scene is made ready (the fx tree built), on the
// thread of start(); and once more after the last, with prepared == frames.
// The first report (prepared 0) comes before anything is, whatever the
// render. In multimedia rendering it is the only one.
struct PrepareReport {
  int prepared = 0;
  int frames   = 0;  // to render; in multimedia rendering, for each column
  int columns  = 0;  // multimedia rendering: how many; otherwise 0
};

// The render's end, or in multimedia rendering also a column's whose frames
// were all computed.
struct EndReport {
  int column = -1;    // how many such columns came before it; -1: the render
  bool done     = true;  // false: a frame failed to compute (not told in
                         // multimedia rendering), or a cancel() left some out.
                         // Frames that were computed and could not be written
                         // are counted in failed only
  bool canceled = false;  // cancel() was called before the end
  int failed    = 0;      // frames that could not be computed or written, up
                          // to the cancel() if there was one: after it, those
                          // not written count as skipped
  // what was written, as the renderer names it (UTF-8): the output path with
  // the writer's changes; a name of no file ("previewed<n>.noext") when the
  // writing had stopped, as after a cancel(); "" in multimedia rendering.
  // Valid during the call.
  const char *file = "";
};

typedef void (*PrepareFunction)(void *context, const PrepareReport &report);
typedef void (*EndFunction)(void *context, const EndReport &report);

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

// Renders frames of a scene to files, as tcomposer did (step 11c), or to
// pixel buffers (step 11d). Every setting the caller leaves alone comes
// from the scene's output settings. Made by Scene::newRenderJob(); deleted
// by the caller, before the scene; deleting a job whose render is running
// cancels it and waits for its end (on the main thread).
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
  void setOutput(Output output) noexcept;
  void setWay(RenderWay way) noexcept;
  // Whether the fxs say beforehand what they need (on by default; the
  // application's "Precompute" preference). Not in multimedia rendering.
  void setPrecompute(bool on) noexcept;
  void setPrepareCallback(PrepareFunction function, void *context) noexcept;
  // On the main thread, through its dispatcher, after the frames' reports:
  // for a caller that does not wait(), as the application. The job may be
  // deleted once the call has returned (deleting it then waits for nothing),
  // not inside it.
  void setEndCallback(EndFunction function, void *context) noexcept;

  // What the render will use, the settings' values resolved.
  int threadCount() const noexcept;
  int maxTileSize() const noexcept;  // megabytes; 0: no tiling
  int multimedia() const noexcept;

  // Starts the render and returns (a multimedia render is done before it
  // returns, in this version). The errors are run()'s, below.
  Status start() noexcept;

  // Waits for the render's end for at most timeoutMs milliseconds (-1: as
  // long as it takes), handling the main thread's events meanwhile: the
  // frame reports of CallbackThread::main arrive inside it. True when the
  // render has ended; then status() says how. Must be called on the main
  // thread (an assertion in debug builds; false, and *status environment,
  // otherwise), and not from inside a frame report.
  bool wait(int timeoutMs = -1, Status *status = nullptr) noexcept;

  // Asks the render to stop, from any thread, a frame report included: the
  // frames being computed are finished, the others are not computed
  // (framesSkipped()). Not an error: status() stays ok. In multimedia
  // rendering the columns not begun are left out; asked from another thread
  // than the main one, the column's frames being computed may not be
  // written.
  void cancel() noexcept;

  bool finished() const noexcept;
  bool canceled() const noexcept;

  // How the render ended: ok when every frame was written, or when it was
  // canceled; internal when some failed (the counts say how many);
  // invalidArgument when the range is empty or the step is under 1
  // (nothing rendered); badInput when the output cannot be written as
  // asked (an AVI codec that does not take the camera's size, on Windows).
  Status status() const noexcept;

  // start(), wait() and status(); environment off the main thread.
  Status run() noexcept;

  // known once the render has started; in multimedia rendering an
  // estimate (columns x frames) until it has ended
  int framesTotal() const noexcept;
  int framesDone() const noexcept;
  int framesFailed() const noexcept;
  int framesSkipped() const noexcept;    // not computed: canceled

  struct Imp;

private:
  friend class Scene;
  Imp *m_imp;

  explicit RenderJob(Imp *imp) noexcept;
};

}  // namespace nt
