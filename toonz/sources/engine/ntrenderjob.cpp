// nt::RenderJob, rendering to files (step 11c of doc/nexttoonz_core_noqt.md):
// tcomposer's generateMovie(), and the defaults tcomposer's main() took from
// the output settings, moved here unchanged. The waiting is the main thread
// dispatcher's (tcomposer ran QCoreApplication::exec() until its listener
// quit it), and it ends when the render ends, also when a frame failed to
// compute (known issue 54: tcomposer waited for ever).

#include "engine/ntrenderjob.h"
#include "engine/ntscene.h"
#include "ntengine_p.h"

#include "tconvert.h"
#include "texception.h"
#include "tfilepath.h"
#include "tpassivecachemanager.h"
#include "trasterfx.h"
#include "tsystem.h"
#include "tthreadmessage.h"

#include "toutputproperties.h"
#include "toonz/movierenderer.h"
#include "toonz/multimediarenderer.h"
#include "toonz/scenefx.h"
#include "toonz/sceneproperties.h"
#include "toonz/tcamera.h"
#include "toonz/toonzscene.h"

#ifdef _WIN32
#include "avicodecrestrictions.h"
#include "tproperty.h"
#endif

#include <atomic>
#include <cmath>
#include <exception>
#include <limits>
#include <memory>
#include <string>

namespace nt {

using namespace detail;

struct RenderJob::Imp {
  Scene::Imp *m_scene = nullptr;
  TFilePath m_outPath;       // decoded
  TFilePath m_localOutPath;  // and made local (UNC on Windows)
  std::string m_outPathUtf8;

  bool m_rangeSet = false;
  int m_from = 0, m_to = 0;
  bool m_stepSet = false, m_shrinkSet = false;
  int m_step = 0, m_shrink = 0;
  int m_threads = threadsFromSettings, m_tile = tilesFromSettings;
  int m_multimedia = -1;

  FrameFunction m_callback = nullptr;
  void *m_callbackContext  = nullptr;
  CallbackThread m_callbackThread = CallbackThread::main;

  std::atomic<int> m_total{0}, m_done{0}, m_failed{0};

  void deliver(const FrameReport &report);
  int resolvedThreads() const;
  int resolvedTile() const;  // tcomposer's value: INT_MAX for no tiling
};

//------------------------------------------------------------------------------

void RenderJob::Imp::deliver(const FrameReport &report) {
  if (report.done)
    ++m_done;
  else
    ++m_failed;
  if (!m_callback) return;
  if (m_callbackThread == CallbackThread::render) {
    m_callback(m_callbackContext, report);
    return;
  }
  // a copy for the main thread
  std::string file(report.file), message(report.message);
  FrameReport copy = report;
  FrameFunction callback = m_callback;
  void *context          = m_callbackContext;
  TThread::mainThreadDispatcher()->post([=]() mutable {
    copy.file    = file.c_str();
    copy.message = message.c_str();
    callback(context, copy);
  });
}

int RenderJob::Imp::resolvedThreads() const {
  const int procCount = TSystem::getProcessorCount();
  const int threadCounts[3] = {1, procCount / 2, procCount};
  int count;
  switch (m_threads) {
  case threadsFromSettings: {
    TOutputProperties *op =
        m_scene->m_scene->getProperties()->getOutputProperties();
    count = threadCounts[op->getThreadIndex()];
    break;
  }
  case threadsSingle:
    count = threadCounts[0];
    break;
  case threadsHalf:
    count = threadCounts[1];
    break;
  case threadsAll:
    count = threadCounts[2];
    break;
  default:
    count = m_threads;
  }
  return tcrop(1, procCount, count);
}

int RenderJob::Imp::resolvedTile() const {
  const int maxTileSizes[4] = {(std::numeric_limits<int>::max)(),
                               TOutputProperties::LargeVal,
                               TOutputProperties::MediumVal,
                               TOutputProperties::SmallVal};
  switch (m_tile) {
  case tilesFromSettings: {
    TOutputProperties *op =
        m_scene->m_scene->getProperties()->getOutputProperties();
    return maxTileSizes[op->getMaxTileSizeIndex()];
  }
  case tilesNone:
    return maxTileSizes[0];
  case tilesLarge:
    return maxTileSizes[1];
  case tilesMedium:
    return maxTileSizes[2];
  case tilesSmall:
    return maxTileSizes[3];
  default:
    return m_tile;
  }
}

//==============================================================================

namespace {

// tcomposer's MyMovieRenderListener, reporting instead of printing.
class MovieListener final : public MovieRenderer::Listener {
public:
  RenderJob::Imp *m_job;
  TFilePath m_fp;
  bool m_stereo;
  std::atomic<bool> m_ended{false};

  MovieListener(RenderJob::Imp *job, const TFilePath &fp, bool stereo)
      : m_job(job), m_fp(fp), m_stereo(stereo) {}

  bool onFrameCompleted(int frame) override {
    TFilePath fp = m_fp.withFrame(frame + 1);
    std::string file =
        m_stereo ? ::to_string(fp.withName(fp.getName() + "_l")) + " and " +
                       ::to_string(fp.withName(fp.getName() + "_r"))
                 : ::to_string(fp);
    FrameReport report;
    report.frame = frame + 1;
    report.done  = true;
    report.file  = file.c_str();
    m_job->deliver(report);
    return true;
  }
  bool onFrameFailed(int frame, TException &e) override {
    std::string file    = ::to_string(m_fp.withFrame(frame + 1));
    std::string message = ::to_string(e.getMessage());
    FrameReport report;
    report.frame   = frame + 1;
    report.file    = file.c_str();
    report.message = message.c_str();
    m_job->deliver(report);
    return true;
  }
  void onSequenceCompleted(const TFilePath &) override { m_ended = true; }
  void onSequenceFailed(const TFilePath &) override { m_ended = true; }
};

// tcomposer's MyMultimediaRenderListener, reporting instead of printing.
class MultimediaListener final : public MultimediaRenderer::Listener {
public:
  RenderJob::Imp *m_job;
  std::string m_file;

  MultimediaListener(RenderJob::Imp *job, const TFilePath &fp)
      : m_job(job), m_file(::to_string(fp)) {}

  bool onFrameCompleted(int frame, int column) override {
    FrameReport report;
    report.frame  = frame + 1;
    report.column = column;
    report.done   = true;
    report.file   = m_file.c_str();
    m_job->deliver(report);
    return true;
  }
  bool onFrameFailed(int frame, int column, TException &e) override {
    std::string message = ::to_string(e.getMessage());
    FrameReport report;
    report.frame   = frame + 1;
    report.column  = column;
    report.file    = m_file.c_str();
    report.message = message.c_str();
    m_job->deliver(report);
    return true;
  }
  void onSequenceCompleted(int) override {}
  void onRenderCompleted() override {}
};

// Every report posted to the main thread before this call has arrived when
// it returns.
void flushMainThread() {
  std::atomic<bool> flushed(false);
  TThread::mainThreadDispatcher()->post([&flushed] { flushed = true; });
  TThread::mainThreadDispatcher()->waitUntil(
      [&flushed] { return flushed.load(); });
}

}  // namespace

//==============================================================================

RenderJob *Scene::newRenderJob(const char *outputPath,
                               Status *status) noexcept {
  if (status) *status = Status();
  try {
    ToonzScene *scene = m_imp->m_scene.get();
    TFilePath out;
    if (outputPath && *outputPath) {
      out = scene->decodeFilePath(fromUtf8(outputPath));
    } else
      out = fromUtf8(m_imp->m_outputPath.c_str());  // already decoded
    RenderJob::Imp *imp = new RenderJob::Imp;
    imp->m_scene        = m_imp;
    imp->m_outPath      = out;
    imp->m_outPathUtf8  = toUtf8(out);
    imp->m_localOutPath = out;
    try {
      imp->m_localOutPath = TSystem::toLocalPath(out);
    } catch (...) {
    }
    return new RenderJob(imp);
  } catch (TException &e) {
    report(status, Code::internal, ::to_string(e.getMessage()));
  } catch (std::exception &e) {
    report(status, Code::internal, e.what());
  } catch (...) {
    report(status, Code::internal, "unknown exception");
  }
  return nullptr;
}

RenderJob::RenderJob(Imp *imp) noexcept : m_imp(imp) {}
RenderJob::~RenderJob() { delete m_imp; }

const char *RenderJob::outputPath() const noexcept {
  return m_imp->m_outPathUtf8.c_str();
}

void RenderJob::setRange(int from, int to) noexcept {
  m_imp->m_rangeSet = true;
  m_imp->m_from     = from;
  m_imp->m_to       = to;
}
void RenderJob::setStep(int step) noexcept {
  m_imp->m_stepSet = true;
  m_imp->m_step    = step;
}
void RenderJob::setShrink(int shrink) noexcept {
  m_imp->m_shrinkSet = true;
  m_imp->m_shrink    = shrink;
}
void RenderJob::setThreadCount(int count) noexcept { m_imp->m_threads = count; }
void RenderJob::setMaxTileSize(int size) noexcept { m_imp->m_tile = size; }
void RenderJob::setMultimedia(int mode) noexcept { m_imp->m_multimedia = mode; }
void RenderJob::setFrameCallback(FrameFunction function, void *context,
                                 CallbackThread thread) noexcept {
  m_imp->m_callback        = function;
  m_imp->m_callbackContext = context;
  m_imp->m_callbackThread  = thread;
}

int RenderJob::threadCount() const noexcept {
  try {
    return m_imp->resolvedThreads();
  } catch (...) {
    return 1;
  }
}

int RenderJob::maxTileSize() const noexcept {
  int tile = m_imp->resolvedTile();
  return tile == (std::numeric_limits<int>::max)() ? 0 : tile;
}

int RenderJob::multimedia() const noexcept {
  if (m_imp->m_multimedia >= 0) return m_imp->m_multimedia;
  return m_imp->m_scene->m_scene->getProperties()
      ->getOutputProperties()
      ->getMultimediaRendering();
}

int RenderJob::framesTotal() const noexcept { return m_imp->m_total; }
int RenderJob::framesDone() const noexcept { return m_imp->m_done; }
int RenderJob::framesFailed() const noexcept { return m_imp->m_failed; }

//------------------------------------------------------------------------------

Status RenderJob::run() noexcept {
  Imp &job          = *m_imp;
  job.m_total       = 0;
  job.m_done        = 0;
  job.m_failed      = 0;
  try {
    ToonzScene *scene = job.m_scene->m_scene.get();
    TOutputProperties *outProp =
        scene->getProperties()->getOutputProperties();

    // tcomposer's main(): the values the command line did not give
    OutputInfo settings = outputOf(job.m_scene);
    int r0     = job.m_rangeSet ? job.m_from : settings.from;
    int r1     = job.m_rangeSet ? job.m_to : settings.to;
    int step   = job.m_stepSet ? job.m_step : settings.step;
    int shrink = job.m_shrinkSet ? job.m_shrink : settings.shrink;
    // tcomposer looped for ever on these
    if (step < 1)
      return Status(Code::invalidArgument, "the step must be 1 or more");
    if (job.m_multimedia >= 0) outProp->setMultimediaRendering(job.m_multimedia);
    int threadCount = job.resolvedThreads();
    int maxTileSize = job.resolvedTile();
    TPassiveCacheManager::instance()->setEnabled(false);

    // tcomposer's generateMovie()
    const TFilePath &fp = job.m_localOutPath;
    r0 = r0 - 1;
    r1 = r1 - 1;
    if (r0 < 0) r0 = 0;
    if (r1 < 0 || r1 >= scene->getFrameCount()) r1 = scene->getFrameCount() - 1;
    // tcomposer waited for ever on an empty range
    if (r1 < r0)
      return Status(Code::invalidArgument,
                    "the range is empty: it ends before it starts");

    TOutputProperties outputSettings = *outProp;
    setCameraSize(scene->getCurrentCamera()->getSize().lx);
    TSystem::touchParentDir(fp);
    std::string ext = fp.getType();

#ifdef _WIN32
    if (ext == "avi") {
      TPropertyGroup *props = outProp->getFileFormatProperties(ext);
      std::string codecName = props->getProperty(0)->getValueAsString();
      TDimension res        = scene->getCurrentCamera()->getRes();
      if (!AviCodecRestrictions::canWriteMovie(::to_wstring(codecName), res))
        return Status(Code::badInput,
                      "The resolution of the output camera does not fit with "
                      "the options chosen for the output file format.");
    }
#endif

    TPointD camDpi = scene->getCurrentCamera()->getDpi();
    double cameraXDpi = camDpi.x, cameraYDpi = camDpi.y;

    int which = outputSettings.getWhichLevels();
    double stretchTo =
        (double)outputSettings.getRenderSettings().m_timeStretchTo;
    double stretchFrom =
        (double)outputSettings.getRenderSettings().m_timeStretchFrom;
    double timeStretchFactor = stretchFrom / stretchTo;
    int numFrames            = (int)((r1 - r0 + 1) / timeStretchFactor);
    double r                 = (r0)*timeStretchFactor;
    double stepd             = step * timeStretchFactor;

    int multimediaRender = outputSettings.getMultimediaRendering();
    if (multimediaRender) {
      MultimediaRenderer multimediaRenderer(scene, fp, multimediaRender,
                                            threadCount);
      TRenderSettings rs = outputSettings.getRenderSettings();
      rs.m_maxTileSize   = maxTileSize;
      rs.m_shrinkX = rs.m_shrinkY = shrink;
      multimediaRenderer.setRenderSettings(rs);
      multimediaRenderer.setDpi(cameraXDpi, cameraYDpi);
      multimediaRenderer.enablePrecomputing(true);
      for (int i = 0; i < numFrames; i += step, r += stepd)
        multimediaRenderer.addFrame(r);
      // an overestimate, as tcomposer's: the columns that do not appear on
      // some frames are not rendered there
      job.m_total = multimediaRenderer.getFrameCount() *
                    multimediaRenderer.getColumnsCount();
      MultimediaListener listener(&job, fp);
      multimediaRenderer.addListener(&listener);
      multimediaRenderer.start();  // returns when the render has ended
      flushMainThread();
      if (job.m_failed > 0)
        return Status(Code::internal,
                      (std::to_string(job.m_failed) + " frames failed").c_str());
      return Status();
    }

    MovieRenderer movieRenderer(scene, fp, threadCount, false);
    TRenderSettings rs = outputSettings.getRenderSettings();
    rs.m_maxTileSize   = maxTileSize;
    rs.m_shrinkX = rs.m_shrinkY = shrink;
    movieRenderer.setRenderSettings(rs);
    movieRenderer.setDpi(cameraXDpi, cameraYDpi);
    movieRenderer.enablePrecomputing(true);
    job.m_total = (int)std::ceil(numFrames / (float)step);
    MovieListener listener(&job, fp, rs.m_stereoscopic);
    movieRenderer.addListener(&listener);

    for (int i = 0; i < numFrames; i += step, r += stepd) {
      TFxPair fx;
      if (rs.m_stereoscopic) scene->shiftCameraX(-rs.m_stereoscopicShift / 2);
      fx.m_frameA = (TRasterFxP)buildSceneFx(scene, scene->getXsheet(), r,
                                             which, shrink, false);
      if (rs.m_fieldPrevalence != TRenderSettings::NoField)
        fx.m_frameB = (TRasterFxP)buildSceneFx(scene, scene->getXsheet(),
                                               r + 0.5 * timeStretchFactor,
                                               which, shrink, false);
      else if (rs.m_stereoscopic) {
        scene->shiftCameraX(rs.m_stereoscopicShift);
        fx.m_frameB = (TRasterFxP)buildSceneFx(scene, scene->getXsheet(), r,
                                               which, shrink, false);
        scene->shiftCameraX(-rs.m_stereoscopicShift / 2);
      } else
        fx.m_frameB = TRasterFxP();
      movieRenderer.addFrame(r, fx);
    }

    movieRenderer.start();
    TThread::mainThreadDispatcher()->waitUntil(
        [&listener] { return listener.m_ended.load(); });
    flushMainThread();

    if (job.m_failed > 0 || job.m_done != job.m_total)
      return Status(Code::internal,
                    (std::to_string(job.m_total - job.m_done) + " of " +
                     std::to_string(job.m_total) + " frames were not written")
                        .c_str());
    return Status();
  } catch (TException &e) {
    return Status(Code::internal, ::to_string(e.getMessage()).c_str());
  } catch (std::exception &e) {
    return Status(Code::internal, e.what());
  } catch (...) {
    return Status(Code::internal, "unknown exception while rendering");
  }
}

}  // namespace nt
