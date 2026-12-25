// Level conversion (step 11.1b of doc/nexttoonz_core_noqt.md): what
// tconverter's convert() and its four convertFrom*() did, frame for frame,
// with its quirks, but for two of its bugs:
// - the palette of a full raster level converted to tlv was owned twice (a
//   std::unique_ptr, and the images' and the level writer's smart
//   pointers), so it was deleted while the writer still held it, which
//   wrote it from freed memory at its end (known issue 60, its second
//   half: a crash now and then, an assertion in the builds that have them);
// - a width for a vector level asked the level for an image size it has
//   not (known issue 61: a null pointer); vectors are scaled from their
//   bounding box instead, as they always were;
// - the vector frames were read without the level's palette, so their
//   bounding box, which counts the strokes whose style it finds, was empty
//   and every frame came out 1 x 1 (known issue 62, step 11.1c, decision
//   of 2026-11-30).
// What tconverter printed is the shell's (tconverter.cpp); the frames'
// outcomes come to it through the frame callback.

#include "engine/ntconvertjob.h"
#include "engine/ntengine.h"
#include "ntengine_p.h"

#include "tconvert.h"
#include "texception.h"
#include "tfilepath.h"
#include "tgeometry.h"
#include "timage_io.h"
#include "timageinfo.h"
#include "tlevel.h"
#include "tlevel_io.h"
#include "tpalette.h"
#include "tproperty.h"
#include "trasterimage.h"
#include "trop.h"
#include "tropcm.h"
#include "tstream.h"
#include "tsystem.h"
#include "ttoonzimage.h"
#include "tvectorimage.h"
#include "tvectorrasterizer.h"
#include "tvectorrenderdata.h"

#include "toutputproperties.h"
#include "trasterfx.h"
#include "toonz/preferences.h"
#include "toonz/sceneproperties.h"
#include "toonz/toonzscene.h"
#include "toonz/vectorrasterizergl.h"
#include "toonz/withoutopengl.h"

#include <exception>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace nt {

using namespace detail;

struct ConvertJob::Imp {
  TFilePath m_source, m_target;
  TLevelReaderP m_reader;
  TLevelP m_level;
  bool m_hasRange = false;
  int m_from = 0, m_to = 0;
  bool m_hasWidth = false;
  int m_width     = 0;
  const EngineConfig *m_config = nullptr;  // the engine's
  const Scene::Imp *m_scene    = nullptr;
  ConvertFunction m_callback = nullptr;
  void *m_context            = nullptr;
  bool m_ran                 = false;
  int m_done = 0, m_failed = 0;

  std::vector<TFrameId> frames() const;
  void reportFrame(const TFrameId &fid, bool done);

  void fromToonzRaster(const TLevelWriterP &lw,
                       const std::vector<TFrameId> &frames, const TAffine &aff,
                       TRop::ResampleFilterType resType, Status &status);
  void fromVectors(const TLevelWriterP &lw,
                   const std::vector<TFrameId> &frames);
  void fromFullRaster(const TLevelWriterP &lw,
                      const std::vector<TFrameId> &frames, const TAffine &aff,
                      TRop::ResampleFilterType resType);
  void fromFullRasterToToonzRaster(const TLevelWriterP &lw,
                                   const std::vector<TFrameId> &frames,
                                   const TAffine &aff,
                                   TRop::ResampleFilterType resType);
};

namespace {

TRop::ResampleFilterType filterOf(TRenderSettings::ResampleQuality quality) {
  switch (quality) {
  case TRenderSettings::StandardResampleQuality:
    return TRop::Triangle;
  case TRenderSettings::ImprovedResampleQuality:
    return TRop::Hann2;
  case TRenderSettings::HighResampleQuality:
    return TRop::Hamming3;
  case TRenderSettings::Triangle_FilterResampleQuality:
    return TRop::Triangle;
  case TRenderSettings::Mitchell_FilterResampleQuality:
    return TRop::Mitchell;
  case TRenderSettings::Cubic5_FilterResampleQuality:
    return TRop::Cubic5;
  case TRenderSettings::Cubic75_FilterResampleQuality:
    return TRop::Cubic75;
  case TRenderSettings::Cubic1_FilterResampleQuality:
    return TRop::Cubic1;
  case TRenderSettings::Hann2_FilterResampleQuality:
    return TRop::Hann2;
  case TRenderSettings::Hann3_FilterResampleQuality:
    return TRop::Hann3;
  case TRenderSettings::Hamming2_FilterResampleQuality:
    return TRop::Hamming2;
  case TRenderSettings::Hamming3_FilterResampleQuality:
    return TRop::Hamming3;
  case TRenderSettings::Lanczos2_FilterResampleQuality:
    return TRop::Lanczos2;
  case TRenderSettings::Lanczos3_FilterResampleQuality:
    return TRop::Lanczos3;
  case TRenderSettings::Gauss_FilterResampleQuality:
    return TRop::Gauss;
  case TRenderSettings::ClosestPixel_FilterResampleQuality:
    return TRop::ClosestPixel;
  case TRenderSettings::Bilinear_FilterResampleQuality:
    return TRop::Bilinear;
  default:
    return TRop::Triangle;
  }
}

std::string messageOf(const std::exception &e) { return e.what(); }

}  // namespace

// tconverter's getFrameIds()
std::vector<TFrameId> ConvertJob::Imp::frames() const {
  std::vector<TFrameId> frames;
  if (!m_level || m_level->begin() == m_level->end()) return frames;
  TLevel::Iterator begin = m_level->begin();
  TLevel::Iterator end   = m_level->end();
  end--;
  TFrameId r0, r1;
  if (m_hasRange) {
    r0 = TFrameId(m_from);
    r1 = TFrameId(m_to);
    if (r0 > r1) std::swap(r0, r1);
  } else {
    r0 = begin->first;
    r1 = end->first;
  }
  TLevel::Iterator it = begin;
  if (r0 <= end->first) {
    while (it->first < r0) ++it;
  }
  while (it != m_level->end() && r1 >= it->first) {
    frames.push_back(it->first);
    ++it;
  }
  return frames;
}

void ConvertJob::Imp::reportFrame(const TFrameId &fid, bool done) {
  ++(done ? m_done : m_failed);
  if (!m_callback) return;
  std::string id = fid.expand();
  ConvertReport report;
  report.frame   = fid.getNumber();
  report.frameId = id.c_str();
  report.done    = done;
  m_callback(m_context, report);
}

// tconverter's convertFromCM()
void ConvertJob::Imp::fromToonzRaster(const TLevelWriterP &lw,
                                      const std::vector<TFrameId> &frames,
                                      const TAffine &aff,
                                      TRop::ResampleFilterType resType,
                                      Status &status) {
  TPaletteP plt = m_level->getPalette();
  TDimension dim(0, 0);  // every frame must have the size of the first
  for (size_t i = 0; i < frames.size(); i++) {
    try {
      TImageReaderP ir = m_reader->getFrameReader(frames[i]);
      TImageP img      = ir->load();
      TToonzImageP toonzImage(img);
      if (!toonzImage) continue;  // neither written nor failed, as it was

      double xdpi, ydpi;
      toonzImage->getDpi(xdpi, ydpi);
      TRasterCM32P rasCMImage = toonzImage->getRaster();

      if (i == 0)
        dim = rasCMImage->getSize();
      else if (dim != rasCMImage->getSize()) {
        status = Status(Code::badInput,
                        "Cannot continue to convert: not valid level!");
        return;
      }

      TRaster32P ras(convert(aff * convert(rasCMImage->getBounds())).getSize());
      if (!aff.isIdentity())
        TRop::resample(ras, rasCMImage, plt, aff, resType);
      else
        TRop::convert(ras, rasCMImage, plt);

      TRasterImageP rasImage(ras);
      rasImage->setDpi(xdpi, ydpi);
      TImageWriterP iw = lw->getFrameWriter(frames[i]);
      iw->save(rasImage);
      reportFrame(frames[i], true);
    } catch (...) {
      reportFrame(frames[i], false);
    }
  }
}

// tconverter's convertFromVI(), each frame given the level's palette (known
// issue 62); a frame that does not load is left out of the second loop,
// which still pairs the images with the frames by position, as it did
void ConvertJob::Imp::fromVectors(const TLevelWriterP &lw,
                                  const std::vector<TFrameId> &frames) {
  TPaletteP plt = m_level->getPalette();
  std::vector<TVectorImageP> images;
  TRectD maxBbox;
  TAffine aff;

  for (size_t i = 0; i < frames.size(); i++) {
    try {
      TImageReaderP ir  = m_reader->getFrameReader(frames[i]);
      TVectorImageP img = ir->load();
      if (img) img->setPalette(plt.getPointer());
      images.push_back(img);
      maxBbox += img->getBBox();
    } catch (...) {
      reportFrame(frames[i], false);
    }
  }

  maxBbox = maxBbox.enlarge(2);
  if (m_hasWidth && m_width)
    aff = TScale(static_cast<double>(m_width) / maxBbox.getLx());
  maxBbox = aff * maxBbox;

  for (size_t i = 0; i < images.size(); i++) {
    try {
      TVectorImageP vectorImage = images[i];
      if (!vectorImage) continue;

      vectorImage->transform(aff, true);
      const TVectorRenderData rd(TTranslation(-maxBbox.getP00()), TRect(),
                                 plt.getPointer(), 0, true, true);

      // on the CPU if vectors are rasterised there, otherwise through an
      // offscreen OpenGL context
      const TDimension size = convert(maxBbox).getSize();
      TRaster32P rasImage(size);
      if (!TVectorRasterizer::isSelected() ||
          !TVectorRasterizer::rasterize(rasImage, vectorImage, rd)) {
        // (toonzglview's, which the installGraphics hook installs: the
        // engine itself draws with no OpenGL since step 19h); without it,
        // an empty picture
        if (const VectorRasterizerGl* gl = vectorRasterizerGl())
          rasImage = gl->wholeImage(size, rd, vectorImage.getPointer());
        else {
          WithoutOpenGl::report(WithoutOpenGl::VectorLevel);
          rasImage = TRaster32P(size);
          rasImage->clear();
        }
      }
      TImageWriterP iw = lw->getFrameWriter(frames[i]);
      iw->save(TRasterImageP(rasImage));
      reportFrame(frames[i], true);
    } catch (...) {
      reportFrame(frames[i], false);
    }
  }
}

// tconverter's convertFromFullRaster()
void ConvertJob::Imp::fromFullRaster(const TLevelWriterP &lw,
                                     const std::vector<TFrameId> &frames,
                                     const TAffine &aff,
                                     TRop::ResampleFilterType resType) {
  for (size_t i = 0; i < frames.size(); i++) {
    try {
      TImageReaderP ir  = m_reader->getFrameReader(frames[i]);
      TRasterImageP img = ir->load();

      TRaster32P raster(convert(aff * img->getBBox()).getSize());
      if (!aff.isIdentity())
        TRop::resample(raster, img->getRaster(), aff, resType);
      else if (TRaster32P ras32 = img->getRaster())
        raster = ras32;
      else
        TRop::convert(raster, img->getRaster());

      TImageWriterP iw = lw->getFrameWriter(frames[i]);
      iw->save(TRasterImageP(raster));
      reportFrame(frames[i], true);
    } catch (...) {
      reportFrame(frames[i], false);
    }
  }
}

// tconverter's convertFromFullRasterToCm(), the palette in a smart pointer
// (known issue 60)
void ConvertJob::Imp::fromFullRasterToToonzRaster(
    const TLevelWriterP &lw, const std::vector<TFrameId> &frames,
    const TAffine &aff, TRop::ResampleFilterType resType) {
  TPaletteP plt(new TPalette());

  for (size_t i = 0; i < frames.size(); i++) {
    try {
      TImageReaderP ir  = m_reader->getFrameReader(frames[i]);
      TRasterImageP img = ir->load();

      double dpix, dpiy;
      img->getDpi(dpix, dpiy);
      if (dpix == 0 && dpiy == 0)
        dpix = dpiy = Preferences::instance()->getDefLevelDpi();

      TRasterCM32P raster(convert(aff * img->getBBox()).getSize());
      if (!aff.isIdentity()) {
        TRaster32P raux(raster->getSize());
        TRop::resample(raux, img->getRaster(), aff, resType);
        TRop::convert(raster, raux);
      } else
        TRop::convert(raster, img->getRaster());

      TImageWriterP iw = lw->getFrameWriter(frames[i]);
      TToonzImageP outimg(raster, raster->getBounds());
      outimg->setDpi(dpix, dpiy);
      outimg->setPalette(plt.getPointer());
      iw->save(outimg);
      reportFrame(frames[i], true);
    } catch (...) {
      reportFrame(frames[i], false);
    }
  }

  // the palette beside the level
  TFilePath pltPath = lw->getFilePath().withNoFrame().withType("tpl");
  if (TSystem::touchParentDir(pltPath)) {
    if (TSystem::doesExistFileOrLevel(pltPath))
      TSystem::removeFileOrLevel(pltPath);
    try {
      TOStream os(pltPath);
      os << plt.getPointer();
    } catch (...) {
      log(*m_config, LogLevel::warning, "Warning: Could not save palette file");
    }
  }
}

//==============================================================================

ConvertJob::ConvertJob(Imp *imp) noexcept : m_imp(imp) {}

ConvertJob::~ConvertJob() { delete m_imp; }

ConvertJob *Engine::newConvertJob(const char *source, const char *target,
                                  Status *status) noexcept {
  if (status) *status = Status();
  if (!source || !*source || !target || !*target) {
    report(status, Code::invalidArgument, "no source or no target");
    return nullptr;
  }
  try {
    TFilePath src = fromUtf8(source), dst = fromUtf8(target);
    std::string ext = dst.getType();
    if (ext == "3gp" || ext == "pli") {
      report(status, Code::invalidArgument,
             "Cannot convert to ." + ext + " format.");
      return nullptr;
    }
    if (!TSystem::doesExistFileOrLevel(src)) {
      report(status, Code::badInput,
             src.getLevelName() + " level doesn't exist.");
      return nullptr;
    }
    std::unique_ptr<ConvertJob::Imp> imp(new ConvertJob::Imp);
    imp->m_config = &m_imp->m_config;
    imp->m_source = src;
    imp->m_target = dst;
    imp->m_reader = TLevelReaderP(src);
    imp->m_level  = imp->m_reader->loadInfo();
    if (!imp->m_level) {
      report(status, Code::badInput, "cannot read " + toUtf8(src));
      return nullptr;
    }
    return new ConvertJob(imp.release());
  } catch (TException &e) {
    report(status, Code::badInput, ::to_string(e.getMessage()));
  } catch (std::exception &e) {
    report(status, Code::badInput, messageOf(e));
  } catch (...) {
    report(status, Code::badInput, "unknown exception while reading the level");
  }
  return nullptr;
}

int ConvertJob::levelFrameCount() const noexcept {
  return m_imp->m_level ? m_imp->m_level->getFrameCount() : 0;
}

void ConvertJob::setRange(int from, int to) noexcept {
  m_imp->m_hasRange = true;
  m_imp->m_from     = from;
  m_imp->m_to       = to;
}

void ConvertJob::setWidth(int width) noexcept {
  m_imp->m_hasWidth = true;
  m_imp->m_width    = width;
}

void ConvertJob::setScene(const Scene *scene) noexcept {
  m_imp->m_scene = scene ? scene->m_imp : nullptr;
}

void ConvertJob::setFrameCallback(ConvertFunction function,
                                  void *context) noexcept {
  m_imp->m_callback = function;
  m_imp->m_context  = context;
}

int ConvertJob::framesTotal() const noexcept {
  try {
    return int(m_imp->frames().size());
  } catch (...) {
    return 0;
  }
}
int ConvertJob::framesDone() const noexcept { return m_imp->m_done; }
int ConvertJob::framesFailed() const noexcept { return m_imp->m_failed; }

// tconverter's convert(), after the level was read
Status ConvertJob::run() noexcept {
  Imp &d = *m_imp;
  if (d.m_ran)
    return Status(Code::invalidArgument, "a conversion job runs once");
  d.m_ran = true;
  try {
    std::vector<TFrameId> frames = d.frames();

    TAffine aff;
    std::string ext = d.m_source.getType();
    // known issue 61: a vector level has no image size, and needs none
    if (d.m_hasWidth && ext != "pli") {
      int imgLx = d.m_reader->getImageInfo()->m_lx;
      aff       = TScale(static_cast<double>(d.m_width) /
                         static_cast<double>(imgLx));
    }

    TRenderSettings::ResampleQuality quality =
        TRenderSettings::StandardResampleQuality;
    TPropertyGroup *prop = nullptr;
    if (d.m_scene) {
      TOutputProperties *op =
          d.m_scene->m_scene->getProperties()->getOutputProperties();
      quality = op->getRenderSettings().m_quality;
      prop    = op->getFileFormatProperties(d.m_target.getType());
    }
    TRop::ResampleFilterType resType = filterOf(quality);

    Status status;
    {
      TLevelWriterP lw(d.m_target, prop);
      if (ext != "tlv" && ext != "pli") {
        if (d.m_target.getType() == "tlv")
          d.fromFullRasterToToonzRaster(lw, frames, aff, resType);
        else
          d.fromFullRaster(lw, frames, aff, resType);
      } else if (ext == "tlv")
        d.fromToonzRaster(lw, frames, aff, resType, status);
      else
        d.fromVectors(lw, frames);
    }  // the writer ends the level here (a tlv writes its palette)
    return status;
  } catch (TException &e) {
    return Status(Code::internal, ::to_string(e.getMessage()).c_str());
  } catch (std::exception &e) {
    return Status(Code::internal, messageOf(e).c_str());
  } catch (...) {
    return Status(Code::internal, "unknown exception while converting");
  }
}

}  // namespace nt
