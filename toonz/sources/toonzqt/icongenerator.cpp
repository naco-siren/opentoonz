

// TnzCore includes
#include "tthread_qt.h"
#include "tfilepath.h"
#include "tfiletype.h"
#include "tstream.h"
#include "tsystem.h"
#include "timagecache.h"
#include "tpixelutils.h"
#include "tropcm.h"
#include "timageinfo.h"
#include "timage_io.h"
#include "tlevel_io.h"
#include "tofflinegl.h"
#include "tvectorrasterizer.h"
#include "tgl.h"
#include "tvectorrenderdata.h"
#include "tstroke.h"
#include "tthreadmessage.h"
#include "tpalette.h"
#include "trasterimage.h"
#include "tvectorimage.h"
#include "ttoonzimage.h"
#include "tmeshimage.h"

// TnzExt includes
#include "ext/meshutils.h"

// TnzLib includes
#include "toonz/toonzscene.h"
#include "toonz/framesnapshot.h"
#include "toonz/sceneproperties.h"
#include "toonz/tcamera.h"
#include "toonz/txsheet.h"
#include "toonz/tscenehandle.h"
#include "toonz/txshlevel.h"
#include "toonz/txshleveltypes.h"
#include "toonz/txshsimplelevel.h"
#include "toonz/txshchildlevel.h"
#include "toonz/tstageobjectspline.h"
#include "toonz/preferences.h"
#include "toonz/sceneresources.h"
#include "toonz/stage2.h"
#include "trop.h"

// TnzQt includes
#include "toonzqt/gutil.h"

#include "toonzqt/icongenerator.h"

#include <QCoreApplication>
#include <QTimer>
#include <algorithm>
#include <deque>
#include <map>
#include <vector>

//=============================================================================

//===================================
//
//    Local namespace
//
//-----------------------------------

namespace {
const TDimension IconSize(80, 60);
TDimension FilmstripIconSize(0, 0);

// Access name-based storage
std::set<std::string> iconsMap;
typedef std::set<std::string>::iterator IconIterator;
std::map<std::string, std::deque<std::string>> responsiveIconKeys;
const int kMaxResponsiveIconSizes = 3;

//-----------------------------------------------------------------------------

// Returns true if the image request was already submitted.
bool getIcon(const std::string &iconName, QPixmap &pix,
             TXshSimpleLevel *simpleLevel = 0,
             TDimension standardSize      = TDimension(0, 0)) {
  IconIterator it;
  it = iconsMap.find(iconName);

  if (it != iconsMap.end()) {
    TImageP im         = TImageCache::instance()->get(iconName, false);
    TToonzImage *timgp = dynamic_cast<TToonzImage *>(im.getPointer());

    if (simpleLevel && timgp) {
      IconGenerator::Settings settings =
          IconGenerator::instance()->getSettings();

      TRaster32P icon(timgp->getSize());
      icon->clear();
      icon->fill((settings.m_blackBgCheck) ? TPixel::Black : TPixel::White);
      if (settings.m_transparencyCheck || settings.m_inkIndex != -1 ||
          settings.m_paintIndex != -1) {
        TRop::CmappedQuickputSettings s;
        s.m_globalColorScale  = TPixel32::Black;
        s.m_inksOnly          = false;
        s.m_transparencyCheck = settings.m_transparencyCheck;
        s.m_blackBgCheck      = settings.m_blackBgCheck;
        s.m_inkIndex          = settings.m_inkIndex;
        s.m_paintIndex        = settings.m_paintIndex;
        Preferences::instance()->getTranspCheckData(
            s.m_transpCheckBg, s.m_transpCheckInk, s.m_transpCheckPaint);
        s.m_inkCheckEnabled   = settings.m_inkCheckEnabled;
        s.m_ink1CheckEnabled  = settings.m_ink1CheckEnabled;
        s.m_paintCheckEnabled = settings.m_paintCheckEnabled;
        s.m_inkCheckColor     = Preferences::instance()->getInkCheckColor();
        s.m_ink1CheckColor    = Preferences::instance()->getInk1CheckColor();
        s.m_paintCheckColor   = Preferences::instance()->getPaintCheckColor();

        TRop::quickPut(icon, timgp->getRaster(), simpleLevel->getPalette(),
                       TAffine(), s);
      } else
        TRop::quickPut(icon, timgp->getRaster(), simpleLevel->getPalette(),
                       TAffine());
      pix = rasterToQPixmap(icon, false);
      return true;
    }
    TRasterImageP img = static_cast<TRasterImageP>(im);

    if (!img) {
      pix = QPixmap();
      return true;
    }
    assert(!(TRasterGR8P)img->getRaster());
    const TRaster32P &ras = img->getRaster();
    bool isHighDpi        = false;
    // If the icon raster obtained in higher resolution than the standard
    // icon size, it may be icon displayed in high dpi monitors.
    // In such case set the device pixel ratio to the pixmap.
    // Note that the humbnails of regular levels are standardsize even if
    // they are displayed in high dpi monitors for now.
    if (standardSize != TDimension(0, 0) &&
        ras->getSize().lx > standardSize.lx &&
        ras->getSize().ly > standardSize.ly)
      isHighDpi = true;
    pix = rasterToQPixmap(ras, false, isHighDpi);
    return true;
  }

  return false;
}

//-----------------------------------------------------------------------------

void setIcon(const std::string &iconName, const TRaster32P &icon) {
  if (iconsMap.find(iconName) != iconsMap.end())
    TImageCache::instance()->add(iconName, TRasterImageP(icon), true);
}

//-----------------------------------------------------------------------------
/*! Cache icon data in TToonzImage format if ToonzImageIconRenderer generates
 * them
 */
void setIcon_TnzImg(const std::string &iconName, const TRasterCM32P &icon) {
  if (iconsMap.find(iconName) != iconsMap.end())
    TImageCache::instance()->add(
        iconName, TToonzImageP(icon, TRect(icon->getSize())), true);
}

//-----------------------------------------------------------------------------

void removeIcon(const std::string &iconName) {
  IconIterator it;
  it = iconsMap.find(iconName);
  if (it != iconsMap.end()) {
    TImageCache::instance()->remove(iconName);
  }
  iconsMap.erase(iconName);
}

//-----------------------------------------------------------------------------

std::string responsiveIconKey(const std::string &baseId, const TDimension &size,
                              int renumberCount) {
  return baseId + "_r_" + std::to_string(size.lx) + "x" +
         std::to_string(size.ly) + "_" + std::to_string(renumberCount);
}

std::string filmstripIconBaseId(TXshSimpleLevel *sl, const TFrameId &fid) {
  const int status = sl->getFrameStatus(fid);
  if (sl->getType() == TZP_XSHLEVEL &&
      status & TXshSimpleLevel::CleanupPreview) {
    sl->setFrameStatus(fid, status & ~TXshSimpleLevel::CleanupPreview);
    std::string id = sl->getIconId(fid);
    sl->setFrameStatus(fid, status);
    return id;
  }
  return sl->getIconId(fid);
}

void removeResponsiveSizedIcons(const std::string &baseId) {
  auto it = responsiveIconKeys.find(baseId);
  if (it == responsiveIconKeys.end()) return;
  for (const std::string &key : it->second) removeIcon(key);
  responsiveIconKeys.erase(it);
}

void retainResponsiveIcon(const std::string &baseId, const std::string &key) {
  std::deque<std::string> &keys = responsiveIconKeys[baseId];
  auto found                    = std::find(keys.begin(), keys.end(), key);
  if (found != keys.end()) keys.erase(found);
  keys.push_back(key);
  while ((int)keys.size() > kMaxResponsiveIconSizes) {
    removeIcon(keys.front());
    keys.pop_front();
  }
}

//-----------------------------------------------------------------------------

bool isUnpremultiplied(const TRaster32P &r) {
  int lx = r->getLx();
  int y  = r->getLy();
  r->lock();
  while (--y >= 0) {
    TPixel32 *pix    = r->pixels(y);
    TPixel32 *endPix = pix + lx;
    while (pix < endPix) {
      if (pix->r > pix->m || pix->g > pix->m || pix->b > pix->m) {
        r->unlock();
        return true;
      }
      ++pix;
    }
  }
  r->unlock();
  return false;
}

//-----------------------------------------------------------------------------

void makeChessBackground(const TRaster32P &ras) {
  ras->lock();

  const TPixel32 gray1(230, 230, 230, 255), gray2(180, 180, 180, 255);

  int lx = ras->getLx(), ly = ras->getLy();
  for (int y = 0; y != ly; ++y) {
    TPixel32 *pix = ras->pixels(y), *lineEnd = pix + lx;

    int yCol = (y & 4);

    for (int x = 0; pix != lineEnd; ++x, ++pix)
      if (pix->m != 255) *pix = overPix((x & 4) == yCol ? gray1 : gray2, *pix);
  }

  ras->unlock();
}

}  // namespace

//=============================================================================

//==========================================
//
//    Image-to-Icon conversion methods
//
//------------------------------------------

namespace {

// palette: the image's one, or a copy; it is left as it is.
TRaster32P convertToIcon(TVectorImageP vimage, const TPaletteP &palette,
                         int frame, const TDimension &iconSize,
                         const IconGenerator::Settings &settings) {
  if (!vimage || !palette) return TRaster32P();

  TPalette *plt = palette->clone();
  plt->setFrame(frame);

  // Image bounding box with a small margin to prevent issues with empty images
  TRectD imageBox;
  {
    TThread::MutexLocker sl(vimage->getMutex());
    imageBox = vimage->getBBox(palette.getPointer()).enlarge(.1);
  }

  TPointD imageCenter = (imageBox.getP00() + imageBox.getP11()) * 0.5;

  // Calculate transformation matrix to fit the image inside the icon
  const int margin = 10;
  double scx       = (iconSize.lx - margin) / imageBox.getLx();
  double scy       = (iconSize.ly - margin) / imageBox.getLy();
  double sc        = std::min(scx, scy);
  //  The center point of the image is at the point middle of the pixmap.
  TPointD iconCenter(iconSize.lx * 0.5, iconSize.ly * 0.5);
  TAffine aff = TScale(sc).place(imageCenter, iconCenter);

  // Initialize VectorRenderData
  TVectorRenderData rd(aff, TRect(iconSize), plt, 0, true);

  rd.m_tcheckEnabled  = settings.m_transparencyCheck;
  rd.m_blackBgEnabled = settings.m_blackBgCheck;
  rd.m_drawRegions    = !settings.m_inksOnly;
  rd.m_isIcon         = true;

  // Sync Check Flags
  rd.m_inkCheckEnabled   = settings.m_inkCheckEnabled;
  rd.m_ink1CheckEnabled  = settings.m_ink1CheckEnabled;
  rd.m_paintCheckEnabled = settings.m_paintCheckEnabled;
  rd.m_paintIndex        = settings.m_paintIndex;

  // Define the target color index for highlighting (Priority: Ink > Paint)
  if (rd.m_inkCheckEnabled || rd.m_ink1CheckEnabled)
    rd.m_colorCheckIndex = settings.m_inkIndex;
  else if (rd.m_paintCheckEnabled)
    rd.m_colorCheckIndex = settings.m_paintIndex;
  else
    rd.m_colorCheckIndex = -1;

  // Set check colors from Preferences
  Preferences *pref    = Preferences::instance();
  rd.m_inkCheckColor   = pref->getInkCheckColor();
  rd.m_ink1CheckColor  = pref->getInk1CheckColor();
  rd.m_paintCheckColor = pref->getPaintCheckColor();

  TRaster32P ras(iconSize);
  // On the CPU when renders are to be done there and every style of the
  // image can be drawn that way; otherwise, as before, with OpenGL.
  bool drawn = false;
  if (TVectorRasterizer::isSelected()) {
    ras->fill(rd.m_blackBgEnabled ? TPixel::Black : TPixel32::White);
    drawn = TVectorRasterizer::draw(ras, vimage.getPointer(), rd);
  }

  if (!drawn) {
    TOfflineGL *glContext =
        IconGenerator::instance()->getOfflineGLContext(iconSize);

    // Draw the vector image to the offline GL context
    glContext->makeCurrent();
    glContext->clear(rd.m_blackBgEnabled ? TPixel::Black : TPixel32::White);
    glContext->draw(vimage, rd);

    // Retrieve the rendered raster
    glContext->getRaster(ras);
    glContext->doneCurrent();
  }

  delete plt;
  return ras;
}

//-------------------------------------------------------------------------

TRaster32P convertToIcon(TToonzImageP timage, int frame,
                         const TDimension &iconSize,
                         const IconGenerator::Settings &settings) {
  if (!timage) return TRaster32P();

  TPalette *plt = timage->getPalette();
  if (!plt) return TRaster32P();

  plt->setFrame(frame);

  TRasterCM32P rasCM32 = timage->getRaster();
  if (!rasCM32.getPointer()) return TRaster32P();

  int lx     = rasCM32->getSize().lx;
  int ly     = rasCM32->getSize().ly;
  int iconLx = iconSize.lx, iconLy = iconSize.ly;
  if (std::max(double(lx) / iconSize.lx, double(ly) / iconSize.ly) ==
      double(ly) / iconSize.ly)
    iconLx = tround((double(lx) * iconSize.ly) / ly);
  else
    iconLy = tround((double(ly) * iconSize.lx) / lx);

  TDimension iconSize2 = TDimension(iconLx, iconLy);

  TRaster32P icon(iconSize2);
  icon->clear();
  icon->fill(settings.m_blackBgCheck ? TPixel::Black : TPixel::White);

  TDimension dim = rasCM32->getSize();
  if (dim != iconSize2) {
    TRasterCM32P auxCM32(icon->getSize());
    auxCM32->clear();
    TRop::makeIcon(auxCM32, rasCM32);
    rasCM32 = auxCM32;
  }

  if (settings.m_transparencyCheck || settings.m_inksOnly ||
      settings.m_inkIndex != -1 || settings.m_paintIndex != -1) {
    TRop::CmappedQuickputSettings s;
    s.m_globalColorScale  = TPixel32::Black;
    s.m_inksOnly          = settings.m_inksOnly;
    s.m_transparencyCheck = settings.m_transparencyCheck;
    s.m_blackBgCheck      = settings.m_blackBgCheck;
    s.m_inkIndex          = settings.m_inkIndex;
    s.m_paintIndex        = settings.m_paintIndex;
    Preferences::instance()->getTranspCheckData(
        s.m_transpCheckBg, s.m_transpCheckInk, s.m_transpCheckPaint);
    s.m_inkCheckEnabled   = settings.m_inkCheckEnabled;
    s.m_ink1CheckEnabled  = settings.m_ink1CheckEnabled;
    s.m_paintCheckEnabled = settings.m_paintCheckEnabled;
    s.m_inkCheckColor     = Preferences::instance()->getInkCheckColor();
    s.m_ink1CheckColor    = Preferences::instance()->getInk1CheckColor();
    s.m_paintCheckColor   = Preferences::instance()->getPaintCheckColor();

    TRop::quickPut(icon, rasCM32, timage->getPalette(), TAffine(), s);
  } else
    TRop::quickPut(icon, rasCM32, timage->getPalette(), TAffine());

  assert(iconSize2.lx <= iconSize.lx && iconSize2.ly <= iconSize.ly);
  TRaster32P outIcon(iconSize);
  outIcon->clear();
  int dx = (outIcon->getLx() - icon->getLx()) / 2;
  int dy = (outIcon->getLy() - icon->getLy()) / 2;
  assert(dx >= 0 && dy >= 0);
  TRect box = outIcon->getBounds().enlarge(-dx, -dy);
  TRop::copy(outIcon->extract(box), icon);

  return outIcon;
}

//-------------------------------------------------------------------------

TRaster32P convertToIcon(TRasterImageP rimage, const TDimension &iconSize) {
  if (!rimage) return TRaster32P();
  TRasterP ras = rimage->getRaster();
  if (!(TRaster32P)ras && !(TRasterGR8P)ras) return TRaster32P();
  if (ras->getSize() == iconSize) return ras;

  TRaster32P icon(iconSize);
  icon->fill(TPixel32(235, 235, 235));

  double sx = (double)icon->getLx() / ras->getLx();
  double sy = (double)icon->getLy() / ras->getLy();
  double sc = sx < sy ? sx : sy;

  TAffine aff = TScale(sc).place(ras->getCenterD(), icon->getCenterD());
  TRop::resample(icon, ras, aff, TRop::Bilinear);
  TRop::addBackground(icon, TPixel32::White);

  return icon;
}

//-------------------------------------------------------------------------

TRaster32P convertToIcon(TMeshImageP mi, int frame, const TDimension &iconSize,
                         const IconGenerator::Settings &settings) {
  if (!mi) return TRaster32P();

  TOfflineGL *glContext =
      IconGenerator::instance()->getOfflineGLContext(iconSize);
  TRectD imageBox = mi->getBBox().enlarge(.1);
  TPointD imageCenter(0.5 * (imageBox.getP00() + imageBox.getP11()));

  const int margin = 10;
  double scx       = (iconSize.lx - margin) / imageBox.getLx();
  double scy       = (iconSize.ly - margin) / imageBox.getLy();
  double sc        = std::min(scx, scy);

  TPointD iconCenter(iconSize.lx * 0.5, iconSize.ly * 0.5);
  TAffine aff = TScale(sc).place(imageCenter, iconCenter);

  glContext->makeCurrent();
  glContext->clear(settings.m_blackBgCheck ? TPixel::Black : TPixel32::White);

  glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT);
  glEnable(GL_BLEND);
  glEnable(GL_LINE_SMOOTH);
  glPushMatrix();
  tglMultMatrix(aff);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glColor4f(0.0f, 1.0f, 0.0f, 0.7f);
  tglDrawEdges(*mi);
  glPopMatrix();
  glPopAttrib();

  TRaster32P ras(iconSize);
  glContext->getRaster(ras);
  glContext->doneCurrent();

  return ras;
}

//-------------------------------------------------------------------------

TRaster32P convertToIcon(TImageP image, int frame, const TDimension &iconSize,
                         const IconGenerator::Settings &settings) {
  TRasterImageP ri(image);
  if (ri) return convertToIcon(ri, iconSize);

  TToonzImageP ti(image);
  if (ti) return convertToIcon(ti, frame, iconSize, settings);

  TVectorImageP vi(image);
  if (vi)
    return convertToIcon(vi, vi->getPalette(), frame, iconSize, settings);

  TMeshImageP mi(image);
  if (mi) return convertToIcon(mi, frame, iconSize, settings);

  return TRaster32P();
}

}  // namespace

//=============================================================================

// A level's frame as the icons' thread may use it: what it needs of the
// level's list of frames is looked up by the main thread, when the icon is
// asked for, since that list changes while the thread works; so does an
// image in memory, the one the tools edit (known issue 116). One that is not
// in memory the thread loads from its file, for itself.
class LevelFrame {
  TXshSimpleLevelP m_sl;
  TFrameId m_fid;
  std::string m_imageId;  // empty: there is no such frame
  int m_index;
  TImageP m_image;

public:
  LevelFrame() : m_index(0) {}
  LevelFrame(const TXshSimpleLevelP &sl, const TFrameId &fid)
      : m_sl(sl), m_fid(fid), m_index(0) {
    if (!sl->isFid(fid)) return;
    m_imageId = sl->getImageId(fid);
    m_index   = sl->guessIndex(fid);
    m_image   = sl->getFrameIconInMemory(fid);
  }

  //! Whether image() is the one the tools edit.
  bool isLive() const { return bool(m_image); }
  //! Makes image() a copy of it instead.
  void detach() {
    if (m_image) m_image = m_image->cloneImage();
  }

  int index() const { return m_index; }
  TImageP image() const {
    if (m_image || m_imageId.empty()) return m_image;
    return m_sl->loadFrameForIcon(m_imageId, m_fid, true);
  }
  //! The whole image, where a file has a smaller one for the icon.
  TImageP wholeImage() const {
    if (m_image || m_imageId.empty()) return m_image;
    // 0 uses the level properties' subsampling
    return m_sl->loadFrameForIcon(m_imageId, m_fid, false, 0);
  }

  //! Puts the image in memory, as showing the frame does.
  void keepInMemory() const {
    if (!m_imageId.empty()) m_sl->loadFrameInMemory(m_imageId, m_fid);
  }
};

// The frames that a row of an xsheet shows, also inside its sub-xsheets,
// whose images are not in memory.
void framesToLoad(std::vector<LevelFrame> &frames, const TXsheet *xsh, int row,
                  int depth = 0) {
  if (!xsh || row < 0 || depth > 32) return;
  for (int c = 0; c < xsh->getColumnCount(); ++c) {
    const TXshCell cell = xsh->getCell(row, c);
    if (cell.isEmpty()) continue;
    if (TXshChildLevel *child = cell.getChildLevel())
      framesToLoad(frames, child->getXsheet(), cell.m_frameId.getNumber() - 1,
                   depth + 1);
    else if (TXshSimpleLevel *sl = cell.getSimpleLevel()) {
      const TFrameId fid = cell.m_frameId;
      if (sl->isFid(fid) &&
          !ImageManager::instance()->isCached(sl->getImageId(fid)))
        frames.push_back(LevelFrame(sl, fid));
    }
  }
}

//=============================================================================

//============================
//
//    IconRenderer class
//
//----------------------------

class IconRenderer : public TThread::QtRunnable {
  TRaster32P m_icon;
  TDimension m_iconSize;
  std::string m_id;

  bool m_started;
  bool m_terminated;
  unsigned m_request;

public:
  IconRenderer(const std::string &id, const TDimension &iconSize);
  virtual ~IconRenderer();

  //! Whether it reads what the main thread edits: it is then run there
  //! (known issue 116), and not by the icons' thread.
  virtual bool readsLiveData() const { return false; }
  //! Of one that does: whether prepare() takes all that run() needs, so that
  //! the icons' thread runs it after all.
  virtual bool isPrepared() const { return false; }
  virtual void prepare() {}
  //! The images that it will need from files, which take long to load: the
  //! icons' thread puts them in memory before the main thread runs it.
  virtual std::vector<LevelFrame> imagesToLoad() const { return {}; }

  //! The place of this request among all those made.
  unsigned &request() { return m_request; }

  void run() override = 0;

  void setIcon(const TRaster32P &icon) { m_icon = icon; }
  TRaster32P getIcon() const { return m_icon; }

  TDimension getIconSize() { return m_iconSize; }
  const std::string &getId() const { return m_id; }

  bool &hasStarted() { return m_started; }
  bool &wasTerminated() { return m_terminated; }
};

//-----------------------------------------------------------------------------

IconRenderer::IconRenderer(const std::string &id, const TDimension &iconSize)
    : m_icon()
    , m_iconSize(iconSize)
    , m_id(id)
    , m_started(false)
    , m_terminated(false)
    , m_request(0) {
  connect(this, &IconRenderer::started, IconGenerator::instance(),
          &IconGenerator::onStarted);
  connect(this, &IconRenderer::finished, IconGenerator::instance(),
          &IconGenerator::onFinished);
  connect(this, &IconRenderer::canceled, IconGenerator::instance(),
          &IconGenerator::onCanceled, Qt::QueuedConnection);
  connect(this, &IconRenderer::terminated, IconGenerator::instance(),
          &IconGenerator::onTerminated, Qt::QueuedConnection);
}

//-----------------------------------------------------------------------------

IconRenderer::~IconRenderer() {}

//=============================================================================

//===================================
//
//    Specific icon renderers
//
//-----------------------------------

//=============================================================================

//======================================
//    NoImageIconRenderer class
//--------------------------------------

class NoImageIconRenderer final : public IconRenderer {
public:
  NoImageIconRenderer(const std::string &id, const TDimension &iconSize)
      : IconRenderer(id, iconSize) {}
  void run() override {
    try {
      TRaster32P ras(getIconSize());
      ras->fill(TPixel32::Gray);
      setIcon(ras);
    } catch (...) {
    }
  }
};

//=============================================================================

//======================================
//    VectorImageIconRenderer class
//--------------------------------------

class VectorImageIconRenderer final : public IconRenderer {
  TVectorImageP m_vimage;
  LevelFrame m_frame;
  // The palette when the icon was asked for: the main thread changes the
  // level's one while this thread works, with nothing to keep them apart.
  TPaletteP m_palette;
  IconGenerator::Settings m_settings;

public:
  VectorImageIconRenderer(const std::string &id, const TDimension &iconSize,
                          TXshSimpleLevelP sl, const TFrameId &fid,
                          const TPaletteP &palette,
                          const IconGenerator::Settings &settings)
      : IconRenderer(id, iconSize)
      , m_vimage()
      , m_frame(sl, fid)
      , m_palette(palette)
      , m_settings(settings) {
    m_frame.detach();
  }

  VectorImageIconRenderer(const std::string &id, const TDimension &iconSize,
                          TVectorImageP vimage,
                          const IconGenerator::Settings &settings)
      : IconRenderer(id, iconSize)
      , m_vimage(vimage)
      , m_palette(vimage->getPalette())
      , m_settings(settings) {}

  TRaster32P generateRaster(const TDimension &iconSize) const;
  void run() override;
};

//-----------------------------------------------------------------------------

TRaster32P VectorImageIconRenderer::generateRaster(
    const TDimension &iconSize) const {
  TVectorImageP vimage;

  int frame = 0;
  if (!m_vimage) {
    TImageP image = m_frame.image();
    if (!image) return TRaster32P();
    vimage = (TVectorImageP)image;
    if (!vimage) return TRaster32P();
    frame = m_frame.index();
  } else
    vimage = m_vimage;
  assert(vimage);

  TRaster32P ras(convertToIcon(vimage, m_palette, frame, iconSize, m_settings));

  return ras;
}

//-----------------------------------------------------------------------------

void VectorImageIconRenderer::run() {
  try {
    TRaster32P ras(generateRaster(getIconSize()));

    if (ras) setIcon(ras);
  } catch (...) {
  }
}

//=============================================================================

//======================================
//    SplineImageIconRenderer class
//--------------------------------------

class SplineIconRenderer final : public IconRenderer {
  TSmartPointerT<TStageObjectSpline> m_spline;

public:
  SplineIconRenderer(const std::string &id, const TDimension &iconSize,
                     TStageObjectSpline *spline)
      : IconRenderer(id, iconSize), m_spline(spline) {}

  bool readsLiveData() const override { return true; }

  TRaster32P generateRaster(const TDimension &iconSize) const;
  void run() override;
};

//-----------------------------------------------------------------------------

TRaster32P SplineIconRenderer::generateRaster(
    const TDimension &iconSize) const {
  // get the glContext
  TOfflineGL *glContext =
      IconGenerator::instance()->getOfflineGLContext(iconSize);
  glContext->makeCurrent();
  glContext->clear(TPixel32::White);

  const TStroke *stroke = m_spline->getStroke();
  assert(stroke);
  if (!stroke) {
    glContext->doneCurrent();
    return TRaster32P();
  }
  TRectD sbbox = stroke->getBBox();

  glColor3d(0, 0, 0);
  double scaleX = 1, scaleY = 1;
  if (sbbox.getLx() > 0.0) scaleX = (double)iconSize.lx / sbbox.getLx();
  if (sbbox.getLy() > 0.0) scaleY = (double)iconSize.ly / sbbox.getLy();
  double scale         = 0.8 * std::min(scaleX, scaleY);
  TPointD centerStroke = 0.5 * (sbbox.getP00() + sbbox.getP11());
  TPointD centerPixmap(iconSize.lx * 0.5, iconSize.ly * 0.5);
  glPushMatrix();
  tglMultMatrix(TScale(scale).place(centerStroke, centerPixmap));
  int n = 50;
  glBegin(GL_LINE_STRIP);
  for (int i = 0; i < n; i++)
    tglVertex(stroke->getPoint((double)i / (double)(n - 1)));
  glEnd();
  glPopMatrix();

  TRaster32P ras(iconSize);
  glContext->getRaster(ras);
  glContext->doneCurrent();
  return ras;
}

//-----------------------------------------------------------------------------

void SplineIconRenderer::run() {
  TRaster32P raster = generateRaster(getIconSize());
  if (raster) setIcon(raster);
}

//=============================================================================

//======================================
//    RasterImageIconRenderer class
//--------------------------------------

class RasterImageIconRenderer final : public IconRenderer {
  LevelFrame m_frame;

public:
  RasterImageIconRenderer(const std::string &id, const TDimension &iconSize,
                          TXshSimpleLevelP sl, const TFrameId &fid)
      : IconRenderer(id, iconSize), m_frame(sl, fid) {}

  // (not a copy, as of a vector image: many whole rasters at once)
  bool readsLiveData() const override { return m_frame.isLive(); }

  void run() override;
};

//-----------------------------------------------------------------------------

void RasterImageIconRenderer::run() {
  TImageP image = m_frame.image();
  if (!image) return;

  TRasterImageP rimage = (TRasterImageP)image;
  assert(rimage);

  TRaster32P icon(convertToIcon(rimage, getIconSize()));

  if (icon) setIcon(icon);
}

//=============================================================================

//======================================
//    ToonzImageIconRenderer class
//--------------------------------------

class ToonzImageIconRenderer final : public IconRenderer {
  LevelFrame m_frame;
  bool m_hasPalette;
  IconGenerator::Settings m_settings;

  TRasterCM32P m_tnzImgIcon;

public:
  ToonzImageIconRenderer(const std::string &id, const TDimension &iconSize,
                         TXshSimpleLevelP sl, const TFrameId &fid,
                         const IconGenerator::Settings &settings)
      : IconRenderer(id, iconSize)
      , m_frame(sl, fid)
      , m_hasPalette(sl->getPalette() != 0)
      , m_settings(settings)
      , m_tnzImgIcon(0) {}

  bool readsLiveData() const override { return m_frame.isLive(); }

  void run() override;

  void setIcon_TnzImg(const TRasterCM32P &timgp) { m_tnzImgIcon = timgp; }
  TRasterCM32P getIcon_TnzImg() const { return m_tnzImgIcon; }
};

//-----------------------------------------------------------------------------

void ToonzImageIconRenderer::run() {
  TImageP image = m_frame.image();
  if (!image) return;

  TRasterImageP rimage(image);
  if (rimage) {
    TRaster32P icon(convertToIcon(rimage, getIconSize()));
    if (icon) setIcon(icon);

    return;
  }

  TToonzImageP timage = (TToonzImageP)image;

  TDimension iconSize(getIconSize());
  if (!timage) {
    TRaster32P p(iconSize.lx, iconSize.ly);
    p->fill(TPixelRGBM32::Yellow);
    setIcon(p);

    return;
  }

  TRasterCM32P rasCM32 = timage->getRaster();
  if (!rasCM32.getPointer()) return;

  int lx     = rasCM32->getSize().lx;
  int ly     = rasCM32->getSize().ly;
  int iconLx = iconSize.lx, iconLy = iconSize.ly;

  TRaster32P icon(iconSize);

  icon->fill(m_settings.m_blackBgCheck ? TPixel::Black : TPixel::White);

  if (lx != iconLx && ly != iconLy) {
    // The icons stored in the tlv file don't have the required size.
    // Fetch the original and iconize it.

    image = m_frame.wholeImage();
    if (!image) return;

    timage = (TToonzImageP)image;
    if (!timage) {
      TRaster32P p(iconSize.lx, iconSize.ly);
      p->fill(TPixelRGBM32::Yellow);
      setIcon(p);

      return;
    }

    rasCM32 = timage->getRaster();
    if (!rasCM32.getPointer()) return;

    TRasterCM32P auxCM32(icon->getSize());
    auxCM32->clear();

    TRop::makeIcon(auxCM32, rasCM32);
    rasCM32 = auxCM32;
  }

  // The colors are applied when the icon is shown (see getIcon())
  if (!m_hasPalette) return;

  // an image in memory of the icon's size: not its own raster, which the
  // tools edit
  if (m_frame.isLive() && rasCM32 == timage->getRaster())
    rasCM32 = rasCM32->clone();

  setIcon_TnzImg(rasCM32);
}

//=============================================================================

//======================================
//    MeshImageIconRenderer class
//--------------------------------------

class MeshImageIconRenderer final : public IconRenderer {
  TMeshImageP m_image;
  LevelFrame m_frame;
  IconGenerator::Settings m_settings;

public:
  MeshImageIconRenderer(const std::string &id, const TDimension &iconSize,
                        TXshSimpleLevelP sl, const TFrameId &fid,
                        const IconGenerator::Settings &settings)
      : IconRenderer(id, iconSize)
      , m_image()
      , m_frame(sl, fid)
      , m_settings(settings) {
    m_frame.detach();
  }

  MeshImageIconRenderer(const std::string &id, const TDimension &iconSize,
                        TMeshImageP image,
                        const IconGenerator::Settings &settings)
      : IconRenderer(id, iconSize)
      , m_image(image)
      , m_settings(settings) {}

  TRaster32P generateRaster(const TDimension &iconSize) const;
  void run() override;
};

//-----------------------------------------------------------------------------

TRaster32P MeshImageIconRenderer::generateRaster(
    const TDimension &iconSize) const {
  TMeshImageP mi;

  int frame = 0;
  if (!m_image) {
    TImageP image = m_frame.image();
    if (!image) return TRaster32P();

    mi = (TMeshImageP)image;
    if (!mi) return TRaster32P();

    frame = m_frame.index();
  } else
    mi = m_image;

  assert(mi);

  return convertToIcon(mi, frame, iconSize, m_settings);
}

//-----------------------------------------------------------------------------

void MeshImageIconRenderer::run() {
  try {
    TRaster32P ras(generateRaster(getIconSize()));

    if (ras) setIcon(ras);
  } catch (...) {
  }
}

//=============================================================================

//==================================
//    XsheetIconRenderer class
//----------------------------------

class XsheetIconRenderer final : public IconRenderer {
  TXsheet *m_xsheet;
  int m_row;
  std::unique_ptr<FrameSnapshot> m_frame;
  TRaster32P m_background;

public:
  XsheetIconRenderer(const std::string &id, const TDimension &iconSize,
                     TXsheet *xsheet, int row = 0)
      : IconRenderer(id, iconSize), m_xsheet(xsheet), m_row(row) {
    if (m_xsheet) {
      assert(m_xsheet->getRefCount() > 0);
      m_xsheet->addRef();
    }
  }

  ~XsheetIconRenderer() {
    if (m_xsheet) m_xsheet->release();
  }

  bool readsLiveData() const override { return true; }
  std::vector<LevelFrame> imagesToLoad() const override {
    std::vector<LevelFrame> frames;
    framesToLoad(frames, m_xsheet, m_row);
    return frames;
  }

  // The row first, then the name: "A" and its row 11 were "sub:A11", like
  // "A1" and its row 1 (known issue 141)
  static std::string getId(TXshChildLevel *level, int row) {
    return idPrefix + std::to_string(row) + ":" + ::to_string(level->getName());
  }
  static const std::string idPrefix;

  bool isPrepared() const override { return true; }
  void prepare() override;
  TRaster32P generateRaster();
  void run() override;
};

const std::string XsheetIconRenderer::idPrefix = "sub:";

//-----------------------------------------------------------------------------

namespace {
//! Forgets the icons of all the frames of a sub-xsheet.
void removeSubXsheetIcons(TXshChildLevel *level) {
  const std::string prefix = XsheetIconRenderer::idPrefix;
  const std::string name   = ::to_string(level->getName());
  std::vector<std::string> ids;
  for (auto it = iconsMap.lower_bound(prefix);
       it != iconsMap.end() && it->compare(0, prefix.size(), prefix) == 0;
       ++it) {
    const std::string::size_type colon = it->find(':', prefix.size());
    if (colon != std::string::npos && it->compare(colon + 1, std::string::npos,
                                                  name) == 0)
      ids.push_back(*it);
  }
  for (const std::string &id : ids) removeIcon(id);
}
}  // namespace

//-----------------------------------------------------------------------------

//! All that is read of the xsheet and its scene.
void XsheetIconRenderer::prepare() {
  ToonzScene *scene = m_xsheet->getScene();
  TDimension res    = getIconSize();
  if (QCoreApplication::applicationName() == "ToonzPreview") {
    const TDimension iconSize = res;
    res                       = scene->getCurrentCamera()->getRes();
    if (res.lx > iconSize.lx || res.ly > iconSize.ly) {
      double sx = (double)iconSize.lx / res.lx;
      double sy = (double)iconSize.ly / res.ly;

      double s = std::min(sx, sy);
      res.lx   = tround(res.lx * s);
      res.ly   = tround(res.ly * s);
    }
  }
  m_background = TRaster32P(res);

  TPixel32 bgColor = scene->getProperties()->getBgColor();
  bgColor.m        = 255;
  m_background->fill(bgColor);

  // All checks are disabled
  m_frame.reset(new FrameSnapshot(*scene, res, m_row, m_xsheet));

  // not to be released, and maybe deleted, by the icons' thread
  m_xsheet->release();
  m_xsheet = 0;
}

//-----------------------------------------------------------------------------

TRaster32P XsheetIconRenderer::generateRaster() {
  if (!m_frame) prepare();
  m_frame->draw(m_background);
  return m_background;
}

//-----------------------------------------------------------------------------

void XsheetIconRenderer::run() {
  try {
    setIcon(generateRaster());
  } catch (...) {  // no icon
  }
  m_frame.reset();  // the copies are not needed any more
}

//=============================================================================

//================================
//    FileIconRenderer class
//--------------------------------

class FileIconRenderer final : public IconRenderer {
  TFilePath m_path;
  TFrameId m_fid;

public:
  FileIconRenderer(const TDimension &iconSize, const TFilePath &path,
                   const TFrameId &fid)
      : IconRenderer(getId(path, fid), iconSize), m_path(path), m_fid(fid) {}

  static std::string getId(const TFilePath &path, const TFrameId &fid);

  void run() override;
};

//-----------------------------------------------------------------------------

std::string FileIconRenderer::getId(const TFilePath &path,
                                    const TFrameId &fid) {
  std::string type(path.getType());

  if (type == "tab" || type == "tnz" ||
      type == "mesh" ||  // meshes are not currently viewable
      TFileType::isViewable(TFileType::getInfo(path))) {
    std::string fidNumber;
    if (fid != TFrameId::NO_FRAME)
      fidNumber = "frame:" + fid.expand(TFrameId::NO_PAD);
    return "$:" + ::to_string(path) + fidNumber;
  }

  // All the other types whose icon is the same for file type, get the same id
  // per type.
  else if (type == "tpl")
    return "$:tpl";
  else if (type == "tzp")
    return "$:tzp";
  else if (type == "svg")
    return "$:svg";
  else if (type == "tzu")
    return "$:tzu";
  else if (TFileType::getInfo(path) == TFileType::AUDIO_LEVEL)
    return "$:audio";
  else if (type == "scr")
    return "$:scr";
  else if (type == "mpath")
    return "$:mpath";
  else if (type == "curve")
    return "$:curve";
  else if (type == "cln")
    return "$:cln";
  else if (type == "tnzbat")
    return "$:tnzbat";
  else
    return "$:unknown";
}

//-----------------------------------------------------------------------------

TRaster32P IconGenerator::generateVectorFileIcon(const TFilePath &path,
                                                 const TDimension &iconSize,
                                                 const TFrameId &fid) {
  TLevelReaderP lr(path);
  TLevelP level = lr->loadInfo();
  if (level->begin() == level->end()) return TRaster32P();
  TFrameId frameId = fid;
  if (fid == TFrameId::NO_FRAME) frameId = level->begin()->first;
  TImageP img      = lr->getFrameReader(frameId)->load();
  TVectorImageP vi = img;
  if (!vi) return TRaster32P();
  vi->setPalette(level->getPalette());
  VectorImageIconRenderer vir("", iconSize, vi.getPointer(),
                              IconGenerator::Settings());
  return vir.generateRaster(iconSize);
}

//-----------------------------------------------------------------------------

TRaster32P IconGenerator::generateRasterFileIcon(const TFilePath &path,
                                                 const TDimension &iconSize,
                                                 const TFrameId &fid) {
  TImageP img;

  try {
    // Attempt image reading
    TLevelReaderP lr(path);
    TLevelP level = lr->loadInfo();

    if (level->begin() == level->end()) return TRaster32P();

    TFrameId frameId = fid;
    if (fid == TFrameId::NO_FRAME)  // In case no frame was specified, pick the
      frameId = level->begin()->first;  // first level frame

    TImageReaderP ir = lr->getFrameReader(frameId);

    if (const TImageInfo *ii = ir->getImageInfo()) {
      int shrinkX = ii->m_lx / iconSize.lx;
      int shrinkY = ii->m_ly / iconSize.ly;
      int shrink  = shrinkX < shrinkY ? shrinkX : shrinkY;

      if (shrink > 1) ir->setShrink(shrink);
    }
    bool isDll = QCoreApplication::applicationName() == "ToonzPreview";
    img        = (toUpper(path.getType()) == "TLV" && !isDll) ? ir->loadIcon()
                                                              : ir->load();
  } catch (...) {
  }

  // Extract a 32-bit fullcolor raster from img
  TRaster32P ras32;

  if (TRasterImageP ri = img) {
    ras32 = ri->getRaster();

    if (!ras32) {
      if (TRasterGR8P rasGR8 = ri->getRaster()) {
        TRaster32P raux(rasGR8->getSize());
        TRop::convert(raux, rasGR8);
        ras32 = raux;
      }
    }
  } else if (TToonzImageP ti = img) {
    TRasterCM32P auxRaster = ti->getRaster();
    TRaster32P dstRaster(auxRaster->getSize());

    if (TPaletteP plt = ti->getPalette())
      TRop::convert(dstRaster, auxRaster, plt, false);
    else
      dstRaster->fill(TPixel32::Magenta);
    ras32 = TRaster32P(dstRaster->getLx(), dstRaster->getLy());
    ras32->fill(TPixel32::White);
    TRop::over(ras32, dstRaster);
  }

  if (!ras32) return TRaster32P();

  /*
// NOTE: The following was possible with the old Qt version 4.3.3 - but in the
new 4.5.0
// it's not: 'It is not safe to use QPixmaps outside the GUI thread'...
TRaster32P icon;
{
QPixmap p(rasterToQPixmap(ras32));
icon = rasterFromQPixmap(
  scalePixmapKeepingAspectRatio(p, QSize(iconSize.lx, iconSize.ly),
Qt::transparent)
  , false);
}
*/

  double sx = double(iconSize.lx) / ras32->getLx();
  double sy = double(iconSize.ly) / ras32->getLy();
  double sc = std::min(sx, sy);

  TDimension finalIconSize(tround(ras32->getLx() * sc),
                           tround(ras32->getLy() * sc));

  TRaster32P icon(finalIconSize);

  TAffine aff = TScale(sc).place(ras32->getCenterD(), icon->getCenterD());

  // Fill with transparent color (no bands/borders needed in this mode)
  icon->fill(TPixel32::Magenta);

  // Perform resampling and scaling
  TRop::resample(icon, ras32, aff, TRop::ClosestPixel);

  if (icon) {
    if (::isUnpremultiplied(icon))  // APPALLING. I'm not touching this, but
      TRop::premultiply(
          icon);  // YOU JUST CAN'T TELL IF AN IMAGE IS PREMULTIPLIED
                  // OR NOT BY SCANNING ITS PIXELS.
                  // You either know it FOR A GIVEN, or you don't...      >_<
    TRectI srcBBoxI = ras32->getBounds();
    TRectD srcBBoxD = aff * TRectD(srcBBoxI.x0, srcBBoxI.y0, srcBBoxI.x1 + 1,
                                   srcBBoxI.y1 + 1);

    TRect bbox = TRect(tfloor(srcBBoxD.x0), tceil(srcBBoxD.y0) - 1,
                       tfloor(srcBBoxD.x1), tceil(srcBBoxD.y1) - 1);

    bbox = (bbox * icon->getBounds())
               .enlarge(-1);  // Add a 1 pixel transparent margin - this
    // if (bbox.getLx() > 0 &&
    //     bbox.getLy() > 0)  // way the actual content doesn't look trimmed.
    //   ::makeChessBackground(icon->extract(bbox));
  } else
    icon->fill(TPixel32(255, 0, 0));

  return icon;
}
//-----------------------------------------------------------------------------

TRaster32P IconGenerator::generateSplineFileIcon(const TFilePath &path,
                                                 const TDimension &iconSize) {
  TStageObjectSpline *spline = new TStageObjectSpline();
  TIStream is(path);
  spline->loadData(is);
  SplineIconRenderer sr("", iconSize, spline);
  TRaster32P icon = sr.generateRaster(iconSize);
  delete spline;
  return icon;
}

//-----------------------------------------------------------------------------

TRaster32P IconGenerator::generateMeshFileIcon(const TFilePath &path,
                                               const TDimension &iconSize,
                                               const TFrameId &fid) {
  TLevelReaderP lr(path);
  TLevelP level = lr->loadInfo();
  if (level->begin() == level->end()) return TRaster32P();

  TFrameId frameId = fid;
  if (fid == TFrameId::NO_FRAME) frameId = level->begin()->first;

  TMeshImageP mi = lr->getFrameReader(frameId)->load();
  if (!mi) return TRaster32P();

  MeshImageIconRenderer mir("", iconSize, mi.getPointer(),
                            IconGenerator::Settings());
  return mir.generateRaster(iconSize);
}

//-----------------------------------------------------------------------------

TRaster32P IconGenerator::generateSceneFileIcon(const TFilePath &path,
                                                const TDimension &iconSize,
                                                int row) {
  if (row == 0 || row == TFrameId::NO_FRAME - 1) {
    TFilePath iconPath =
        path.getParentDir() + "sceneIcons" + (path.getWideName() + L" .png");
    return generateRasterFileIcon(iconPath, iconSize, TFrameId::NO_FRAME);
  } else {
    if (row < 0) row = 0;
    // obsolete
    ToonzScene scene;
    try {
      scene.load(path);
    } catch (...) {
      scene.clear();
      return TRaster32P();
    }
    XsheetIconRenderer ir("", iconSize, scene.getXsheet(), row);
    return ir.generateRaster();
  }
}

//-----------------------------------------------------------------------------

void FileIconRenderer::run() {
  TDimension iconSize(getIconSize());
  try {
    TRaster32P iconRaster;
    std::string type(m_path.getType());

    if (type == "tnz" || type == "tab")
      iconRaster = IconGenerator::generateSceneFileIcon(m_path, iconSize,
                                                        m_fid.getNumber() - 1);
    else if (type == "pli")
      iconRaster =
          IconGenerator::generateVectorFileIcon(m_path, iconSize, m_fid);
    else if (type == "tpl") {
      QImage palette(":Resources/paletteicon.svg");
      setIcon(rasterFromQImage(palette));
      return;
    } else if (type == "tzp") {
      QImage palette(":Resources/tzpicon.png");
      setIcon(rasterFromQImage(palette));
      return;
    } else if (type == "svg") {
      QImage svg(getIconPath("svg_icon"));
      setIcon(rasterFromQImage(svg));
      return;
    } else if (type == "tzu") {
      QImage palette(":Resources/tzuicon.png");
      setIcon(rasterFromQImage(palette));
      return;
    } else if (TFileType::getInfo(m_path) == TFileType::AUDIO_LEVEL) {
      QImage loudspeaker(getIconPath("audio_icon"));
      setIcon(rasterFromQImage(loudspeaker));
      return;
    } else if (type == "scr") {
      QImage screensaver(":Resources/savescreen.png");
      setIcon(rasterFromQImage(screensaver));
      return;
    } else if (type == "psd") {
      QImage psdPath(getIconPath("psd_icon"));
      setIcon(rasterFromQImage(psdPath));
      return;
    } else if (type == "mesh")
      iconRaster = IconGenerator::generateMeshFileIcon(m_path, iconSize, m_fid);
    else if (TFileType::isViewable(TFileType::getInfo(m_path)) || type == "tlv")
      iconRaster =
          IconGenerator::generateRasterFileIcon(m_path, iconSize, m_fid);
    else if (type == "mpath") {
      QImage motionPath(getIconPath("motionpath_icon"));
      setIcon(rasterFromQImage(motionPath));
      return;
    } else if (type == "curve") {
      QImage curve(getIconPath("curve_icon"));
      setIcon(rasterFromQImage(curve));
      return;
    } else if (type == "cln") {
      QImage cln(getIconPath("cleanup_icon"));
      setIcon(rasterFromQImage(cln));
      return;
    } else if (type == "tnzbat") {
      QImage tnzBat(getIconPath("tasklist_icon"));
      setIcon(rasterFromQImage(tnzBat));
      return;
    } else if (type == "tls") {
      QImage tls(":Resources/magpie.svg");
      setIcon(rasterFromQImage(tls));
      return;
    } else if (type == "xdts") {
      QImage xdts(getIconPath("xdts_icon"));
      setIcon(rasterFromQImage(xdts));
      return;
    } else if (type == "js") {
      QImage script(getIconPath("script_icon"));
      setIcon(rasterFromQImage(script));
      return;
    } else if (type == "json") {
      QImage json(getIconPath("json_icon"));
      setIcon(rasterFromQImage(json));
      return;
    }

    else {
      QImage unknown(getIconPath("unknown_icon"));
      setIcon(rasterFromQImage(unknown));
      return;
    }
    if (!iconRaster) {
      QImage broken(getIconPath("broken_icon"));
      setIcon(rasterFromQImage(broken));
      return;
    }
    setIcon(iconRaster);
  } catch (const TImageVersionException &) {
    QImage unknown(getIconPath("unknown_icon"));
    setIcon(rasterFromQImage(unknown));
  } catch (...) {
    QImage broken(getIconPath("broken_icon"));
    setIcon(rasterFromQImage(broken));
  }
}

//=============================================================================

//================================
//    SceneIconRenderer class
//--------------------------------

class SceneIconRenderer final : public IconRenderer {
  ToonzScene *m_toonzScene;
  std::unique_ptr<FrameSnapshot> m_frame;
  TRaster32P m_background;

public:
  SceneIconRenderer(const TDimension &iconSize, ToonzScene *scene)
      : IconRenderer(getId(), iconSize), m_toonzScene(scene) {}

  bool readsLiveData() const override { return true; }
  std::vector<LevelFrame> imagesToLoad() const override {
    std::vector<LevelFrame> frames;
    framesToLoad(frames, m_toonzScene->getXsheet(), 0);
    return frames;
  }

  static std::string getId() { return "currentScene"; }

  bool isPrepared() const override { return true; }
  void prepare() override;
  void run() override;
};

//-----------------------------------------------------------------------------

//! All that is read of the scene.
void SceneIconRenderer::prepare() {
  m_background = TRaster32P(getIconSize());

  TPixel32 bgColor = m_toonzScene->getProperties()->getBgColor();
  bgColor.m        = 255;
  m_background->fill(bgColor);

  m_frame.reset(new FrameSnapshot(*m_toonzScene, getIconSize(), 0));
}

//-----------------------------------------------------------------------------

void SceneIconRenderer::run() {
  try {
    m_frame->draw(m_background);
    setIcon(m_background);
  } catch (...) {  // no icon
  }
  m_frame.reset();
}

//=============================================================================

//======================================
//    ImagesLoader class
//--------------------------------------

// Loads the images an icon needs; the main thread draws it then.
class ImagesLoader final : public IconRenderer {
  std::vector<LevelFrame> m_images;
  TThread::RunnableP m_renderer;

public:
  ImagesLoader(const std::string &id, const TDimension &iconSize,
               const std::vector<LevelFrame> &images,
               const TThread::RunnableP &renderer)
      : IconRenderer(id, iconSize), m_images(images), m_renderer(renderer) {}

  const TThread::RunnableP &renderer() const { return m_renderer; }

  void run() override {
    for (const LevelFrame &image : m_images) {
      try {
        image.keepInMemory();
      } catch (...) {  // drawn without it
      }
    }
  }
};

//=============================================================================

//===================================
//
//    IconGenerator class
//
//-----------------------------------

IconGenerator::IconGenerator()
    : m_iconSize(FilmstripIconSize)
    , m_requests(0)
    , m_mainTasksScheduled(false)
    , m_sharedPalettes(0) {
  m_executor.setMaxActiveTasks(1);  // Only one thread to render icons...
  m_executor.setDedicatedThreads(true);
  if (QCoreApplication::instance())
    QCoreApplication::instance()->installEventFilter(this);
}

//-----------------------------------------------------------------------------

IconGenerator::~IconGenerator() {}

//-----------------------------------------------------------------------------

IconGenerator *IconGenerator::instance() {
  bool isShellExtension = false;
  if (QCoreApplication::instance()) {
    if (QCoreApplication::applicationName() == "ToonzPreview") {
      isShellExtension = true;
    }
  }
  if (isShellExtension) {
    static IconGenerator *_instance = new IconGenerator();
    return _instance;
  }
  static IconGenerator _instance;
  return &_instance;
}

//-----------------------------------------------------------------------------

void IconGenerator::setFilmstripIconSize(const TDimension &dim) {
  FilmstripIconSize = dim;
}

//-----------------------------------------------------------------------------

TDimension IconGenerator::getIconSize() const { return FilmstripIconSize; }

//-----------------------------------------------------------------------------

TOfflineGL *IconGenerator::getOfflineGLContext(const TDimension &minSize) {
  const TDimension requiredSize(
      std::max(minSize.lx, std::max(FilmstripIconSize.lx, IconSize.lx)),
      std::max(minSize.ly, std::max(FilmstripIconSize.ly, IconSize.ly)));

  TOfflineGL *context = m_contexts.localData();
  // One context per rendering thread
  if (!context) {
    context = new TOfflineGL(requiredSize);
    m_contexts.setLocalData(context);
    return context;
  }

  const TDimension actualSize = context->getSize();
  if (actualSize.lx < requiredSize.lx || actualSize.ly < requiredSize.ly) {
    // Destroy the old FBO before the replacement context becomes current.
    m_contexts.setLocalData(nullptr);
    context = new TOfflineGL(requiredSize);
    m_contexts.setLocalData(context);
  }

  return context;
}
//-----------------------------------------------------------------------------

IconGenerator::SharedPalettes::SharedPalettes() {
  ++IconGenerator::instance()->m_sharedPalettes;
}

IconGenerator::SharedPalettes::~SharedPalettes() {
  IconGenerator *generator = IconGenerator::instance();
  if (--generator->m_sharedPalettes == 0) generator->m_paletteCopies.clear();
}

//-----------------------------------------------------------------------------

// A copy of the palette of the level's image: the image's own, or, if it is
// still to be loaded, the level's, which it gets then.
TPaletteP IconGenerator::copyPalette(TXshSimpleLevel *sl, const TFrameId &fid) {
  TPalette *palette = sl->getPalette();
  if (sl->isFid(fid)) {
    TImageP image = TImageCache::instance()->get(sl->getImageId(fid), false);
    if (image && image->getPalette()) palette = image->getPalette();
  }
  if (!palette) return TPaletteP();
  if (!m_sharedPalettes) return palette->clone();

  TPaletteP &copy = m_paletteCopies[palette];
  if (!copy) copy = palette->clone();
  return copy;
}

//-----------------------------------------------------------------------------

void IconGenerator::addTask(const std::string &id,
                            TThread::RunnableP iconRenderer) {
  iconsMap.insert(id);
  IconRenderer *ir = static_cast<IconRenderer *>(iconRenderer.getPointer());
  ir->request()    = ++m_requests;
  if (!ir->readsLiveData()) {
    m_executor.addTask(iconRenderer);
    return;
  }

  const std::vector<LevelFrame> images = ir->imagesToLoad();
  if (!images.empty()) {
    TThread::RunnableP loader(
        new ImagesLoader(id, getIconSize(), images, iconRenderer));
    m_loaders.push_back(loader);
    m_executor.addTask(loader);
    return;
  }
  addMainTask(iconRenderer);
}

//-----------------------------------------------------------------------------

void IconGenerator::addMainTask(TThread::RunnableP iconRenderer) {
  IconRenderer *ir = static_cast<IconRenderer *>(iconRenderer.getPointer());
  const std::string &id = ir->getId();

  // One asked for again before it was drawn is drawn once, as it is then
  auto it = std::find_if(m_mainTasks.begin(), m_mainTasks.end(),
                         [&id](const TThread::RunnableP &task) {
                           return static_cast<IconRenderer *>(task.getPointer())
                                      ->getId() == id;
                         });
  if (it != m_mainTasks.end()) {
    if (static_cast<IconRenderer *>(it->getPointer())->request() <
        ir->request())
      *it = iconRenderer;
  } else
    m_mainTasks.push_back(iconRenderer);
  scheduleMainTask();
}

//-----------------------------------------------------------------------------

void IconGenerator::scheduleMainTask() {
  if (m_mainTasksScheduled || m_mainTasks.empty()) return;
  m_mainTasksScheduled = true;
  QTimer::singleShot(0, this, &IconGenerator::runMainTask);
}

//-----------------------------------------------------------------------------

namespace {
// While the user is dragging, scrolling or typing the icons wait for a pause
// this long, in milliseconds; but one is drawn now and then all the same.
const int kInputPause      = 40;
const int kLongestIconWait = 250;
}  // namespace

bool IconGenerator::eventFilter(QObject *obj, QEvent *e) {
  switch (e->type()) {
  case QEvent::MouseButtonPress:
  case QEvent::MouseButtonRelease:
  case QEvent::MouseButtonDblClick:
  case QEvent::MouseMove:
  case QEvent::Wheel:
  case QEvent::KeyPress:
  case QEvent::KeyRelease:
  case QEvent::TabletPress:
  case QEvent::TabletMove:
  case QEvent::TabletRelease:
  case QEvent::TouchBegin:
  case QEvent::TouchUpdate:
  case QEvent::TouchEnd:
  case QEvent::NativeGesture:
    m_lastInput.start();
    break;
  default:
    break;
  }
  return QObject::eventFilter(obj, e);
}

//-----------------------------------------------------------------------------

// One icon at a time, so that the interface goes on between them, and none
// while the user's input comes in.
void IconGenerator::runMainTask() {
  m_mainTasksScheduled = false;
  if (m_mainTasks.empty()) return;

  if (m_lastInput.isValid() && !m_lastInput.hasExpired(kInputPause)) {
    if (!m_lastMainTask.isValid()) m_lastMainTask.start();
    if (!m_lastMainTask.hasExpired(kLongestIconWait)) {
      m_mainTasksScheduled = true;
      QTimer::singleShot(kInputPause, this, &IconGenerator::runMainTask);
      return;
    }
  }

  // One prepared for the icons' thread at a time, since it holds copies of
  // images: the others wait, releasePrepared() goes on with them
  auto it = std::find_if(m_mainTasks.begin(), m_mainTasks.end(),
                         [this](const TThread::RunnableP &task) {
                           return !m_preparedTask ||
                                  !static_cast<IconRenderer *>(
                                       task.getPointer())
                                       ->isPrepared();
                         });
  if (it == m_mainTasks.end()) return;
  TThread::RunnableP task = *it;
  m_mainTasks.erase(it);
  scheduleMainTask();

  // removed meanwhile: nobody wants it
  IconRenderer *ir = static_cast<IconRenderer *>(task.getPointer());
  if (iconsMap.find(ir->getId()) == iconsMap.end()) return;

  if (ir->isPrepared()) {
    try {
      ir->prepare();
    } catch (...) {  // no icon
      m_lastMainTask.start();
      return;
    }
    m_lastMainTask.start();
    m_preparedTask = task;
    m_executor.addTask(task);
    return;
  }

  onStarted(task);
  try {
    task->run();
  } catch (...) {  // no icon, as in the icons' thread
    m_lastMainTask.start();
    return;
  }
  m_lastMainTask.start();  // from its end: the pause is the interface's
  onFinished(task);
}

//-----------------------------------------------------------------------------

//! \p task has left the icons' thread: the next one can be prepared.
void IconGenerator::releasePrepared(const TThread::RunnableP &task) {
  if (!m_preparedTask || m_preparedTask.getPointer() != task.getPointer())
    return;
  m_preparedTask = TThread::RunnableP();
  scheduleMainTask();
}

//-----------------------------------------------------------------------------

QPixmap IconGenerator::getIcon(TXshLevel *xl, const TFrameId &fid,
                               bool filmStrip, bool onDemand) {
  if (!xl) return QPixmap();

  if (TXshChildLevel *cl = xl->getChildLevel()) {
    if (filmStrip) return QPixmap();

    std::string id = XsheetIconRenderer::getId(cl, fid.getNumber() - 1);
    QPixmap pix;
    if (::getIcon(id, pix)) return pix;

    if (onDemand) return pix;

    TDimension iconSize = TDimension(80, 60);

    // The icon must be calculated - add an IconRenderer task.
    // storeIcon(id, QPixmap());   //It was automatically added by the former
    // access
    // of its frame (known issue 141: it was always of row 0)
    addTask(id, new XsheetIconRenderer(id, iconSize, cl->getXsheet(),
                                       fid.getNumber() - 1));
  }

  if (TXshSimpleLevel *sl = xl->getSimpleLevel()) {
    // make thumbnails for cleanup preview and cameratest to be the same as
    // normal TLV
    std::string id;
    int status = sl->getFrameStatus(fid);
    if (sl->getType() == TZP_XSHLEVEL &&
        status & TXshSimpleLevel::CleanupPreview) {
      sl->setFrameStatus(fid, status & ~TXshSimpleLevel::CleanupPreview);
      id = sl->getIconId(fid);
      sl->setFrameStatus(fid, status);
    } else
      id = sl->getIconId(fid);

    if (!filmStrip) id += "_small";

    QPixmap pix;
    if (::getIcon(id, pix, xl->getSimpleLevel())) return pix;

    if (onDemand) return pix;

    IconGenerator::Settings oldSettings = m_settings;

    // Disable transparency check for cast and xsheet icons
    if (!filmStrip) m_settings = IconGenerator::Settings();

    TDimension iconSize = filmStrip ? m_iconSize : TDimension(80, 60);

    // storeIcon(id, QPixmap());

    int type = sl->getType();
    switch (type) {
    case OVL_XSHLEVEL:
    case TZI_XSHLEVEL:
      addTask(id, new RasterImageIconRenderer(id, iconSize, sl, fid));
      break;
    case PLI_XSHLEVEL:
      addTask(id, new VectorImageIconRenderer(id, iconSize, sl, fid,
                                              copyPalette(sl, fid),
                                              m_settings));
      break;
    case TZP_XSHLEVEL:
      // Yep, we could have rasters, due to a cleanupping process
      if (status == TXshSimpleLevel::Scanned)
        addTask(id, new RasterImageIconRenderer(id, iconSize, sl, fid));
      else
        addTask(id,
                new ToonzImageIconRenderer(id, iconSize, sl, fid, m_settings));
      break;
    case MESH_XSHLEVEL:
      addTask(id, new MeshImageIconRenderer(id, iconSize, sl, fid, m_settings));
      break;
    default:
      addTask(id, new NoImageIconRenderer(id, iconSize));
      break;
    }

    m_settings = oldSettings;
  }

  return QPixmap();
}

//-----------------------------------------------------------------------------

QPixmap IconGenerator::getSizedIcon(TXshLevel *xl, const TFrameId &fid,
                                    std::string newId, TDimension dim) {
  if (!xl) return QPixmap();

  if (TXshChildLevel *cl = xl->getChildLevel()) {
    std::string id = XsheetIconRenderer::getId(cl, fid.getNumber() - 1);
    QPixmap pix;
    if (::getIcon(id, pix)) return pix;

    // if (onDemand) return pix;

    TDimension iconSize = TDimension(80, 60);
    if (dim != TDimension(0, 0)) {
      iconSize = dim;
    }

    // The icon must be calculated - add an IconRenderer task.
    // storeIcon(id, QPixmap());   //It was automatically added by the former
    // access
    // of its frame (known issue 141: it was always of row 0)
    addTask(id, new XsheetIconRenderer(id, iconSize, cl->getXsheet(),
                                       fid.getNumber() - 1));
  }

  if (TXshSimpleLevel *sl = xl->getSimpleLevel()) {
    // make thumbnails for cleanup preview and cameratest to be the same as
    // normal TLV
    std::string id;
    int status = sl->getFrameStatus(fid);
    if (sl->getType() == TZP_XSHLEVEL &&
        status & TXshSimpleLevel::CleanupPreview) {
      sl->setFrameStatus(fid, status & ~TXshSimpleLevel::CleanupPreview);
      id = sl->getIconId(fid);
      sl->setFrameStatus(fid, status);
    } else
      id = sl->getIconId(fid);

    id += newId;

    QPixmap pix;
    if (::getIcon(id, pix, xl->getSimpleLevel())) return pix;

    // if (onDemand) return pix;

    IconGenerator::Settings oldSettings = m_settings;

    // Disable transparency check for cast and xsheet icons
    // if (!filmStrip) m_settings = IconGenerator::Settings();

    TDimension iconSize = TDimension(80, 60);
    if (dim != TDimension(0, 0)) {
      iconSize = dim;
    }

    // storeIcon(id, QPixmap());

    int type = sl->getType();
    switch (type) {
    case OVL_XSHLEVEL:
    case TZI_XSHLEVEL:
      addTask(id, new RasterImageIconRenderer(id, iconSize, sl, fid));
      break;
    case PLI_XSHLEVEL:
      addTask(id, new VectorImageIconRenderer(id, iconSize, sl, fid,
                                              copyPalette(sl, fid),
                                              m_settings));
      break;
    case TZP_XSHLEVEL:
      // Yep, we could have rasters, due to a cleanupping process
      if (status == TXshSimpleLevel::Scanned)
        addTask(id, new RasterImageIconRenderer(id, iconSize, sl, fid));
      else
        addTask(id,
                new ToonzImageIconRenderer(id, iconSize, sl, fid, m_settings));
      break;
    case MESH_XSHLEVEL:
      addTask(id, new MeshImageIconRenderer(id, iconSize, sl, fid, m_settings));
      break;
    default:
      assert(false);
      break;
    }

    m_settings = oldSettings;
  }

  return QPixmap();
}

//-----------------------------------------------------------------------------

QPixmap IconGenerator::getResponsiveIcon(TXshLevel *xl, const TFrameId &fid,
                                         const TDimension &dim) {
  if (!xl) return QPixmap();
  TXshSimpleLevel *sl = xl->getSimpleLevel();
  if (!sl) return QPixmap();

  const std::string baseId = filmstripIconBaseId(sl, fid);
  const std::string key =
      responsiveIconKey(baseId, dim, sl->getRenumberCount());
  retainResponsiveIcon(baseId, key);
  return getSizedIcon(xl, fid, key.substr(baseId.size()), dim);
}

//-----------------------------------------------------------------------------

void IconGenerator::invalidate(TXshLevel *xl, const TFrameId &fid,
                               bool onlyFilmStrip) {
  if (!xl) return;

  if (TXshSimpleLevel *sl = xl->getSimpleLevel()) {
    std::string id = sl->getIconId(fid);
    removeResponsiveSizedIcons(filmstripIconBaseId(sl, fid));

    int type = sl->getType();

    switch (type) {
    case OVL_XSHLEVEL:
    case TZI_XSHLEVEL:
      addTask(id, new RasterImageIconRenderer(id, getIconSize(), sl, fid));
      break;
    case PLI_XSHLEVEL:
      removeIcon(id);
      addTask(id, new VectorImageIconRenderer(id, getIconSize(), sl, fid,
                                              copyPalette(sl, fid),
                                              m_settings));
      break;
    case TZP_XSHLEVEL:
      if (sl->getFrameStatus(fid) == TXshSimpleLevel::Scanned)
        addTask(id, new RasterImageIconRenderer(id, getIconSize(), sl, fid));
      else
        addTask(id, new ToonzImageIconRenderer(id, getIconSize(), sl, fid,
                                               m_settings));
      break;
    case MESH_XSHLEVEL:
      addTask(id, new MeshImageIconRenderer(id, getIconSize(), sl, fid,
                                            m_settings));
      break;
    default:
      addTask(id, new NoImageIconRenderer(id, getIconSize()));
      break;
    }

    if (onlyFilmStrip) return;

    id += "_small";
    if (iconsMap.find(id) == iconsMap.end()) return;

    // Not-filmstrip icons disable all checks
    IconGenerator::Settings oldSettings = m_settings;
    m_settings.m_transparencyCheck      = false;
    m_settings.m_inkIndex               = -1;
    m_settings.m_paintIndex             = -1;
    m_settings.m_blackBgCheck           = false;

    switch (type) {
    case OVL_XSHLEVEL:
    case TZI_XSHLEVEL:
      addTask(id, new RasterImageIconRenderer(id, TDimension(80, 60), sl, fid));
      break;
    case PLI_XSHLEVEL:
      addTask(id, new VectorImageIconRenderer(id, TDimension(80, 60), sl, fid,
                                              copyPalette(sl, fid),
                                              m_settings));
      break;
    case TZP_XSHLEVEL:
      if (sl->getFrameStatus(fid) == TXshSimpleLevel::Scanned)
        addTask(id,
                new RasterImageIconRenderer(id, TDimension(80, 60), sl, fid));
      else
        addTask(id, new ToonzImageIconRenderer(id, TDimension(80, 60), sl, fid,
                                               m_settings));
      break;
    case MESH_XSHLEVEL:
      addTask(id, new MeshImageIconRenderer(id, TDimension(80, 60), sl, fid,
                                            m_settings));
      break;
    default:
      addTask(id, new NoImageIconRenderer(id, TDimension(80, 60)));
      break;
    }

    m_settings = oldSettings;
  } else if (TXshChildLevel *cl = xl->getChildLevel()) {
    if (onlyFilmStrip) return;

    // Its other frames have changed too (known issue 141)
    removeSubXsheetIcons(cl);

    getIcon(xl, fid);
  }
}

//-----------------------------------------------------------------------------

void IconGenerator::remove(TXshLevel *xl, const TFrameId &fid,
                           bool onlyFilmStrip) {
  if (!xl) return;
  if (TXshSimpleLevel *sl = xl->getSimpleLevel()) {
    std::string id(sl->getIconId(fid));

    removeIcon(id);
    removeResponsiveSizedIcons(filmstripIconBaseId(sl, fid));
    if (!onlyFilmStrip) removeIcon(id + "_small");
  } else {
    TXshChildLevel *cl = xl->getChildLevel();
    if (cl && !onlyFilmStrip)
      removeIcon(XsheetIconRenderer::getId(cl, fid.getNumber() - 1));
  }
}

//-----------------------------------------------------------------------------

QPixmap IconGenerator::getIcon(TStageObjectSpline *spline) {
  if (!spline) return QPixmap();
  std::string iconName = spline->getIconId();

  QPixmap pix;
  if (::getIcon(iconName, pix)) return pix;

  // storeIcon(id, QPixmap());
  addTask(iconName, new SplineIconRenderer(iconName, getIconSize(), spline));

  return QPixmap();
}

//-----------------------------------------------------------------------------

void IconGenerator::invalidate(TStageObjectSpline *spline) {
  if (!spline) return;
  std::string iconName = spline->getIconId();
  removeIcon(iconName);

  addTask(iconName, new SplineIconRenderer(iconName, getIconSize(), spline));
}

//-----------------------------------------------------------------------------

void IconGenerator::remove(TStageObjectSpline *spline) {
  if (!spline) return;
  std::string iconName = spline->getIconId();
  removeIcon(iconName);
}

//-----------------------------------------------------------------------------

QPixmap IconGenerator::getIcon(const TFilePath &path, const TFrameId &fid) {
  std::string id = FileIconRenderer::getId(path, fid);

  QPixmap pix;
  TDimension fileIconSize(80, 60);
  // Here the fileIconSize is input in order to check if the icon is obtained
  // with high-dpi (i.e. devPixRatio > 1.0).
  if (::getIcon(id, pix, 0, fileIconSize)) return pix;

  addTask(id, new FileIconRenderer(fileIconSize, path, fid));

  return QPixmap();
}

//-----------------------------------------------------------------------------

void IconGenerator::invalidate(const TFilePath &path, const TFrameId &fid) {
  std::string id = FileIconRenderer::getId(path, fid);
  removeIcon(id);
  addTask(id, new FileIconRenderer(TDimension(80, 60), path, fid));
}

//-----------------------------------------------------------------------------

void IconGenerator::remove(const TFilePath &path, const TFrameId &fid) {
  removeIcon(FileIconRenderer::getId(path, fid));
}

//-----------------------------------------------------------------------------

QPixmap IconGenerator::getSceneIcon(ToonzScene *scene) {
  std::string id(SceneIconRenderer::getId());

  QPixmap pix;
  if (::getIcon(id, pix)) return pix;

  // storeIcon(id, QPixmap());
  addTask(id, new SceneIconRenderer(getIconSize(), scene));

  return QPixmap();
}

//-----------------------------------------------------------------------------

void IconGenerator::invalidateSceneIcon() {
  removeIcon(SceneIconRenderer::getId());
}

//-----------------------------------------------------------------------------

void IconGenerator::remap(const std::string &newIconId,
                          const std::string &oldIconId) {
  IconIterator it = iconsMap.find(oldIconId);
  if (it == iconsMap.end()) return;

  iconsMap.erase(it);
  iconsMap.insert(newIconId);

  TImageCache::instance()->remap(newIconId, oldIconId);
}

//-----------------------------------------------------------------------------

void IconGenerator::clearRequests() {
  m_executor.cancelAll();
  // forgotten, as onCanceled() does with those of the thread
  std::deque<TThread::RunnableP> tasks;
  tasks.swap(m_mainTasks);
  tasks.insert(tasks.end(), m_loaders.begin(), m_loaders.end());
  m_loaders.clear();
  m_preparedTask = TThread::RunnableP();
  for (const TThread::RunnableP &task : tasks)
    removeIcon(static_cast<IconRenderer *>(task.getPointer())->getId());
}

//-----------------------------------------------------------------------------

void IconGenerator::clearSceneIcons() {
  // Eliminate all icons whose prefix is not "$:" (that is, scene-independent
  // images).
  // The abovementioned prefix is internally recognized by the image cache when
  // the scene
  // changes to avoid clearing file browser's icons.

  // Observe that image cache's clear function invoked during scene changes is
  // called through
  // the ImageManager::clear() method, including FilmStrip icons.

  // note the ';' - which follows ':' in the ascii table
  iconsMap.erase(iconsMap.begin(), iconsMap.lower_bound("$:"));
  iconsMap.erase(iconsMap.lower_bound("$;"), iconsMap.end());
  m_lastRequests.clear();
}

//-----------------------------------------------------------------------------

void IconGenerator::onStarted(TThread::RunnableP iconRenderer) {
  IconRenderer *ir = static_cast<IconRenderer *>(iconRenderer.getPointer());

  ir->hasStarted() = true;
}

//-----------------------------------------------------------------------------

void IconGenerator::onCanceled(TThread::RunnableP iconRenderer) {
  releasePrepared(iconRenderer);
  IconRenderer *ir = static_cast<IconRenderer *>(iconRenderer.getPointer());

  if (!ir->hasStarted()) {
    removeIcon(ir->getId());
  }
}

//-----------------------------------------------------------------------------

void IconGenerator::onFinished(TThread::RunnableP iconRenderer) {
  releasePrepared(iconRenderer);
  IconRenderer *ir = static_cast<IconRenderer *>(iconRenderer.getPointer());

  // The images are in memory: the icon can be drawn, unless it has been
  // given up meanwhile (clearRequests(): its scene may be gone)
  if (ImagesLoader *loader = dynamic_cast<ImagesLoader *>(ir)) {
    auto it = std::find(m_loaders.begin(), m_loaders.end(), iconRenderer);
    if (it != m_loaders.end()) {
      m_loaders.erase(it);
      addMainTask(loader->renderer());
    }
    if (ir->wasTerminated()) m_iconsTerminationLoop.quit();
    return;
  }

  // The icons' thread may end after the main thread has drawn the same icon,
  // asked for later: that one stays.
  unsigned &last = m_lastRequests[ir->getId()];
  if (ir->request() < last) {
    if (ir->wasTerminated()) m_iconsTerminationLoop.quit();
    return;
  }
  last = ir->request();

  // if the icon was generated in TToonzImage format, cache it instead
  ToonzImageIconRenderer *tir = dynamic_cast<ToonzImageIconRenderer *>(ir);
  if (tir) {
    TRasterCM32P timgp = tir->getIcon_TnzImg();
    if (timgp) {
      ::setIcon_TnzImg(ir->getId(), timgp);
      emit iconGenerated();
      if (ir->wasTerminated()) m_iconsTerminationLoop.quit();
      return;
    }
  }

  // Update the icons map
  if (ir->getIcon()) {
    ::setIcon(ir->getId(), ir->getIcon());
    emit iconGenerated();
  }

  if (ir->wasTerminated()) m_iconsTerminationLoop.quit();
}

//-----------------------------------------------------------------------------

void IconGenerator::onException(TThread::RunnableP iconRenderer) {
  IconRenderer *ir = static_cast<IconRenderer *>(iconRenderer.getPointer());

  if (ir->wasTerminated()) m_iconsTerminationLoop.quit();
}

//-----------------------------------------------------------------------------

void IconGenerator::onTerminated(TThread::RunnableP iconRenderer) {
  IconRenderer *ir = static_cast<IconRenderer *>(iconRenderer.getPointer());

  ir->wasTerminated() = true;
  m_iconsTerminationLoop.exec();
}
