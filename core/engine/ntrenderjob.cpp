// nt::RenderJob (steps 11c and 11d of doc/nexttoonz_core_noqt.md).
//
// The render is tcomposer's generateMovie(), and the defaults are the ones
// tcomposer's main() took from the output settings, moved here unchanged
// (11c). The waiting is the main thread dispatcher's (tcomposer ran
// QCoreApplication::exec() until its listener quit it), and it ends when the
// render ends, also when a frame failed to compute (known issue 54). Step
// 11d adds the pixel buffers (MovieRenderer::Listener::onFrameRasters()),
// start()/wait()/cancel(), and the frames' hashes. Step 20.1c adds the
// application's way (RenderWay), from its rendercommand.cpp, and the reports
// its dialogs need.

#include "engine/ntrenderjob.h"
#include "engine/ntscene.h"
#include "ntengine_p.h"

#include "tconvert.h"
#include "texception.h"
#include "tfilepath.h"
#include "timage_io.h"
#include "tlevel_io.h"
#include "tpassivecachemanager.h"
#include "traster.h"
#include "trasterfx.h"
#include "tsha256.h"
#include "tsystem.h"
#include "tthreadmessage.h"

#include "toutputproperties.h"
#include "toonz/movierenderer.h"
#include "toonz/multimediarenderer.h"
#include "toonz/preferences.h"
#include "toonz/renderframes.h"
#include "toonz/scenefx.h"
#include "toonz/sceneproperties.h"
#include "toonz/tcamera.h"
#include "toonz/toonzscene.h"

#ifdef _WIN32
#include "avicodecrestrictions.h"
#include "tproperty.h"
#endif

#include <atomic>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstring>
#include <exception>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace nt {

using namespace detail;

//==============================================================================
//    Pixel buffers and their hashes
//==============================================================================

namespace {

std::size_t pixelSize(PixelFormat format) {
  return format == PixelFormat::rgba16 ? 8 : 4;
}

}  // namespace

bool pixelHash(const PixelBuffer &buffer, char out[72]) noexcept {
  out[0] = '\0';
  if (!buffer.data || buffer.width <= 0 || buffer.height <= 0) return false;
  try {
    std::string header =
        std::string(buffer.format == PixelFormat::rgba16 ? "RGBA16p"
                                                         : "RGBA8p") +
        ((buffer.flags & linear) ? "-linear" : "") + " " +
        std::to_string(buffer.width) + " " + std::to_string(buffer.height) +
        "\n";
    TSha256 sha;
    sha.update(header.data(), header.size());
    std::size_t row = buffer.width * pixelSize(buffer.format);
    for (int y = 0; y < buffer.height; ++y)
      sha.update(buffer.data + y * buffer.stride, row);
    std::string hash = sha.finishAsString();
    std::memcpy(out, hash.c_str(), hash.size() + 1);
    return true;
  } catch (...) {
    out[0] = '\0';
    return false;
  }
}

namespace {

// A frame's report with what it points to, so that it can be handed to the
// main thread.
struct FrameData {
  int frame = 0, column = -1;
  bool done = false;
  std::string file, message, format, noBuffer;
  std::vector<std::uint8_t> left, right;
  PixelBuffer leftBuffer, rightBuffer;
  bool hasLeft = false, hasRight = false;
  std::string leftHash, rightHash;

  void report(FrameReport &r) {
    r.frame   = frame;
    r.column  = column;
    r.done    = done;
    r.file    = file.c_str();
    r.message = message.c_str();
    r.format  = format.c_str();
    r.noBuffer = noBuffer.c_str();
    if (hasLeft) {
      leftBuffer.data = left.data();
      r.buffer        = &leftBuffer;
      r.bufferPixels  = leftHash.c_str();
    }
    if (hasRight) {
      rightBuffer.data    = right.data();
      r.bufferRight       = &rightBuffer;
      r.bufferPixelsRight = rightHash.c_str();
    }
  }
};

// The raster as the engine's buffer: R, G, B, A bytes (16-bit channels
// little-endian), rows from the top. Returns why not, or "".
std::string toBuffer(const TRasterP &ras, std::vector<std::uint8_t> &data,
                     PixelBuffer &buffer, std::string &hash) {
  if (!ras) return "no raster";
  if (TRasterFP(ras)) return "a float frame (RGBA32f): no buffer in this version";
  TRaster32P r32 = ras;
  TRaster64P r64 = ras;
  if (!r32 && !r64) return "an unexpected pixel type";
  int lx = ras->getLx(), ly = ras->getLy();
  buffer.width  = lx;
  buffer.height = ly;
  buffer.format = r64 ? PixelFormat::rgba16 : PixelFormat::rgba8;
  buffer.flags  = premultiplied | (ras->isLinear() ? linear : 0u);
  buffer.stride = lx * pixelSize(buffer.format);
  data.resize(buffer.stride * ly);
  ras->lock();
  std::uint8_t *out = data.data();
  for (int y = ly - 1; y >= 0; --y) {  // TRaster rows go from the bottom
    if (r32) {
      const TPixel32 *pix = r32->pixels(y);
      for (int x = 0; x < lx; ++x, ++pix) {
        *out++ = pix->r;
        *out++ = pix->g;
        *out++ = pix->b;
        *out++ = pix->m;
      }
    } else {
      const TPixel64 *pix = r64->pixels(y);
      for (int x = 0; x < lx; ++x, ++pix) {
        for (USHORT c : {pix->r, pix->g, pix->b, pix->m}) {
          *out++ = std::uint8_t(c & 0xff);
          *out++ = std::uint8_t(c >> 8);
        }
      }
    }
  }
  ras->unlock();
  buffer.data = data.data();
  char h[72];
  pixelHash(buffer, h);
  hash = h;
  return "";
}

}  // namespace

//==============================================================================
//    The job
//==============================================================================

class MovieListener;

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
  Output m_output  = Output::files;
  RenderWay m_way  = RenderWay::tcomposer;
  bool m_precompute = true;

  FrameFunction m_callback = nullptr;
  void *m_callbackContext  = nullptr;
  CallbackThread m_callbackThread = CallbackThread::main;
  PrepareFunction m_prepareCallback = nullptr;
  void *m_prepareContext            = nullptr;
  EndFunction m_endCallback         = nullptr;
  void *m_endContext                = nullptr;

  std::atomic<int> m_total{0}, m_done{0}, m_failed{0}, m_skipped{0};
  std::atomic<bool> m_started{false}, m_ended{false}, m_canceled{false};
  bool m_multimediaRender = false;
  Status m_status;

  // the running movie render (not for multimedia, which start() finishes);
  // cancel() may use it from another thread
  std::mutex m_rendererMutex;
  std::unique_ptr<MovieRenderer> m_movie;
  std::unique_ptr<MovieListener> m_listener;
  // the running multimedia render, start()'s; under the mutex as well
  MultimediaRenderer *m_multimediaRenderer = nullptr;
  // the writers' background colour is the scene's until the render ends
  bool m_writerBackground = false;

  bool application() const { return m_way == RenderWay::application; }
  void reportPrepared(int prepared, int frames, int columns) const;
  void reportEnd(int column, bool done, const std::string &file);
  void resetWriterBackground();
  Status frames(RenderFrames &out, double &rightEye) const;
  bool wantsBuffers() const { return m_output != Output::files; }
  void deliver(std::shared_ptr<FrameData> data);
  int resolvedThreads() const;
  int resolvedTile() const;  // tcomposer's value: INT_MAX for no tiling
  Status start();
  void finish();  // on the main thread, once the render has ended
};

//------------------------------------------------------------------------------

void RenderJob::Imp::deliver(std::shared_ptr<FrameData> data) {
  if (!data->done && m_canceled) {
    ++m_skipped;  // not computed: the render was canceled
    if (!application()) return;
  } else if (data->done)
    ++m_done;
  else
    ++m_failed;
  if (!m_callback) return;
  FrameFunction callback = m_callback;
  void *context          = m_callbackContext;
  if (m_callbackThread == CallbackThread::render) {
    FrameReport report;
    data->report(report);
    callback(context, report);
    return;
  }
  TThread::mainThreadDispatcher()->post([data, callback, context] {
    FrameReport report;
    data->report(report);
    callback(context, report);
  });
}

void RenderJob::Imp::reportPrepared(int prepared, int frames,
                                    int columns) const {
  if (!m_prepareCallback) return;
  PrepareReport report;
  report.prepared = prepared;
  report.frames   = frames;
  report.columns  = columns;
  m_prepareCallback(m_prepareContext, report);
}

// On the main thread: the renderers say it there, after their frames.
void RenderJob::Imp::reportEnd(int column, bool done,
                               const std::string &file) {
  if (column < 0) resetWriterBackground();
  if (!m_endCallback) return;
  EndReport report;
  report.column = column;
  report.done   = done;
  report.file   = file.c_str();
  report.canceled = m_canceled;
  report.failed   = m_failed;
  m_endCallback(m_endContext, report);
}

// the application's resetBgColor()
void RenderJob::Imp::resetWriterBackground() {
  if (!m_writerBackground) return;
  m_writerBackground = false;
  TImageWriter::setBackgroundColor(
      Preferences::instance()->getRasterBackgroundColor());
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

// tcomposer's MyMovieRenderListener, reporting instead of printing.
class MovieListener final : public MovieRenderer::Listener {
public:
  RenderJob::Imp *m_job;
  TFilePath m_fp;
  bool m_stereo;
  std::string m_format;
  std::atomic<bool> m_ended{false};

  // the buffers of the frames being saved, until their onFrameCompleted()
  std::mutex m_mutex;
  std::map<int, std::shared_ptr<FrameData>> m_pending;

  MovieListener(RenderJob::Imp *job, const TFilePath &fp, bool stereo)
      : m_job(job)
      , m_fp(fp)
      , m_stereo(stereo)
      , m_format(toLower(fp.getType())) {}

  std::shared_ptr<FrameData> take(int frame) {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_pending.find(frame);
    if (it == m_pending.end()) return std::make_shared<FrameData>();
    std::shared_ptr<FrameData> data = it->second;
    m_pending.erase(it);
    return data;
  }

  void onFrameRasters(int frame, const TRasterP &left,
                      const TRasterP &right) override {
    if (!m_job->wantsBuffers()) return;
    auto data = std::make_shared<FrameData>();
    data->noBuffer = toBuffer(left, data->left, data->leftBuffer, data->leftHash);
    data->hasLeft  = data->noBuffer.empty();
    if (data->hasLeft && right) {
      data->noBuffer =
          toBuffer(right, data->right, data->rightBuffer, data->rightHash);
      data->hasRight = data->noBuffer.empty();
      if (!data->hasRight) data->hasLeft = false;
    }
    std::lock_guard<std::mutex> lock(m_mutex);
    m_pending[frame] = data;
  }

  bool onFrameCompleted(int frame) override {
    std::shared_ptr<FrameData> data = take(frame);
    TFilePath fp = m_fp.withFrame(frame + 1);
    data->file =
        m_stereo ? ::to_string(fp.withName(fp.getName() + "_l")) + " and " +
                       ::to_string(fp.withName(fp.getName() + "_r"))
                 : ::to_string(fp);
    data->frame  = frame + 1;
    data->done   = true;
    data->format = m_format;
    m_job->deliver(data);
    return !m_job->m_canceled;
  }
  bool onFrameFailed(int frame, TException &e) override {
    std::shared_ptr<FrameData> data = take(frame);
    data->hasLeft = data->hasRight = false;
    data->file    = ::to_string(m_fp.withFrame(frame + 1));
    data->message = ::to_string(e.getMessage());
    data->frame   = frame + 1;
    data->format  = m_format;
    m_job->deliver(data);
    return !m_job->m_canceled;
  }
  // m_ended last: who waits for it deletes this
  void onSequenceCompleted(const TFilePath &fp) override {
    m_job->reportEnd(-1, true, toUtf8(fp));
    m_ended = true;
  }
  void onSequenceFailed(const TFilePath &fp) override {
    m_job->reportEnd(-1, false, toUtf8(fp));
    m_ended = true;
  }
};

// tcomposer's MyMultimediaRenderListener, reporting instead of printing.
class MultimediaListener final : public MultimediaRenderer::Listener {
public:
  RenderJob::Imp *m_job;
  std::string m_file, m_format;
  int m_columns = 0;  // ended

  MultimediaListener(RenderJob::Imp *job, const TFilePath &fp)
      : m_job(job), m_file(::to_string(fp)), m_format(toLower(fp.getType())) {}

  std::shared_ptr<FrameData> make(int frame, int column) {
    auto data    = std::make_shared<FrameData>();
    data->frame  = frame + 1;
    data->column = column;
    data->file   = m_file;
    data->format = m_format;
    if (m_job->wantsBuffers())
      data->noBuffer = "multimedia rendering: no buffers in this version";
    return data;
  }
  bool onFrameCompleted(int frame, int column) override {
    auto data  = make(frame, column);
    data->done = true;
    m_job->deliver(data);
    return !m_job->m_canceled;
  }
  bool onFrameFailed(int frame, int column, TException &e) override {
    auto data     = make(frame, column);
    data->message = ::to_string(e.getMessage());
    m_job->deliver(data);
    return !m_job->m_canceled;
  }
  void onSequenceCompleted(int) override {
    m_job->reportEnd(m_columns++, true, "");
  }
  void onRenderCompleted() override {}  // not called after a cancel
};

namespace {

// Every report posted to the main thread before this call has arrived when
// it returns.
void flushMainThread() {
  std::atomic<bool> flushed(false);
  TThread::mainThreadDispatcher()->post([&flushed] { flushed = true; });
  TThread::mainThreadDispatcher()->waitUntil(
      [&flushed] { return flushed.load(); });
}

}  // namespace

//------------------------------------------------------------------------------

// The frames of the scene to compute, and how much later than its left eye
// the right one is.
Status RenderJob::Imp::frames(RenderFrames &out, double &rightEye) const {
  ToonzScene *scene        = m_scene->m_scene;
  TOutputProperties *op    = scene->getProperties()->getOutputProperties();
  const TRenderSettings rs = op->getRenderSettings();
  const double stretchTo   = (double)rs.m_timeStretchTo;
  const double stretchFrom = (double)rs.m_timeStretchFrom;
  const OutputInfo settings = outputOf(m_scene);
  const int step            = m_stepSet ? m_step : settings.step;
  // tcomposer looped for ever on these
  if (step < 1)
    return Status(Code::invalidArgument, "the step must be 1 or more");
  // tcomposer waited for ever on an empty range
  const Status empty(Code::invalidArgument,
                     "the range is empty: it ends before it starts");

  if (application()) {  // RenderCommand::init()
    int r0, r1, ignored;
    op->getRange(r0, r1, ignored);
    if (m_rangeSet) {
      r0 = m_from - 1;
      r1 = m_to - 1;
    }
    if (!clampRenderRange(r0, r1, scene->getFrameCount())) return empty;
    out      = applicationRenderFrames(r0, r1, step, stretchFrom, stretchTo);
    rightEye = out.m_halfFrame;
    return Status();
  }

  // tcomposer's main() and generateMovie(): its own range, and the frames
  // as the application takes them (known issue 104: with a time stretch it
  // took the range as frames of the stretched scene, and its right eye was
  // at the left one's instant, so a scene rendered in a batch or on the farm
  // came out otherwise than from the application)
  int r0 = (m_rangeSet ? m_from : settings.from) - 1;
  int r1 = (m_rangeSet ? m_to : settings.to) - 1;
  if (r0 < 0) r0 = 0;
  if (r1 < 0 || r1 >= scene->getFrameCount()) r1 = scene->getFrameCount() - 1;
  if (r1 < r0) return empty;
  out      = applicationRenderFrames(r0, r1, step, stretchFrom, stretchTo);
  rightEye = out.m_halfFrame;
  return Status();
}

//------------------------------------------------------------------------------

Status RenderJob::Imp::start() {
  ToonzScene *scene = m_scene->m_scene;
  TOutputProperties *outProp = scene->getProperties()->getOutputProperties();
  // the scene the texture styles decode their paths with is the one being
  // rendered, whatever was opened since (known issue 51); the program has
  // seen to it for its own scene
  if (!m_scene->m_adopted) setCurrentScene(scene);

  RenderFrames toRender;
  double rightEye;
  Status framesStatus = frames(toRender, rightEye);
  if (!framesStatus.ok()) return framesStatus;
  if (m_multimedia >= 0) outProp->setMultimediaRendering(m_multimedia);
  int threadCount = resolvedThreads();
  int maxTileSize = resolvedTile();
  if (!application()) TPassiveCacheManager::instance()->setEnabled(false);

  // tcomposer's generateMovie()
  const TFilePath &fp = m_localOutPath;
  TOutputProperties outputSettings = *outProp;
  setCameraSize(scene->getCurrentCamera()->getSize().lx);
  if (m_output != Output::buffers) TSystem::touchParentDir(fp);
  std::string ext = fp.getType();

#ifdef _WIN32
  if (ext == "avi" && m_output != Output::buffers) {
    TPropertyGroup *props = outProp->getFileFormatProperties(ext);
    std::string codecName = props->getProperty(0)->getValueAsString();
    TDimension res        = scene->getCurrentCamera()->getRes();
    if (!AviCodecRestrictions::canWriteMovie(::to_wstring(codecName), res))
      return Status(Code::badInput,
                    "The resolution of the output camera does not fit with "
                    "the options chosen for the output file format.");
  }
#endif

  TPointD camDpi    = scene->getCurrentCamera()->getDpi();
  double cameraXDpi = camDpi.x, cameraYDpi = camDpi.y;

  int which = outputSettings.getWhichLevels();
  TRenderSettings rs = outputSettings.getRenderSettings();
  rs.m_maxTileSize   = maxTileSize;
  if (m_shrinkSet)
    rs.m_shrinkX = rs.m_shrinkY = m_shrink;
  else if (!application())
    rs.m_shrinkY = rs.m_shrinkX;
  const int shrink = rs.m_shrinkX;

  int multimediaRender = outputSettings.getMultimediaRendering();
  if (multimediaRender) {
    MultimediaRenderer multimediaRenderer(scene, fp, multimediaRender,
                                          threadCount);
    multimediaRenderer.setRenderSettings(rs);
    multimediaRenderer.setDpi(cameraXDpi, cameraYDpi);
    multimediaRenderer.enablePrecomputing(true);
    for (double r : toRender.m_frames) multimediaRenderer.addFrame(r);
    // an overestimate, as tcomposer's: the columns that do not appear on
    // some frames are not rendered there
    m_total = multimediaRenderer.getFrameCount() *
              multimediaRenderer.getColumnsCount();
    MultimediaListener listener(this, fp);
    multimediaRenderer.addListener(&listener);
    m_multimediaRender = true;
    reportPrepared(0, multimediaRenderer.getFrameCount(),
                   multimediaRenderer.getColumnsCount());
    struct Running {  // for cancel()
      RenderJob::Imp &job;
      Running(RenderJob::Imp &j, MultimediaRenderer *renderer) : job(j) {
        std::lock_guard<std::mutex> lock(job.m_rendererMutex);
        job.m_multimediaRenderer = renderer;
        if (job.m_canceled) renderer->onCanceled();
      }
      ~Running() {
        std::lock_guard<std::mutex> lock(job.m_rendererMutex);
        job.m_multimediaRenderer = nullptr;
      }
    };
    m_started = true;
    {
      Running running(*this, &multimediaRenderer);
      multimediaRenderer.start();  // returns when the render has ended
    }
    flushMainThread();
    reportEnd(-1, !m_canceled, "");
    m_ended = true;
    finish();
    return Status();
  }

  std::unique_ptr<MovieRenderer> movie(
      new MovieRenderer(scene, fp, threadCount, false));
  movie->setRenderSettings(rs);
  movie->setDpi(cameraXDpi, cameraYDpi);
  movie->enablePrecomputing(m_precompute);
  movie->setWriteFiles(m_output != Output::buffers);
  const int frameCount = (int)toRender.m_frames.size();
  m_total              = frameCount;
  std::unique_ptr<MovieListener> listener(
      new MovieListener(this, fp, rs.m_stereoscopic));
  movie->addListener(listener.get());

  // The application's background: the fx tree takes the scene's colour as it
  // is built, so that it is the scene's own again before this returns.
  struct SceneBackground {
    TSceneProperties *properties;
    TPixel32 color;
    ~SceneBackground() {
      if (properties) properties->setBgColor(color);
    }
  } background{nullptr, scene->getProperties()->getBgColor()};
  struct WriterBackground {  // if this throws
    RenderJob::Imp *job;
    ~WriterBackground() {
      if (job) job->resetWriterBackground();
    }
  } writerBackground{this};
  if (application()) {
    TPixel32 opaque = background.color;
    opaque.m        = 255;
    if (isMovieTypeOpaque(ext)) {
      background.properties = scene->getProperties();
      background.properties->setBgColor(opaque);
    } else {  // for what has no alpha channel (TImageWriter::save())
      TImageWriter::setBackgroundColor(opaque);
      m_writerBackground = true;
    }
  }

  auto build = [&](double frame) {
    return (TRasterFxP)buildSceneFx(scene, scene->getXsheet(), frame, which,
                                    shrink, false);
  };
  for (int i = 0; i < frameCount; ++i) {
    const double r = toRender.m_frames[i];
    reportPrepared(i, frameCount, 0);
    TFxPair fx;
    if (rs.m_stereoscopic) scene->shiftCameraX(-rs.m_stereoscopicShift / 2);
    fx.m_frameA = build(r);
    if (rs.m_fieldPrevalence != TRenderSettings::NoField)
      fx.m_frameB = build(r + toRender.m_halfFrame);
    else if (rs.m_stereoscopic) {
      scene->shiftCameraX(rs.m_stereoscopicShift);
      fx.m_frameB = build(r + rightEye);
      scene->shiftCameraX(-rs.m_stereoscopicShift / 2);
    } else
      fx.m_frameB = TRasterFxP();
    movie->addFrame(r, fx);
    if (m_canceled) break;  // by the prepare callback: none is computed
  }
  reportPrepared(frameCount, frameCount, 0);
  writerBackground.job = nullptr;  // until the render ends

  {
    std::lock_guard<std::mutex> lock(m_rendererMutex);
    m_movie    = std::move(movie);
    m_listener = std::move(listener);
    m_started  = true;
    m_movie->start();
    if (m_canceled) m_movie->getTRenderer()->stopRendering(false);
  }
  return Status();
}

void RenderJob::Imp::finish() {
  {
    std::lock_guard<std::mutex> lock(m_rendererMutex);
    m_movie.reset();
    m_listener.reset();
  }
  // the multimedia total was an estimate (columns x frames): what was
  // rendered
  if (m_multimediaRender) m_total = m_done + m_failed + m_skipped;
  // the frames never reported (canceled before they were computed)
  int unreported = m_total - m_done - m_failed - m_skipped;
  if (unreported > 0) m_skipped += unreported;
  if (m_canceled || (m_failed == 0 && m_done == m_total))
    m_status = Status();
  else
    m_status = Status(Code::internal,
                      (std::to_string(m_total - m_done) + " of " +
                       std::to_string(m_total) + " frames were not written")
                          .c_str());
}

//==============================================================================

RenderJob *Scene::newRenderJob(const char *outputPath,
                               Status *status) noexcept {
  if (status) *status = Status();
  if (m_imp->m_fileOnly) {
    report(status, Code::invalidArgument,
           "a scene opened as a file only is not rendered");
    return nullptr;
  }
  if (m_imp->m_config->use != EngineUse::render) {
    report(status, Code::invalidArgument,
           "only an engine for renders renders (EngineUse::render)");
    return nullptr;
  }
  try {
    ToonzScene *scene = m_imp->m_scene;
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

RenderJob::~RenderJob() {
  if (m_imp->m_started && !m_imp->m_ended) {
    if (m_imp->m_listener && m_imp->m_listener->m_ended) {
      // nobody waited, and nothing is left to come: the frames' reports
      // were before the end's
      m_imp->m_ended = true;
      m_imp->finish();
    } else {
      cancel();
      wait(-1);
    }
  }
  delete m_imp;
}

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
void RenderJob::setOutput(Output output) noexcept { m_imp->m_output = output; }
void RenderJob::setWay(RenderWay way) noexcept { m_imp->m_way = way; }
void RenderJob::setPrecompute(bool on) noexcept { m_imp->m_precompute = on; }
void RenderJob::setPrepareCallback(PrepareFunction function,
                                   void *context) noexcept {
  m_imp->m_prepareCallback = function;
  m_imp->m_prepareContext  = context;
}
void RenderJob::setEndCallback(EndFunction function, void *context) noexcept {
  m_imp->m_endCallback = function;
  m_imp->m_endContext  = context;
}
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
int RenderJob::framesSkipped() const noexcept { return m_imp->m_skipped; }
bool RenderJob::finished() const noexcept { return m_imp->m_ended; }
bool RenderJob::canceled() const noexcept { return m_imp->m_canceled; }
Status RenderJob::status() const noexcept { return m_imp->m_status; }

//------------------------------------------------------------------------------

Status RenderJob::start() noexcept {
  Imp &job = *m_imp;
  if (job.m_started)
    return Status(Code::invalidArgument, "the render was started already");
  job.m_total = job.m_done = job.m_failed = job.m_skipped = 0;
  try {
    Status status = job.start();
    if (!status.ok()) {
      job.m_status  = status;
      job.m_started = true;
      job.m_ended   = true;
    }
    return status;
  } catch (TException &e) {
    job.m_status = Status(Code::internal, ::to_string(e.getMessage()).c_str());
  } catch (std::exception &e) {
    job.m_status = Status(Code::internal, e.what());
  } catch (...) {
    job.m_status = Status(Code::internal, "unknown exception while rendering");
  }
  job.m_started = true;
  job.m_ended   = true;
  return job.m_status;
}

bool RenderJob::wait(int timeoutMs, Status *status) noexcept {
  Imp &job = *m_imp;
  if (status) *status = Status();
  if (!job.m_started) {
    if (status)
      *status = Status(Code::invalidArgument, "the render was not started");
    return false;
  }
  if (job.m_ended) return true;
  if (!TThread::mainThreadDispatcher()->isMainThread()) {
    assert(!"RenderJob::wait() must be called on the main thread");
    if (status)
      *status = Status(Code::environment,
                       "RenderJob::wait() must be called on the main thread");
    return false;
  }
  try {
    MovieListener *listener = job.m_listener.get();
    auto ended = [listener] { return listener->m_ended.load(); };
    if (timeoutMs < 0)
      TThread::mainThreadDispatcher()->waitUntil(ended);
    else {
      // something must wake the wait now and then to see the deadline
      auto deadline = std::chrono::steady_clock::now() +
                      std::chrono::milliseconds(timeoutMs);
      std::atomic<bool> stop(false);
      std::thread waker([&stop] {
        while (!stop) {
          std::this_thread::sleep_for(std::chrono::milliseconds(10));
          TThread::mainThreadDispatcher()->post([] {});
        }
      });
      TThread::mainThreadDispatcher()->waitUntil([&] {
        return ended() || std::chrono::steady_clock::now() > deadline;
      });
      stop = true;
      waker.join();
      if (!ended()) return false;
    }
    flushMainThread();
    job.m_ended = true;
    job.finish();
    return true;
  } catch (...) {
    if (status) *status = Status(Code::internal, "exception while waiting");
    return false;
  }
}

void RenderJob::cancel() noexcept {
  Imp &job = *m_imp;
  job.m_canceled = true;
  try {
    std::lock_guard<std::mutex> lock(job.m_rendererMutex);
    if (job.m_movie) job.m_movie->getTRenderer()->stopRendering(false);
    if (job.m_multimediaRenderer) {
      if (TThread::mainThreadDispatcher()->isMainThread())
        job.m_multimediaRenderer->stopAfterCurrent();
      else
        job.m_multimediaRenderer->onCanceled();
    }
  } catch (...) {
  }
}

Status RenderJob::run() noexcept {
  if (!TThread::mainThreadDispatcher()->isMainThread()) {
    assert(!"RenderJob::run() must be called on the main thread");
    return Status(Code::environment,
                  "RenderJob::run() must be called on the main thread");
  }
  Status started = start();
  if (!started.ok()) return started;
  Status waited;
  if (!wait(-1, &waited)) return waited;
  return status();
}

}  // namespace nt
