

// TnzCore includes
#include "trenderscale.h"
#include "tsystem.h"
#include "tstopwatch.h"
#include "tthreadmessage.h"
#include "timagecache.h"
#include "tlevel_io.h"
#include "trasterimage.h"
#include "timageinfo.h"
#include "trop.h"
#include "tsop.h"

#include "tiio.h"

// TnzLib includes
#include "toonz/toonzscene.h"
#include "toonz/sceneproperties.h"
#include "toonz/txsheet.h"
#include "toonz/tcamera.h"
#include "toonz/preferences.h"
#include "toonz/trasterimageutils.h"
#include "toonz/levelupdater.h"
#include "toutputproperties.h"
#include "toonz/boardsettings.h"
#include "toonz/withouttext.h"
#include "ttextservice.h"

// tcg includes
#include "tcg/tcg_macros.h"

#include <atomic>
#include <chrono>
#include <memory>
#include <locale>
#include <set>
#include <sstream>
#include <string>
#include <thread>

#include "toonz/movierenderer.h"

//**************************************************************************
//    Local Namespace  stuff
//**************************************************************************

namespace {

int RenderSessionId = 0;

//---------------------------------------------------------

void addMark(const TRasterP &mark, TRasterImageP img) {
  TRasterP raster = img->getRaster();

  if (raster->getLx() >= mark->getLx() && raster->getLy() >= mark->getLy()) {
    TRasterP ras = raster->clone();

    int borderx = troundp(0.035 * (ras->getLx() - mark->getLx()));
    int bordery = troundp(0.035 * (ras->getLy() - mark->getLy()));

    TRect rect = TRect(borderx, bordery, borderx + mark->getLx() - 1,
                       bordery + mark->getLy() - 1);
    TRop::over(ras->extract(rect), mark);

    img->setRaster(ras);
  }
}

//---------------------------------------------------------

void getRange(ToonzScene *scene, bool isPreview, int &from, int &to) {
  TSceneProperties *sprop = scene->getProperties();

  int step;
  if (isPreview)
    sprop->getPreviewProperties()->getRange(from, to, step);
  else
    sprop->getOutputProperties()->getRange(from, to, step);

  if (to < 0) {
    TXsheet *xs = scene->getXsheet();

    // NOTE: Use of numeric_limits::min is justified since the type is
    // *INTERGRAL*.
    from = (std::numeric_limits<int>::max)(),
    to   = (std::numeric_limits<int>::min)();

    for (int k = 0; k < xs->getColumnCount(); ++k) {
      int r0, r1;
      xs->getCellRange(k, r0, r1);

      TXshColumn *col         = xs->getColumn(k);
      TXshSoundColumn *sndCol = col ? col->getSoundColumn() : 0;

      if (sndCol) r0 = 0;
      from = std::min(from, r0), to = std::max(to, r1);
    }
  }
}

//---------------------------------------------------------

std::string getPreviewName(unsigned long renderSessionId) {
  return "previewed" + std::to_string(renderSessionId) + ".noext";
}

// QString::number(double): %g with 6 significant digits, in the C locale
// whatever the program's (QCoreApplication sets the environment's on Unix)
std::string numberAsQString(double v) {
  std::ostringstream os;
  os.imbue(std::locale::classic());
  os << v;
  return os.str();
}

// The clapperboard's frames: none when it is off, or without a text
// service (the caller says so)
int boardDuration(BoardSettings *bs) {
  if (!bs->isActive() || !TTextService::service()) return 0;
  return bs->getDuration();
}

}  // namespace

//**************************************************************************
//    MovieRenderer::Imp  definition
//**************************************************************************

class MovieRenderer::Imp final : public TRenderPort, public TSmartObject {
public:
  ToonzScene *m_scene;
  TRenderer m_renderer;
  TFilePath m_fp;

  TRenderSettings m_renderSettings;
  TDimension m_frameSize;
  double m_xDpi, m_yDpi;

  std::set<MovieRenderer::Listener *> m_listeners;
  std::unique_ptr<LevelUpdater> m_levelUpdaterA, m_levelUpdaterB;
  TSoundTrackP m_st;

  std::map<double, std::pair<TRasterP, TRasterP>> m_toBeSaved;
  std::vector<std::pair<double, TFxPair>> m_framesToBeRendered;
  std::string m_renderCacheId;
  /*--- When caching the same raster, gamma only the first one and use the
  result in subsequent frames
  ---*/
  std::map<double, bool> m_toBeAppliedGamma;

  TThread::Mutex m_mutex;

  int m_renderSessionId;
  // what this render left out for want of a text service, said once each
  WithoutText::OncePerRender m_withoutText;
  long m_whiteSample;

  int m_nextFrameIdxToSave;
  int m_savingThreadsCount;
  bool m_firstCompletedRaster;
  bool m_failure;
  bool m_cacheResults;
  bool m_preview;
  bool m_movieType;
  bool m_seqRequired;
  bool m_waitAfterFinish;
  bool m_isClosed = false;  // the movie, on the thread that wrote its end
  bool m_writeFiles = true;  // false: the frames only go to onFrameRasters()

public:
  Imp(ToonzScene *scene, const TFilePath &moviePath, int threadCount,
      bool cacheResults);
  ~Imp();

  // TRenderPort methods

  void onRenderRasterCompleted(const RenderData &renderData) override;
  void onRenderFailure(const RenderData &renderData, TException &e) override;

  /*-- Do not update m_overallRenderedRegion on cancel --*/
  void onRenderFinished(bool isCanceled = false) override;

  void doRenderRasterCompleted(const RenderData &renderData);
  void doPreviewRasterCompleted(const RenderData &renderData);

  // Helper methods

  void prepareForStart();
  void addSoundtrack(int r0, int r1, double fps, int boardDuration = 0);

  // writeInLinearColorSpace : Whether the format will save image in linear
  // color space. (true only in EXR format) writingGamma : Color space gamma to
  // be used for saving in the file ("Color Space Gamma" property in EXR format)
  // renderingGamma : Color space gamma used on rendering ( "Color Space Gamma"
  // value in the Render Settings )
  void postProcessImage(const TRasterImageP &img, bool has64bitOutputSupport,
                        bool writeInLinearColorSpace, bool isFirstTime,
                        double writingGamma, double renderingGamma,
                        const TRasterP &mark, int frame);

  //! Saves the specified rasters at the specified time; returns whether the
  //! frames were successfully saved, and
  //! the associated time-adjusted level frame.
  //! \p applyGamma is m_toBeAppliedGamma[frame], read by the caller under
  //! the mutex (saveFrame runs without it when frames are saved
  //! concurrently).
  std::pair<bool, int> saveFrame(double frame,
                                 const std::pair<TRasterP, TRasterP> &rasters,
                                 bool applyGamma);
  std::string getRenderCacheId();

  // returns board duration in frame
  int addBoard();
  int getBoardDuration() const;  // the frames that addBoard() will write
  // save clapperboard frame (for non-movie formats)
  void saveBoardFrame();
};

//---------------------------------------------------------

MovieRenderer::Imp::Imp(ToonzScene *scene, const TFilePath &moviePath,
                        int threadCount, bool cacheResults)
    : m_scene(scene)
    , m_renderer(threadCount)
    , m_fp(moviePath)
    , m_frameSize(scene->getCurrentCamera()->getRes())
    , m_xDpi(72)
    , m_yDpi(72)
    , m_renderSessionId(RenderSessionId++)
    , m_nextFrameIdxToSave(0)
    , m_savingThreadsCount(0)
    , m_whiteSample(0)
    , m_firstCompletedRaster(
          true)         //< I know, sounds weird - it's just set to false
    , m_failure(false)  //  AFTER the first completed raster gets processed
    , m_cacheResults(cacheResults)
    , m_preview(moviePath.isEmpty())
    , m_movieType(isMovieType(moviePath))
    , m_seqRequired(isSequencialRequired(moviePath)) {
  m_renderCacheId =
      m_fp.withName(m_fp.getName() + "#RENDERID" +
                    std::to_string(m_renderSessionId))
          .getLevelName();

  m_renderer.addPort(this);
  m_waitAfterFinish = m_movieType && !m_seqRequired && threadCount > 1;
}

//---------------------------------------------------------

MovieRenderer::Imp::~Imp() {
  m_renderer.removePort(this);  // Please, note: a TRenderer instance is
                                // currently a shared-pointer-like
}  // object to a private worker. *That* object may outlive the TRenderer
   // instance.

//---------------------------------------------------------

void MovieRenderer::Imp::prepareForStart() {
  struct locals {
    static void eraseUncompatibleExistingLevel(
        const TFilePath &fp, const TDimension &imageSize)  // nothrow
    {
      assert(!fp.isEmpty());

      if (TSystem::doesExistFileOrLevel(fp)) {
        bool remove = false;
        // In case the raster specifics are different from those of a currently
        // existing movie, erase it
        try {
          if (fp.isFfmpegType()) {
            TSystem::removeFileOrLevel(fp);
          } else {
            TLevelReaderP lr(fp);
            lr->loadInfo();

            const TImageInfo *info = lr->getImageInfo();
            if (!info || info->m_lx != imageSize.lx ||
                info->m_ly != imageSize.ly)
              TSystem::removeFileOrLevel(fp);  // nothrow
          }
        } catch (...) {
          // Same if the level could not be read/opened
          TSystem::removeFileOrLevel(fp);  // nothrow
        }

        // NOTE: The level removal procedure could still fail.
        // In this case, no signaling takes place. The level readers will throw
        // when the time to write on the file comes, leading to a render
        // failure.
      }
    }
  };

  TOutputProperties *oprop = m_scene->getProperties()->getOutputProperties();
  double frameRate         = (double)oprop->getFrameRate();

  /*-- stretch of the Frame rate --*/
  double stretchFactor = oprop->getRenderSettings().m_timeStretchTo /
                         oprop->getRenderSettings().m_timeStretchFrom;
  frameRate *= stretchFactor;

  // Get the shrink
  int shrinkX = m_renderSettings.m_shrinkX,
      shrinkY = m_renderSettings.m_shrinkY;

  // Build the render area
  TPointD cameraPos(-0.5 * m_frameSize.lx, -0.5 * m_frameSize.ly);
  TDimensionD cameraRes(TRenderScale::length(m_frameSize.lx, shrinkX),
                        TRenderScale::length(m_frameSize.ly, shrinkY));
  TDimension cameraResI(cameraRes.lx, cameraRes.ly);

  TRectD renderArea(cameraPos.x, cameraPos.y, cameraPos.x + cameraRes.lx,
                    cameraPos.y + cameraRes.ly);
  setRenderArea(renderArea);

  if (!m_fp.isEmpty() && m_writeFiles) {
    try  // Construction of a LevelUpdater may throw (well, almost ANY operation
         // on a LevelUpdater
    {    // could throw). But due to backward compatibility this function is
         // assumed to be non-throwing.
      if (!m_renderSettings.m_stereoscopic) {
        locals::eraseUncompatibleExistingLevel(m_fp, cameraResI);

        m_levelUpdaterA.reset(new LevelUpdater(
            m_fp, oprop->getFileFormatProperties(m_fp.getType()),
            oprop->formatTemplateFId()));
        m_levelUpdaterA->getLevelWriter()->setFrameRate(frameRate);
        m_fp = m_levelUpdaterA->getLevelWriter()->getFilePath();
      } else {
        TFilePath leftFp  = m_fp.withName(m_fp.getName() + "_l");
        TFilePath rightFp = m_fp.withName(m_fp.getName() + "_r");

        locals::eraseUncompatibleExistingLevel(leftFp, cameraResI);
        locals::eraseUncompatibleExistingLevel(rightFp, cameraResI);

        m_levelUpdaterA.reset(new LevelUpdater(
            leftFp, oprop->getFileFormatProperties(leftFp.getType()),
            oprop->formatTemplateFId()));
        m_levelUpdaterA->getLevelWriter()->setFrameRate(frameRate);
        leftFp = m_levelUpdaterA->getLevelWriter()->getFilePath();

        m_levelUpdaterB.reset(new LevelUpdater(
            rightFp, oprop->getFileFormatProperties(rightFp.getType()),
            oprop->formatTemplateFId()));
        m_levelUpdaterB->getLevelWriter()->setFrameRate(frameRate);
        rightFp = m_levelUpdaterB->getLevelWriter()->getFilePath();
      }
    } catch (...) {
      // If we get here, it's because one of the LevelUpdaters could not be
      // created. So, let's say
      // that if one could not be created, then ALL OF THEM couldn't (ie saving
      // is not possible at all).
      m_levelUpdaterA.reset();
      m_levelUpdaterB.reset();
    }
    if (m_levelUpdaterA.get() &&
        m_levelUpdaterA->getLevelWriter()->isStreamed()) {
      m_seqRequired     = true;
      m_waitAfterFinish = false;
    }
  }
}

//---------------------------------------------------------

void MovieRenderer::Imp::addSoundtrack(int r0, int r1, double fps,
                                       int boardDuration) {
  TCG_ASSERT(r0 <= r1, return);

  TXsheet::SoundProperties *prop =
      new TXsheet::SoundProperties();  // Ownership will be surrendered ...
  prop->m_frameRate = fps;
  prop->m_forDevice = false;  // for the movie (known issue 93)

  TSoundTrack *snd = m_scene->getXsheet()->makeSound(prop);  // ... here
  if (!snd) {
    // No soundtrack
    m_whiteSample = (r1 - r0 + 1) * 918;  // 918?? wtf... I don't think it has
    return;  // any arcane meaning - but i'm not touching it.
  }  // My impression would be that... no sound implies
     // no access to m_whiteSample, no?

  double samplePerFrame = snd->getSampleRate() / fps;

  // Extract the useful part of scene soundtrack, that of the last frame too
  // (known issue 238). The end is a sample that belongs to it.
  const TINT32 first = (TINT32)(r0 * samplePerFrame);
  const TINT32 count = std::max((TINT32)1,
                                (TINT32)((r1 - r0 + 1) * samplePerFrame));
  TSoundTrackP snd1  = snd->extract(first, first + count - 1);
  assert(!m_st);
  if (!m_st) {
    // First, add white sound before the 'from' instant
    m_st          = TSoundTrack::create(snd1->getFormat(), m_whiteSample);
    m_whiteSample = 0;  // Why?  Probably being pedantic here... I guess
  }

  // Then, add the rest
  TINT32 fromSample = m_st->getSampleCount();
  TINT32 numSample  = std::max(count, snd1->getSampleCount());

  m_st = TSop::insertBlank(m_st, fromSample, numSample + m_whiteSample);
  m_st->copy(snd1, TINT32(fromSample + m_whiteSample));

  // insert blank sound for clapperboard
  if (boardDuration > 0)
    m_st = TSop::insertBlank(m_st, 0, TINT32(boardDuration * samplePerFrame));

  m_whiteSample = 0;
}

//---------------------------------------------------------

void MovieRenderer::Imp::onRenderRasterCompleted(const RenderData &renderData) {
  if (m_preview)
    doPreviewRasterCompleted(renderData);
  else
    doRenderRasterCompleted(renderData);
}

//---------------------------------------------------------

void MovieRenderer::Imp::postProcessImage(const TRasterImageP &img,
                                          bool has64bitOutputSupport,
                                          bool writeInLinearColorSpace,
                                          bool isFirstTime, double writingGamma,
                                          double renderingGamma,
                                          const TRasterP &mark, int frame) {
  img->setDpi(m_xDpi, m_yDpi);

  if (img->getRaster()->getPixelSize() == 8 && !has64bitOutputSupport) {
    TRaster32P aux(img->getRaster()->getLx(), img->getRaster()->getLy());
    TRop::convert(aux, img->getRaster());
    img->setRaster(aux);
  }

  // raster will be converted to linear before saving in exr format
  if (isFirstTime) {
    if (img->getRaster()->isLinear()) {
      if (!writeInLinearColorSpace)
        TRop::tosRGB(img->getRaster(), renderingGamma);
      // write in linear color space, but with different gamma
      else if (!areAlmostEqual(renderingGamma, writingGamma)) {
        double gammaAdjust = writingGamma / renderingGamma;
        // temporarily release the linear flag in order to use toLinearRGB
        img->getRaster()->setLinear(false);
        TRop::toLinearRGB(img->getRaster(), gammaAdjust);
      }
    } else if (!img->getRaster()->isLinear() && writeInLinearColorSpace) {
      TRop::toLinearRGB(img->getRaster(), writingGamma);
    }
  }

  if (mark) addMark(mark, img);

  if (Preferences::instance()->isSceneNumberingEnabled() &&
      !TRasterImageUtils::addGlobalNumbering(img, m_scene->getSceneName(),
                                             frame))
    m_withoutText.report(WithoutText::FrameNumbers);
}

//---------------------------------------------------------------------

std::pair<bool, int> MovieRenderer::Imp::saveFrame(
    double frame, const std::pair<TRasterP, TRasterP> &rasters,
    bool applyGamma) {
  bool success = false;

  // Build the frame number to write to
  double stretchFac = double(m_renderSettings.m_timeStretchTo) /
                      m_renderSettings.m_timeStretchFrom;

  int fr = (stretchFac != 1) ? tround(frame * stretchFac) : int(frame);

  int boardDuration = 0;
  if (m_movieType) {
    BoardSettings *bs =
        m_scene->getProperties()->getOutputProperties()->getBoardSettings();
    boardDuration = ::boardDuration(bs);
  }

  TFrameId fid(fr + 1 + boardDuration);

  if (m_levelUpdaterA.get() || !m_writeFiles) {
    assert(!m_levelUpdaterA.get() || m_levelUpdaterB.get() || !rasters.second);

    // Analyze writer
    bool has64bitOutputSupport   = false;
    bool writeInLinearColorSpace = false;
    double writingGamma          = 2.2;
    if (!m_writeFiles) {
      // no writer: what the one of the output path's format says (the
      // frame writers that take no 64-bit images are these)
      static const std::set<std::string> no64bit = {"apng", "webm", "gif",
                                                    "mov",  "mp4",  "3gp"};
      const std::string &type = toLower(m_fp.getType());
      has64bitOutputSupport   = !no64bit.count(type);
      Tiio::Writer *writer    = Tiio::makeWriter(type);
      writeInLinearColorSpace = writer && writer->writeInLinearColorSpace();
      delete writer;
      if (writeInLinearColorSpace) {
        TPropertyGroup *props = m_scene->getProperties()
                                    ->getOutputProperties()
                                    ->getFileFormatProperties(type);
        TDoubleProperty *gammaProp =
            props ? (TDoubleProperty *)props->getProperty("Color Space Gamma")
                  : nullptr;
        if (gammaProp) writingGamma = gammaProp->getValue();
      }
    } else {
      if (TImageWriterP writerA =
              m_levelUpdaterA->getLevelWriter()->getFrameWriter(fid)) {
        has64bitOutputSupport = writerA->is64bitOutputSupported();

        const std::string &type = toLower(m_fp.getType());
        Tiio::Writer *writer    = Tiio::makeWriter(type);
        writeInLinearColorSpace = writer && writer->writeInLinearColorSpace();
        delete writer;  // it was only made to ask that
        if (writeInLinearColorSpace) {
          TDoubleProperty *gammaProp =
              (TDoubleProperty *)(m_levelUpdaterA->getLevelWriter()
                                      ->getProperties()
                                      ->getProperty("Color Space Gamma"));
          if (gammaProp) writingGamma = gammaProp->getValue();
        }
      }

      // NOTE: If the writer could not be retrieved, the updater will throw.
      // Failure will be caught then.
    }

    // Prepare the images to be flushed
    TRasterP rasterA = rasters.first, rasterB = rasters.second;
    assert(rasterA);

    /*--- When caching the same raster, gamma only the first one and use the
result in subsequent frames
---*/
    if (m_renderSettings.m_gamma != 1.0 && applyGamma) {
      TRop::gammaCorrect(rasterA, m_renderSettings.m_gamma);
      if (rasterB) TRop::gammaCorrect(rasterB, m_renderSettings.m_gamma);
    }

    // Flush images
    try {
      TRasterImageP imgA(rasterA);
      postProcessImage(imgA, has64bitOutputSupport, writeInLinearColorSpace,
                       applyGamma, writingGamma,
                       m_renderSettings.m_colorSpaceGamma,
                       m_renderSettings.m_mark, fid.getNumber());

      if (m_writeFiles) m_levelUpdaterA->update(fid, imgA);

      TRasterImageP imgB;
      if (rasterB) {
        imgB = TRasterImageP(rasterB);
        postProcessImage(imgB, has64bitOutputSupport, writeInLinearColorSpace,
                         applyGamma, writingGamma,
                         m_renderSettings.m_colorSpaceGamma,
                         m_renderSettings.m_mark, fid.getNumber());

        if (m_writeFiles) m_levelUpdaterB->update(fid, imgB);
      }

      for (MovieRenderer::Listener *listener : m_listeners)
        listener->onFrameRasters(fr, imgA->getRaster(),
                                 imgB ? imgB->getRaster() : TRasterP());

      // Should no more throw from here on

      if (m_cacheResults) {
        if (imgA->getRaster()->getPixelSize() == 8 ||
            imgA->getRaster()->getPixelSize() == 16) {
          // Convert 64-bit / float images to 32 - cached images are supposed to
          // be 32-bit
          TRaster32P aux(imgA->getRaster()->getLx(),
                         imgA->getRaster()->getLy());

          TRop::convert(aux, imgA->getRaster());
          imgA->setRaster(aux);
        }

        TImageCache::instance()->add(
            m_renderCacheId + std::to_string(fid.getNumber()), imgA);
      }

      success = true;
    } catch (...) {
      // Nothing. The images could not be saved for whatever reason.
      // Failure is reported.
    }
  }

  return std::make_pair(success, fr);
}

//---------------------------------------------------------------------

void MovieRenderer::Imp::doRenderRasterCompleted(const RenderData &renderData) {
  assert(!(m_cacheResults &&
           m_levelUpdaterB.get()));  // Cannot cache results on stereoscopy

  TThread::MutexLocker locker(&m_mutex);

  bool allowMT    = Preferences::instance()->getFfmpegMultiThread();
  bool requireSeq = allowMT ? m_seqRequired : m_movieType;

  // Build soundtrack at the first time a frame is completed - and the filetype
  // is that of a movie.
  if (m_firstCompletedRaster && m_writeFiles) {
    if (m_movieType && !m_st) {
      const bool soundFirst = m_levelUpdaterA.get() &&
                              m_levelUpdaterA->getLevelWriter()->isStreamed();
      int boardDuration     = soundFirst ? getBoardDuration() : addBoard();

      int from, to;
      getRange(m_scene, false, from, to);

      TLevelP oldLevel(m_levelUpdaterA->getInputLevel());
      if (oldLevel) {
        from = std::min(from, oldLevel->begin()->first.getNumber() - 1);
        to   = std::max(to, (--oldLevel->end())->first.getNumber() - 1);
      }

      addSoundtrack(
          from, to,
          m_scene->getProperties()->getOutputProperties()->getFrameRate(),
          boardDuration);

      if (m_st) {
        m_levelUpdaterA->getLevelWriter()->saveSoundTrack(m_st.getPointer());
        if (m_levelUpdaterB.get())
          m_levelUpdaterB->getLevelWriter()->saveSoundTrack(m_st.getPointer());
      }
      if (soundFirst) addBoard();
    } else {  // !m_movieType
      saveBoardFrame();
    }
  }

  // Output frames must be *cloned*, since the supplied rasters will be
  // overwritten by m_renderer
  TRasterP toBeSavedRasA = renderData.m_rasA->clone();
  TRasterP toBeSavedRasB =
      renderData.m_rasB ? renderData.m_rasB->clone() : TRasterP();

  m_toBeSaved[renderData.m_frames[0]] =
      std::make_pair(toBeSavedRasA, toBeSavedRasB);

  m_toBeAppliedGamma[renderData.m_frames[0]] = true;

  // Prepare the cluster's frames to be saved (possibly in the future)
  std::vector<double>::const_iterator jt;
  for (jt = renderData.m_frames.begin(), ++jt; jt != renderData.m_frames.end();
       ++jt) {
    m_toBeSaved[*jt]        = std::make_pair(toBeSavedRasA, toBeSavedRasB);
    m_toBeAppliedGamma[*jt] = false;
  }

  // Attempt flushing as many frames as possible to the level updater(s)
  while (!m_toBeSaved.empty()) {
    std::map<double, std::pair<TRasterP, TRasterP>>::iterator ft =
        m_toBeSaved.begin();

    // In the *movie type* case, frames must be saved sequentially.
    // If the frame is not the next one in the sequence, wait until *that* frame
    // is available.
    if (requireSeq &&
        (ft->first != m_framesToBeRendered[m_nextFrameIdxToSave].first))
      break;

    // This thread will be the one processing ft - remove it from the map to
    // prevent another
    // thread from interfering
    double frame                          = ft->first;
    std::pair<TRasterP, TRasterP> rasters = ft->second;

    ++m_nextFrameIdxToSave;
    m_toBeSaved.erase(ft);

    // Read under the mutex: other threads add to the map meanwhile (it was
    // read inside saveFrame, after the unlock below; known issue 36)
    const bool applyGamma = m_toBeAppliedGamma[frame];

    // Save current frame
    std::pair<bool, int> savedFrame;
    {
      // Time the saving procedure
      struct SaveTimer {
        int &m_count;
        SaveTimer(int &count) : m_count(count) {
          if (m_count++ == 0) TStopWatch::global(0).start();
        }
        ~SaveTimer() {
          if (--m_count == 0) TStopWatch::global(0).stop();
        }
      } saveTimer(m_savingThreadsCount);

      // Unlock the mutex only in case this is NOT a movie type. Single images
      // can be saved concurrently.
      struct MutexUnlocker {
        TThread::MutexLocker *m_locker;
        ~MutexUnlocker() {
          if (m_locker) m_locker->relock();
        }
      } unlocker = {requireSeq ? (TThread::MutexLocker *)0
                               : (locker.unlock(), &locker)};

      savedFrame = saveFrame(frame, rasters, applyGamma);
    }

    // Report status and deal with responses
    bool okToContinue = true;

    std::set<MovieRenderer::Listener *>::iterator lt = m_listeners.begin();

    if (savedFrame.first) {
      for (; lt != m_listeners.end(); ++lt)
        okToContinue &= (*lt)->onFrameCompleted(savedFrame.second);
    } else {
      for (; lt != m_listeners.end(); ++lt) {
        TException e;
        okToContinue &= (*lt)->onFrameFailed(savedFrame.second, e);
      }
    }

    if (!okToContinue) {
      // Some listener invoked termination of the render procedure. It seems
      // it's their right
      // to do so. I wonder what happens if two listeners would disagree on the
      // matter...
      // BTW stop the rendering, alright.

      {
        int from, to;
        getRange(m_scene, false, from,
                 to);  // It's ok since cancels can only happen from Toonz...

        for (int i = from; i < to; i++)
          TImageCache::instance()->remove(m_renderCacheId +
                                          std::to_string(i + 1));
      }

      m_renderer.stopRendering();

      m_levelUpdaterA
          .reset();  // No more saving. Further attempts to save images
      m_levelUpdaterB.reset();  // will be rejected and treated as failures.
    }
  }

  // A movie that was written frame by frame is closed here: its end takes a
  // while, and onRenderFinished() is on the main thread.
  if (m_levelUpdaterA.get() &&
      m_nextFrameIdxToSave == (int)m_framesToBeRendered.size() &&
      m_levelUpdaterA->getLevelWriter()->isStreamed()) {
    m_isClosed = true;
    m_levelUpdaterA.reset();
    m_levelUpdaterB.reset();
  }

  m_firstCompletedRaster = false;
}

//---------------------------------------------------------

void MovieRenderer::Imp::doPreviewRasterCompleted(
    const RenderData &renderData) {
  // Most probably unused now. I'm not reviewing this.

  assert(!m_levelUpdaterA.get());

  TThread::MutexLocker sl(&m_mutex);

  std::string name = getPreviewName(m_renderSessionId);

  TRasterP ras = renderData.m_rasA->clone();
  if (renderData.m_rasB) {
    assert(m_renderSettings.m_stereoscopic);
    TRop::makeStereoRaster(ras, renderData.m_rasB);
  }

  TRasterImageP img(ras);
  img->setDpi(m_xDpi, m_yDpi);

  try {
    if (renderData.m_info.m_mark != TRasterP())
      addMark(renderData.m_info.m_mark, img);

    if (img->getRaster()->getPixelSize() == 8) {
      TRaster32P aux(img->getRaster()->getLx(), img->getRaster()->getLy());
      TRop::convert(aux, img->getRaster());
      img->setRaster(aux);
    }

    std::string frameName =
        name + numberAsQString(renderData.m_frames[0] + 1);

    TImageCache::instance()->add(frameName, img);

    // controlla se ci sono frame(uguali ad altri) da mettere in cache

    std::vector<double>::const_iterator jt;
    for (jt = renderData.m_frames.begin(), ++jt;
         jt != renderData.m_frames.end(); ++jt) {
      frameName = name + numberAsQString(*jt + 1);
      TImageCache::instance()->add(frameName, img);
    }
  } catch (...) {
  }

  std::set<MovieRenderer::Listener *>::iterator listenerIt =
      m_listeners.begin();

  bool okToContinue = true;

  for (; listenerIt != m_listeners.end(); ++listenerIt)
    okToContinue &= (*listenerIt)->onFrameCompleted(renderData.m_frames[0]);

  if (!okToContinue) {
    // Svuoto la cache nel caso in cui si esce dal render prima della fine
    int from, to;
    getRange(m_scene, true, from, to);
    for (int i = from; i < to; i++) {
      std::string frameName = name + std::to_string(i + 1);
      TImageCache::instance()->remove(frameName);
    }

    m_renderer.stopRendering();
  }

  m_firstCompletedRaster = false;
}

//---------------------------------------------------------

void MovieRenderer::Imp::onRenderFailure(const RenderData &renderData,
                                         TException &e) {
  TThread::MutexLocker sl(&m_mutex);  // Lock as soon as possible.
                                      // No sense making it later in this case!
  m_failure = true;

  bool allowMT    = Preferences::instance()->getFfmpegMultiThread();
  bool requireSeq = allowMT ? m_seqRequired : m_movieType;

  // If the saver object has already been destroyed - or it was never
  // created to begin with, nothing to be done
  if (!m_levelUpdaterA.get() && m_writeFiles)
    return;  // The preview case would fall here

  // Flush out as much as we can of the frames that were already rendered
  m_toBeSaved[0.0] =
      std::make_pair(TRasterP(), TRasterP());  // ?? Why is this ??

  std::map<double, std::pair<TRasterP, TRasterP>>::iterator it =
      m_toBeSaved.begin();
  while (it != m_toBeSaved.end()) {
    if (requireSeq &&
        (it->first != m_framesToBeRendered[m_nextFrameIdxToSave].first))
      break;

    // o_o!
    // I would have expected that at least those frames that were computed could
    // attempt saving! Why is this not addressed? They're even marked as
    // 'failed'!

    double stretchFac = (double)renderData.m_info.m_timeStretchTo /
                        renderData.m_info.m_timeStretchFrom;

    int fr;
    if (stretchFac != 1)
      fr = tround(it->first * stretchFac);
    else
      fr = (int)it->first;

    // No saving? Really?

    std::set<MovieRenderer::Listener *>::iterator lt = m_listeners.begin();
    bool okToContinue                                = true;

    for (; lt != m_listeners.end(); ++lt)
      okToContinue &= (*lt)->onFrameFailed((int)it->first, e);

    if (!okToContinue) m_renderer.stopRendering();

    ++m_nextFrameIdxToSave;
    m_toBeSaved.erase(it++);
  }
}

//---------------------------------------------------------

void MovieRenderer::Imp::onRenderFinished(bool isCanceled) {
  TFilePath levelName(
      m_levelUpdaterA.get() || m_isClosed
          ? m_fp
          : TFilePath(::to_wstring(getPreviewName(m_renderSessionId))));

  if (m_waitAfterFinish) {
    // Wait half a second to add some stability before finalizing; what is
    // posted to the main thread meanwhile is run (with Qt, every event, as
    // the QEventLoop did until step 17c). A sleeper wakes the wait.
    TMainThreadDispatcher *dispatcher = TThread::mainThreadDispatcher();
    auto elapsed = std::make_shared<std::atomic<bool>>(false);
    std::thread([elapsed, dispatcher] {
      std::this_thread::sleep_for(std::chrono::milliseconds(500));
      *elapsed = true;
      dispatcher->post([] {});
    }).detach();
    dispatcher->waitUntil([elapsed] { return elapsed->load(); });
  }

  // Close updaters. After this, the output levels should be finalized on disk.
  m_levelUpdaterA.reset();
  m_levelUpdaterB.reset();

  // Inform listeners of the render's end. A render in which a frame failed
  // to compute told them nothing here, so whoever waited for the end (like
  // tcomposer) waited for ever (known issue 54).
  std::set<MovieRenderer::Listener *>::iterator it;
  for (it = m_listeners.begin(); it != m_listeners.end(); ++it) {
    if (m_failure)
      (*it)->onSequenceFailed(levelName);
    else
      (*it)->onSequenceCompleted(levelName);
  }

  release();  // The movieRenderer is released by the render process. It could
              // eventually be deleted.
}

//---------------------------------------------------------

int MovieRenderer::Imp::getBoardDuration() const {
  BoardSettings *boardSettings =
      m_scene->getProperties()->getOutputProperties()->getBoardSettings();
  if (!boardSettings->isActive() || !TTextService::service()) return 0;
  return boardSettings->getDuration();
}

//---------------------------------------------------------

int MovieRenderer::Imp::addBoard() {
  BoardSettings *boardSettings =
      m_scene->getProperties()->getOutputProperties()->getBoardSettings();
  if (!boardSettings->isActive()) return 0;
  int duration = boardSettings->getDuration();
  if (duration == 0) return 0;
  if (!TTextService::service()) {
    m_withoutText.report(WithoutText::Board);
    return 0;
  }
  // Get the image size
  int shrinkX = m_renderSettings.m_shrinkX,
      shrinkY = m_renderSettings.m_shrinkY;
  TDimensionD cameraRes(TRenderScale::length(m_frameSize.lx, shrinkX),
                        TRenderScale::length(m_frameSize.ly, shrinkY));
  TDimension cameraResI(cameraRes.lx, cameraRes.ly);

  TRaster32P boardRas =
      boardSettings->getBoardRaster(cameraResI, shrinkX, m_scene);

  if (m_levelUpdaterA.get()) {
    // Flush images
    try {
      TRasterImageP img(boardRas);
      for (int f = 0; f < duration; f++) {
        m_levelUpdaterA->update(TFrameId(f + 1), img);
        if (m_levelUpdaterB.get())
          m_levelUpdaterB->update(TFrameId(f + 1), img);
      }
    } catch (...) {
      // Nothing. The images could not be saved for whatever reason.
      // Failure is reported.
    }
  }
  return duration;
}

//---------------------------------------------------------
// save clapperboard frame (for non-movie formats)

void MovieRenderer::Imp::saveBoardFrame() {
  BoardSettings *boardSettings =
      m_scene->getProperties()->getOutputProperties()->getBoardSettings();
  if (!boardSettings->isActive()) return;
  int duration = boardSettings->getDuration();
  if (duration == 0) return;
  if (!TTextService::service()) {
    m_withoutText.report(WithoutText::Board);
    return;
  }

  // Get the image size
  int shrinkX = m_renderSettings.m_shrinkX,
      shrinkY = m_renderSettings.m_shrinkY;
  TDimensionD cameraRes(TRenderScale::length(m_frameSize.lx, shrinkX),
                        TRenderScale::length(m_frameSize.ly, shrinkY));
  TDimension cameraResI(cameraRes.lx, cameraRes.ly);

  TRaster32P boardRas =
      boardSettings->getBoardRaster(cameraResI, shrinkX, m_scene);

  if (m_levelUpdaterA.get()) {
    // Flush images
    try {
      TRasterImageP img(boardRas);

      TFilePath rendPath = m_levelUpdaterA->getLevelWriter()->getFilePath();
      std::wstring baseName  = ::to_wstring(rendPath.getName());
      std::wstring levelName = ::to_wstring(rendPath.getLevelName());
      // QString::lastIndexOf('.'): -1 when there is none
      const std::wstring::size_type dot = levelName.rfind(L'.');
      std::wstring suffix                = boardSettings->fileNameSuffix();
      // if the suffix starts with "." or "_", then replace the sepchar
      if (suffix.empty() || (suffix[0] != L'.' && suffix[0] != L'_'))
        suffix.insert(0, 1, rendPath.getSepCharW());
      // levelName.right(size - dotPos): from the dot, all of it without one
      std::wstring fileName =
          baseName + suffix +
          (dot == std::wstring::npos ? levelName : levelName.substr(dot));
      TFilePath boardPath = rendPath.getParentDir() + TFilePath(fileName);

      TImageWriterP imgWriter =
          m_levelUpdaterA->getLevelWriter()->getFrameWriter(0);
      imgWriter->setFilePath(boardPath);
      imgWriter->save(img);

      // do nothing for stereoscopic render
      // if (m_levelUpdaterB.get()) {}
    } catch (...) {
      // Nothing. The images could not be saved for whatever reason.
      // Failure is reported.
    }
  }
  return;
}

//======================================================================================

//======================
//    MovieRenderer
//----------------------

MovieRenderer::MovieRenderer(ToonzScene *scene, const TFilePath &moviePath,
                             int threadCount, bool cacheResults)
    : m_imp(new Imp(scene, moviePath, threadCount, cacheResults)) {
  m_imp->addRef();  // See MovieRenderer::start(). Can't just delete it in the
                    // dtor.
}

//---------------------------------------------------------

MovieRenderer::~MovieRenderer() {
  // The end of the render may hold the last reference and be on a render
  // thread: the copy waits for it (see TRenderer::~TRenderer())
  TRenderer renderer(m_imp->m_renderer);
  m_imp->release();
}

//---------------------------------------------------------

void MovieRenderer::setRenderSettings(const TRenderSettings &renderSettings) {
  m_imp->m_renderSettings = renderSettings;
}

//---------------------------------------------------------

void MovieRenderer::setDpi(double xDpi, double yDpi) {
  m_imp->m_xDpi = xDpi;
  m_imp->m_yDpi = yDpi;
}

//---------------------------------------------------------

void MovieRenderer::addListener(Listener *listener) {
  m_imp->m_listeners.insert(listener);
}

//---------------------------------------------------------

void MovieRenderer::addFrame(double frame, const TFxPair &fxPair) {
  m_imp->m_framesToBeRendered.push_back(std::make_pair(frame, fxPair));
}

//---------------------------------------------------------

void MovieRenderer::setWriteFiles(bool on) { m_imp->m_writeFiles = on; }

//---------------------------------------------------------

void MovieRenderer::enablePrecomputing(bool on) {
  m_imp->m_renderer.enablePrecomputing(on);
}

//---------------------------------------------------------

bool MovieRenderer::isPrecomputingEnabled() const {
  return m_imp->m_renderer.isPrecomputingEnabled();
}

//---------------------------------------------------------

void MovieRenderer::start() {
  m_imp->prepareForStart();

  // Add a reference to MovieRenderer's Imp. The reference is 'owned' by
  // TRenderer's render process - when it
  // ends (that is, when notifies onRenderFinished), the reference is released.
  // As to TRenderer's specifics,
  // this is ensured to happen only after all the other port notifications for
  // each frame have been invoked.
  m_imp->addRef();

  // Prepare the TRenderer::RenderDatas to render
  RenderDataVector *datasToBeRendered = new RenderDataVector;
  size_t i, size = m_imp->m_framesToBeRendered.size();
  for (i = 0; i < size; ++i)
    datasToBeRendered->push_back(TRenderer::RenderData(
        m_imp->m_framesToBeRendered[i].first, m_imp->m_renderSettings,
        m_imp->m_framesToBeRendered[i].second));

  m_imp->m_renderer.startRendering(datasToBeRendered);
}

//---------------------------------------------------------

void MovieRenderer::onCanceled() { m_imp->m_renderer.stopRendering(true); }

//---------------------------------------------------------

TRenderer *MovieRenderer::getTRenderer() {
  // Again, this is somewhat BAD. The pointed-to object dies together with the
  // MovieRenderer instance.
  // Since a TRenderer is already smart-pointer-like, we could just return a
  // copy - however, it really
  // shouldn't be that way. Maybe one day we'll revert that and actually use a
  // smart pointer class.

  // For now, no use of this function seems to access the returned pointer
  // beyond the lifespan of the
  // associated MovieRenderer instance - so I'm not gonna touch the class
  // interface.
  return &m_imp->m_renderer;
}
