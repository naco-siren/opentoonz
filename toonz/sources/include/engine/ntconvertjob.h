#pragma once

#include "engine/ntexport.h"
#include "engine/ntstatus.h"

namespace nt {

class Scene;

// One frame's outcome, as a conversion reports it.
struct ConvertReport {
  int frame = 0;  // the frame's number
  // the frame as the file names write it ("0001", "0003a"; UTF-8). Valid
  // during the call.
  const char *frameId = "";
  bool done           = false;  // written; otherwise it failed
};

typedef void (*ConvertFunction)(void *context, const ConvertReport &report);

// Converts a level into another format, frame by frame, as tconverter did
// (step 11.1b of doc/nexttoonz_core_noqt.md, decision Q11.1-C): a full
// raster level (png, tif, ...) into another full raster format or into a
// tlv (with a new palette, written beside it as a tpl), a tlv or a pli into
// a full raster format. Made by Engine::newConvertJob(); deleted by the
// caller, before the engine and before the scene it was given.
//
// It runs on the calling thread, which need not be the main thread, and
// does not use the thread pool; one job at a time per engine.
class NT_ENGINE_API ConvertJob final {
public:
  ~ConvertJob();

  ConvertJob(const ConvertJob &)            = delete;
  ConvertJob &operator=(const ConvertJob &) = delete;

  // The frames there are, before setRange().
  int levelFrameCount() const noexcept;

  // The frames whose numbers are from from to to, both included (swapped
  // when from is the larger). The default: every frame. As tconverter
  // chose them: a range that starts after the last frame gives the frames
  // up to its end, from the first.
  void setRange(int from, int to) noexcept;
  // Scales the frames to this width in pixels, keeping the proportions
  // (tconverter's -w, as it was: no check of the value). The default: as
  // they are.
  void setWidth(int width) noexcept;
  // The output settings of this scene give the format's options (for the
  // target's format) and the resampling filter. The scene must outlive the
  // job. The default: the format's defaults, the standard filter.
  void setScene(const Scene *scene) noexcept;
  // Called once for each frame, on the calling thread, inside run(), as it
  // is written or fails.
  void setFrameCallback(ConvertFunction function, void *context) noexcept;

  // Converts. ok when it ran to the end, with or without failed frames
  // (framesFailed() says; a frame that fails is skipped, as tconverter
  // did); badInput when it stopped because the frames of a tlv do not all
  // have the same size (the message is tconverter's); internal for an
  // exception (its message). Once per job (invalidArgument the second
  // time).
  Status run() noexcept;

  int framesTotal() const noexcept;  // to convert, after setRange()
  int framesDone() const noexcept;
  int framesFailed() const noexcept;

  struct Imp;

private:
  friend class Engine;
  Imp *m_imp;

  explicit ConvertJob(Imp *imp) noexcept;
};

}  // namespace nt
