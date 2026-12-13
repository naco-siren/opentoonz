#include "application_render.h"

#include "engine/ntpixelbuffer.h"

#include "timage_io.h"
#include "tlevel_io.h"
#include "traster.h"
#include "trasterfx.h"
#include "trasterimage.h"
#include "tsystem.h"
#include "tthreadmessage.h"

#include "toonz/movierenderer.h"
#include "toonz/multimediarenderer.h"
#include "toonz/preferences.h"
#include "toonz/renderframes.h"
#include "toonz/scenefx.h"
#include "toonz/sceneproperties.h"
#include "toonz/tcamera.h"
#include "toonz/toonzscene.h"
#include "toutputproperties.h"

#include <atomic>
#include <cstdint>
#include <limits>
#include <mutex>

namespace application_render {
namespace {

std::string hash(const TRasterP &raster, int corner[4]) {
  TRaster32P ras = raster;
  if (!ras) return raster ? "not 8-bit" : "";
  const int lx = ras->getLx(), ly = ras->getLy();
  std::vector<std::uint8_t> data;
  data.reserve(std::size_t(lx) * ly * 4);
  ras->lock();
  for (int y = ly - 1; y >= 0; --y) {
    const TPixel32 *pix = ras->pixels(y);
    for (int x = 0; x < lx; ++x, ++pix)
      data.insert(data.end(), {pix->r, pix->g, pix->b, pix->m});
  }
  if (corner) {
    const TPixel32 pix = ras->pixels(0)[0];
    corner[0] = pix.r, corner[1] = pix.g, corner[2] = pix.b, corner[3] = pix.m;
  }
  ras->unlock();
  nt::PixelBuffer buffer;
  buffer.width  = lx;
  buffer.height = ly;
  buffer.stride = std::size_t(lx) * 4;
  buffer.flags  = nt::premultiplied;
  buffer.data   = data.data();
  char h[72];
  nt::pixelHash(buffer, h);
  return h;
}

//-----------------------------------------------------------------------------
// resetBgColor()

ToonzScene *g_scene = nullptr;
TPixel32 g_priorBgColor;

void resetBgColor() {
  g_scene->getProperties()->setBgColor(g_priorBgColor);

  // revert background color settings
  TImageWriter::setBackgroundColor(
      Preferences::instance()->getRasterBackgroundColor());
}

//-----------------------------------------------------------------------------

// RenderListener
class Listener final : public MovieRenderer::Listener {
public:
  Render &m_out;
  std::mutex m_mutex;
  std::atomic<bool> m_ended{false};

  Listener(Render &out) : m_out(out) {}

  void onFrameRasters(int frame, const TRasterP &left,
                      const TRasterP &right) override {
    Pixels pixels;
    pixels.left  = hash(left, pixels.corner);
    pixels.right = hash(right, nullptr);
    std::lock_guard<std::mutex> lock(m_mutex);
    m_out.pixels[frame] = pixels;
  }
  bool onFrameCompleted(int frame) override {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_out.reported.push_back({frame, -1});
    return true;
  }
  bool onFrameFailed(int frame, TException &) override {
    {
      std::lock_guard<std::mutex> lock(m_mutex);
      ++m_out.failed;
    }
    return onFrameCompleted(frame);
  }
  void onSequenceCompleted(const TFilePath &) override {
    resetBgColor();
    m_ended = true;
  }
  // (the application did not see this: its dialog stayed)
  void onSequenceFailed(const TFilePath &) override { m_ended = true; }
};

void rasterRender(ToonzScene *scene, const Options &options,
                  const RenderFrames &frames, int step, Render &out) {
  const TFilePath m_fp = options.path;
  std::string ext      = m_fp.getType();
  const int numFrames  = (int)frames.m_frames.size();

  TPixel32 currBgColor = scene->getProperties()->getBgColor();
  g_scene              = scene;
  g_priorBgColor       = currBgColor;
  currBgColor.m        = 255;
  if (isMovieTypeOpaque(ext)) {
    scene->getProperties()->setBgColor(currBgColor);
  }
  // for non alpha-enabled images (like jpg), background color will be inserted
  // in  TImageWriter::save() (see timage_io.cpp)
  else
    TImageWriter::setBackgroundColor(currBgColor);

  // Extract output properties
  TOutputProperties *prop = scene->getProperties()->getOutputProperties();

  // Build thread count
  int index = prop->getThreadIndex();

  const int procCount       = TSystem::getProcessorCount();
  const int threadCounts[3] = {1, procCount / 2, procCount};

  int threadCount = options.threads ? options.threads : threadCounts[index];

  MovieRenderer movieRenderer(scene, m_fp, threadCount, false);
  movieRenderer.setWriteFiles(options.writeFiles);  // (the test's)

  TRenderSettings rs = prop->getRenderSettings();

  // Build raster granularity size
  index = prop->getMaxTileSizeIndex();

  const int maxTileSizes[4] = {
      (std::numeric_limits<int>::max)(), TOutputProperties::LargeVal,
      TOutputProperties::MediumVal, TOutputProperties::SmallVal};
  rs.m_maxTileSize = maxTileSizes[index];

  /*-- Set RenderSettings --*/
  movieRenderer.setRenderSettings(rs);
  /*-- Get and set camera DPI --*/
  TPointD cameraDpi = scene->getCurrentCamera()->getDpi();
  movieRenderer.setDpi(cameraDpi.x, cameraDpi.y);
  // Precomputing causes a long delay for ffmpeg imported types
  if (!options.precompute)
    movieRenderer.enablePrecomputing(false);
  else
    movieRenderer.enablePrecomputing(true);

  /*-- Create progress dialog --*/
  out.dialogTotal = ((numFrames - 1) / step) + 1;
  Listener listener(out);
  movieRenderer.addListener(&listener);

  bool fieldRendering = rs.m_fieldPrevalence != TRenderSettings::NoField;

  /*-- Progress bar showing buildSceneFx progress --*/
  out.schematicMaximum = numFrames - 1;

  for (int i = 0; i < numFrames; ++i) {
    const double r = frames.m_frames[i];
    out.schematic.push_back(i);

    if (rs.m_stereoscopic) scene->shiftCameraX(-rs.m_stereoscopicShift / 2);
    TFxPair fx;
    fx.m_frameA = buildSceneFx(scene, r, rs.m_shrinkX, false);

    if (fieldRendering)
      fx.m_frameB =
          buildSceneFx(scene, r + frames.m_halfFrame, rs.m_shrinkX, false);
    else if (rs.m_stereoscopic) {
      scene->shiftCameraX(rs.m_stereoscopicShift);
      fx.m_frameB =
          buildSceneFx(scene, r + frames.m_halfFrame, rs.m_shrinkX, false);
      scene->shiftCameraX(-rs.m_stereoscopicShift / 2);
    } else
      fx.m_frameB = TRasterFxP();
    /*-- Register Fx for each frame to movieRenderer --*/
    movieRenderer.addFrame(r, fx);
  }

  movieRenderer.start();

  // (the test's: the application went back to its event loop)
  TThread::mainThreadDispatcher()->waitUntil(
      [&listener] { return listener.m_ended.load(); });
}

//-----------------------------------------------------------------------------

// MultimediaProgressBar
class MultimediaListener final : public MultimediaRenderer::Listener {
public:
  Render &m_out;
  std::mutex m_mutex;
  int m_column = 0;

  MultimediaListener(Render &out) : m_out(out) {}

  bool onFrameCompleted(int frame, int column) override {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_out.reported.push_back({frame, column});
    return true;
  }
  bool onFrameFailed(int frame, int column, TException &) override {
    {
      std::lock_guard<std::mutex> lock(m_mutex);
      ++m_out.failed;
    }
    return onFrameCompleted(frame, column);
  }
  void onSequenceCompleted(int) override {}
  void onRenderCompleted() override {}
};

void multimediaRender(ToonzScene *scene, const Options &options,
                      const RenderFrames &frames, Render &out) {
  TOutputProperties *prop = scene->getProperties()->getOutputProperties();

  // Build thread count
  int index = prop->getThreadIndex();

  const int procCount       = TSystem::getProcessorCount();
  const int threadCounts[3] = {1, procCount / 2, procCount};

  int threadCount = options.threads ? options.threads : threadCounts[index];

  // Build raster granularity size
  index = prop->getMaxTileSizeIndex();

  const int maxTileSizes[4] = {
      (std::numeric_limits<int>::max)(), TOutputProperties::LargeVal,
      TOutputProperties::MediumVal, TOutputProperties::SmallVal};

  TRenderSettings rs = prop->getRenderSettings();
  rs.m_maxTileSize   = maxTileSizes[index];

  MultimediaRenderer multimediaRenderer(
      scene, options.path, prop->getMultimediaRendering(), threadCount);
  multimediaRenderer.setRenderSettings(rs);

  TPointD cameraDpi = scene->getCurrentCamera()->getDpi();
  multimediaRenderer.setDpi(cameraDpi.x, cameraDpi.y);
  multimediaRenderer.enablePrecomputing(true);

  for (double r : frames.m_frames) multimediaRenderer.addFrame(r);

  MultimediaListener listener(out);
  out.dialogTotal = multimediaRenderer.getFrameCount() *
                    multimediaRenderer.getColumnsCount();
  multimediaRenderer.addListener(&listener);

  multimediaRenderer.start();
}

}  // namespace

//-----------------------------------------------------------------------------

bool render(ToonzScene *scene, const Options &options, Render &out) {
  // init()
  TOutputProperties &outputSettings =
      *scene->getProperties()->getOutputProperties();
  int r0, r1, step;
  outputSettings.getRange(r0, r1, step);
  if (!clampRenderRange(r0, r1, scene->getFrameCount())) return false;
  const TRenderSettings &rs = outputSettings.getRenderSettings();
  const RenderFrames frames = applicationRenderFrames(
      r0, r1, step, (double)rs.m_timeStretchFrom, (double)rs.m_timeStretchTo);

  // doRender()
  if (outputSettings.getMultimediaRendering())
    multimediaRender(scene, options, frames, out);
  else
    rasterRender(scene, options, frames, step, out);
  return true;
}

//-----------------------------------------------------------------------------

std::string fileHash(const TFilePath &file, int corner[4]) {
  TImageReaderP reader(file);
  TRasterImageP image = reader->load();
  return image ? hash(image->getRaster(), corner) : "unreadable";
}

}  // namespace application_render
