

// TnzCore includes
#include "tpixelutils.h"
#include "tstroke.h"
#include "tvectorrenderdata.h"
#include "tcolorfunctions.h"
#include "tpalette.h"
#include "tropcm.h"
#include "trasterimage.h"
#include "tvectorimage.h"
#include "tmeshimage.h"
#include "tcolorstyles.h"
#include "timage_io.h"
#include "tregion.h"
#include "toonz/toonzscene.h"

// TnzBase includes
#include "tenv.h"

// TnzExt includes
#include "ext/meshutils.h"
#include "ext/plasticskeleton.h"
#include "ext/plasticskeletondeformation.h"
#include "ext/plasticdeformerstorage.h"

// TnzLib includes
#include "toonz/stageplayer.h"
#include "toonz/stage.h"
#include "toonz/stage2.h"
#include "toonz/tcolumnfx.h"
#include "toonz/txsheet.h"
#include "toonz/txshsimplelevel.h"
#include "toonz/txshchildlevel.h"
#include "toonz/txshcolumn.h"
#include "toonz/txshcell.h"
#include "toonz/onionskinmask.h"
#include "toonz/dpiscale.h"
#include "toonz/imagemanager.h"
#include "toonz/tstageobjecttree.h"
#include "toonz/preferences.h"
#include "toonz/fill.h"
#include "toonz/levelproperties.h"
#include "toonz/autoclose.h"
#include "toonz/txshleveltypes.h"
#include "imagebuilders.h"
#include "toonz/tframehandlecore.h"
#include "toonz/preferences.h"

// Qt includes
#include <atomic>
#include <memory>

#include "toonz/stagevisitor.h"
#include "toonz/stageparts.h"
#include "toonz/frozenframe.h"
#include "toonz/viewer/stagemesh.h"
#include "toonz/viewer/viewer3d.h"
#include "toonz/withoutopengl.h"
#include "tcanvasutil.h"
#include "tparallel.h"
#include "tvectorcanvas.h"
#include "tvectorrasterizer.h"

//**********************************************************************************************
//    Stage namespace
//**********************************************************************************************

/*! \namespace Stage
    \brief The Stage namespace provides objects, classes and methods useful to
   view or display images.
*/

using namespace Stage;

/*! \var Stage::inch
                For historical reasons camera stand is defined in a coordinate
   system in which
                an inch is equal to 'Stage::inch' unit.
                Pay attention: modify this value condition apparent line
   thickness of
                images .pli.
*/
// const double Stage::inch = 53.33333;

//**********************************************************************************************
//    Local namespace
//**********************************************************************************************

namespace {

double getOnionSkinOpacity(const Stage::Player &player) {
  if (player.m_onionSkinDistance == 0) return 0.9;
  if (player.m_onionSkinOpacity >= 0.0) return player.m_onionSkinOpacity;
  return 1.0 -
         OnionSkinMask::getOnionSkinFade(player.m_onionSkinDistance);
}

//----------------------------------------------------------------

//=====================================================================

//  Plastic function declarations

/*!
  Returns from the specified player the stage object to be plastic
  deformed - or 0 if current Toonz rules prevent it from being deformed.
*/
TStageObject *plasticDeformedObj(const Stage::Player &player,
                                 const PlasticVisualSettings &pvs);


//----------------------------------------------------------------
// Transparency Check helper
//----------------------------------------------------------------

// High-tone empty pixels (paint = 0) blended with ink, causing dark gray.
// Force tone = 255 so quickPut treats them as fully transparent.
inline void forceHighToneEmptyPixels(TRasterCM32P &ras, int threshold) {
  if (!ras) return;

  ras->lock();
  TPixelCM32 *pix    = ras->pixels();
  TPixelCM32 *endPix = pix + ras->getLx() * ras->getLy();

  for (; pix < endPix; ++pix) {
    if (pix->getPaint() == 0 && pix->getTone() >= threshold) {
      pix->setTone(255);
    }
  }

  ras->unlock();
}

}  // namespace

//**********************************************************************************************
//    Picker  implementation
//**********************************************************************************************

Picker::Picker(const TAffine &viewAff, const TPointD &point,
               const ImagePainter::VisualSettings &vs, double devPixRatio)
    : Visitor(vs)
    , m_viewAff(viewAff)
    , m_point(point)
    , m_columnIndexes()
    , m_minDist2(25.0)
    , m_devPixRatio(devPixRatio) {}

//-----------------------------------------------------------------------------

void Picker::setMinimumDistance(double d) {
  m_minDist2 = m_devPixRatio * m_devPixRatio * d * d;
}

//-----------------------------------------------------------------------------

void Picker::onImage(const Stage::Player &player) {
  // if m_currentColumnIndex is other than the default value (-1),
  // then pick only the current column.
  if (m_currentColumnIndex != -1 &&
      m_currentColumnIndex != player.m_ancestorColumnIndex)
    return;

  bool picked   = false;
  TAffine aff   = m_viewAff * player.m_placement;
  TPointD point = aff.inv() * m_point;

  const TImageP &img = player.image();

  if (TVectorImageP vi = img) {
    double w         = 0;
    UINT strokeIndex = 0;
    double dist2     = 0;
    TRegion *r       = vi->getRegion(point);
    int styleId      = 0;
    if (r) styleId = r->getStyle();
    if (styleId != 0)
      picked = true;
    else if (vi->getNearestStroke(point, w, strokeIndex, dist2)) {
      dist2 *= aff.det();
      TStroke *stroke        = vi->getStroke(strokeIndex);
      TThickPoint thickPoint = stroke->getThickPoint(w);
      double len2            = thickPoint.thick * thickPoint.thick * aff.det();
      double checkDist       = std::max(m_minDist2, len2);
      if (dist2 < checkDist) picked = true;
    }
  } else if (TRasterImageP ri = img) {
    TRaster32P ras = ri->getRaster();
    if (!ras) return;

    TPointD pp = player.m_dpiAff.inv() * point + ras->getCenterD();
    TPoint p(tround(pp.x), tround(pp.y));
    if (!ras->getBounds().contains(p)) return;
    ras->lock();

    TPixel32 *pix = ras->pixels(p.y);
    if (pix[p.x].m != 0) picked = true;

    TAffine aff2 = (aff * player.m_dpiAff).inv();

    TPointD pa(p.x, p.y);
    TPointD dx = aff2 * (m_point + TPointD(3, 0)) - aff2 * m_point;
    TPointD dy = aff2 * (m_point + TPointD(0, 3)) - aff2 * m_point;
    double rx  = dx.x * dx.x + dx.y * dx.y;
    double ry  = dy.x * dy.x + dy.y * dy.y;
    int radius = tround(sqrt(rx > ry ? rx : ry));
    TRect rect = TRect(p.x - radius, p.y - radius, p.x + radius, p.y + radius) *
                 ras->getBounds();
    for (int y = rect.y0; !picked && y <= rect.y1; y++) {
      pix = ras->pixels(y);
      for (int x = rect.x0; !picked && x <= rect.x1; x++)
        if (pix[x].m != 0) picked = true;
    }

    ras->unlock();
  } else if (TToonzImageP ti = img) {
    TRasterCM32P ras = ti->getRaster();
    if (!ras) return;

    TPointD pp = player.m_dpiAff.inv() * point + ras->getCenterD();
    TPoint p(tround(pp.x), tround(pp.y));
    if (!ras->getBounds().contains(p)) return;
    ras->lock();

    TPixelCM32 *pix = ras->pixels(p.y) + p.x;
    if (!pix->isPurePaint() || pix->getPaint() != 0) picked = true;

    ras->unlock();
  }

  if (picked) {
    int columnIndex = player.m_ancestorColumnIndex;
    if (m_columnIndexes.empty() || m_columnIndexes.back() != columnIndex)
      m_columnIndexes.push_back(columnIndex);

    int row = player.m_frame;
    if (m_rows.empty() || m_rows.back() != row) m_rows.push_back(row);
  }
}

//-----------------------------------------------------------------------------

void Picker::beginMask() {}

//-----------------------------------------------------------------------------

void Picker::endMask() {}

//-----------------------------------------------------------------------------

void Picker::enableMask() {}

//-----------------------------------------------------------------------------

void Picker::disableMask() {}

//-----------------------------------------------------------------------------

int Picker::getColumnIndex() const {
  if (m_columnIndexes.empty())
    return -1;
  else
    return m_columnIndexes.back();
}

//-----------------------------------------------------------------------------

void Picker::getColumnIndexes(std::vector<int> &indexes) const {
  indexes = m_columnIndexes;
}
//-----------------------------------------------------------------------------

int Picker::getRow() const {
  if (m_rows.empty())
    return -1;
  else
    return m_rows.back();
}

//**********************************************************************************************
//    RasterPainter  implementation
//**********************************************************************************************

RasterPainter::RasterPainter(const TDimension &dim, const TAffine &viewAff,
                             const TRect &rect,
                             const ImagePainter::VisualSettings &vs,
                             bool checkFlags)
    : Visitor(vs)
    , m_dim(dim)
    , m_viewAff(viewAff)
    , m_clipRect(rect)
    , m_maskLevel(0)
    , m_singleColumnEnabled(false)
    , m_checkFlags(checkFlags)
    , m_doRasterDarkenBlendedView(false)
    , m_targetFailed(false)
    , m_origin(0.5 * dim.lx, 0.5 * dim.ly)
    , m_area(0, 0, dim.lx, dim.ly) {}

//-----------------------------------------------------------------------------

//! Used only for TAB Pro
void RasterPainter::beginMask() {
  if (m_record) {
    flushRasterImages();
    m_record->addMask(FrameRecord::Item::BeginMask);
    return;
  }
  const RasterPainterGl *gl = rasterPainterGl();
  if (m_target || !gl) {
    // no stencil on a raster (nor without OpenGL): the mask is not drawn,
    // what it masks is drawn whole
    if (cannotDraw(WithoutOpenGl::Mask)) ++m_hiddenMaskLevel;
    return;
  }
  flushRasterImages();  // to avoid doing it after beginMask
  ++m_maskLevel;
  gl->beginMask();
}
//! Used only for TAB Pro
void RasterPainter::endMask() {
  if (m_record) {
    flushRasterImages();
    m_record->addMask(FrameRecord::Item::EndMask);
    return;
  }
  const RasterPainterGl *gl = rasterPainterGl();
  if (m_target || !gl) {
    if (m_hiddenMaskLevel > 0) --m_hiddenMaskLevel;
    return;
  }
  flushRasterImages();  // if there are raster images in the mask, they must
                        // come out now
  --m_maskLevel;
  gl->endMask();
}
//! Used only for TAB Pro
void RasterPainter::enableMask() {
  if (m_record) {
    m_record->addMask(FrameRecord::Item::EnableMask);
    return;
  }
  const RasterPainterGl *gl = rasterPainterGl();
  if (m_target || !gl) return;
  gl->enableMask();
}
//! Used only for TAB Pro
void RasterPainter::disableMask() {
  if (m_record) {
    flushRasterImages();
    m_record->addMask(FrameRecord::Item::DisableMask);
    return;
  }
  const RasterPainterGl *gl = rasterPainterGl();
  if (m_target || !gl) return;
  flushRasterImages();  // if there are masked raster images, they must come out
                        // now
  gl->disableMask();
}

//-----------------------------------------------------------------------------

bool RasterPainter::cannotDraw(int what) {
  m_missing |= what;
  if (m_drawWhatItCan) return true;
  m_targetFailed = true;
  return false;
}

//-----------------------------------------------------------------------------

bool RasterPainter::putRaster(const TRaster32P &ras, const TPoint &pos) {
  if (m_target) {
    // On the raster as glDrawPixels() blends it on the context
    if (!m_targetFailed) TRop::over(m_target, ras, pos);
    return true;
  }
  const RasterPainterGl *gl = rasterPainterGl();
  if (!gl) {
    cannotDraw(WithoutOpenGl::NoContext);
    return false;
  }
  gl->drawPixels(ras, pos);
  return true;
}

//-----------------------------------------------------------------------------

bool RasterPainter::onTarget(const std::function<void(TCanvas &)> &draw) {
  if (!m_target) return false;
  const auto fromCentre = [&](TCanvas &canvas) {
    // the origin of the view is the raster's centre, or as setOrigin() says
    canvas.concat(TCanvasAffine::translation(m_origin.x, m_origin.y));
    draw(canvas);
  };
  if (m_frozen) {
    if (!TVectorRasterizer::isAvailable()) return false;
    m_frozen->addCalls(fromCentre, m_partCount - 1);
    return true;
  }
  if (m_parts) {
    if (!TVectorRasterizer::isAvailable()) return false;
    TCanvasTrace trace(m_area);
    fromCentre(trace);
    m_parts->m_parts.emplace_back();
    m_parts->m_parts.back().m_calls = trace.takeCalls();
    return true;
  }
  return TVectorRasterizer::drawOnCanvas(m_target, [&](TCanvas &canvas) {
    if (!m_range) {
      fromCentre(canvas);
      return;
    }
    TCanvasPart part(canvas, toCanvas(m_range->m_only));
    fromCentre(part);
  });
}

//-----------------------------------------------------------------------------

void RasterPainter::replay(const FrameRecord &record) {
  for (const FrameRecord::Item &item : record.items()) {
    switch (item.m_kind) {
    case FrameRecord::Item::BeginMask:
      beginMask();
      break;
    case FrameRecord::Item::EndMask:
      endMask();
      break;
    case FrameRecord::Item::EnableMask:
      enableMask();
      break;
    case FrameRecord::Item::DisableMask:
      disableMask();
      break;
    case FrameRecord::Item::VectorImage:
    case FrameRecord::Item::Raster:
      // as in onImage()
      if (m_targetFailed || m_hiddenMaskLevel > 0) break;
      if (item.m_kind == FrameRecord::Item::Raster)
        putRaster(item.m_raster, item.m_pos);
      else
        onVectorImage(item.m_image.getPointer(), item.m_player);
      break;
    }
  }
}

//-----------------------------------------------------------------------------

int RasterPainter::getNodesCount() { return m_nodes.size(); }

//-----------------------------------------------------------------------------

void RasterPainter::clearNodes() { m_nodes.clear(); }

//-----------------------------------------------------------------------------


//-----------------------------------------------------------------------------

/*! Make frame visualization.
\n If onion-skin is active, create a new raster with dimension containing
all frame with onion-skin; recall \b TRop::quickPut with argument
each frame with onion-skin and new raster. If onion-skin is not active
recall \b TRop::quickPut with argument current frame and new raster.
*/

namespace {
// one per thread, freed when the thread ends (a QThreadStorage until step
// 17d of doc/nexttoonz_core_noqt.md)
thread_local std::unique_ptr<std::vector<char>> threadBuffer;

// Puts on \p dn, in \p only, what TRop::quickPut() has put on an empty raster:
// as if it had put it here (FramePart::m_canBeLayer)
void putLayer(const TRaster32P &dn, const TRaster32P &layer,
              const TRect &only) {
  for (int y = only.y0; y <= only.y1; ++y) {
    const TPixel32 *up = layer->pixels(y) + only.x0;
    TPixel32 *pix      = dn->pixels(y) + only.x0;
    TPixel32 *end      = pix + only.getLx();
    for (; pix < end; ++pix, ++up)
      if (up->m == 255)
        *pix = *up;
      else if (up->m != 0 || up->r != 0 || up->g != 0 || up->b != 0)
        *pix = quickOverPix(*pix, *up);
  }
}
}  // namespace

void RasterPainter::flushRasterImages() {
  if (m_frozen) {
    freezeNodes();
    return;
  }
  if (m_range) {
    flushRange();
    return;
  }
  if (m_nodes.empty()) return;

  // Build nodes bbox union
  double delta = sqrt(fabs(m_nodes[0].m_aff.det()));
  TRectD bbox  = m_nodes[0].m_bbox.enlarge(delta);

  const int nodesCount = m_nodes.size();
  for (int i = 1; i < nodesCount; ++i) {
    delta = sqrt(fabs(m_nodes[i].m_aff.det()));
    bbox += m_nodes[i].m_bbox.enlarge(delta);
  }

  TRect rect(tfloor(bbox.x0), tfloor(bbox.y0), tceil(bbox.x1), tceil(bbox.y1));
  rect = rect * TRect(0, 0, m_dim.lx - 1, m_dim.ly - 1);

  int lx = rect.getLx(), ly = rect.getLy();
  TDimension dim(lx, ly);

  // this is needed since a stop motion live view doesn't register
  // as a node correctly there is probably a better way to do this.
  if (rect.getLx() == 0 && lx == 0) {
    rect = m_clipRect;
    dim  = m_dim;
  }

  // Build a raster buffer of sufficient size to hold said union.
  // The buffer is per-thread cached in order to improve the rendering speed.
  if (!threadBuffer) threadBuffer.reset(new std::vector<char>());

  int size = dim.lx * dim.ly * sizeof(TPixel32);

  std::vector<char> *vbuff = threadBuffer.get();
  if (size > (int)vbuff->size()) vbuff->resize(size);

  TRaster32P ras(dim.lx, dim.ly, dim.lx, (TPixel32 *)&(*vbuff)[0]);
  TRaster32P ras2;

  if (m_vs.m_colorMask != 0) {
    ras2 = TRaster32P(ras->getSize());
    ras->clear();
  } else
    ras2 = ras;

  // Clear the buffer - it will hold all the stacked nodes content to be overed
  // on top of the OpenGL buffer through a glDrawPixel()
  ras->lock();
  ras->clear();  // ras is typically reused and we need it transparent first

  TRect r                 = rect - rect.getP00();
  TRaster32P viewedRaster = ras->extract(r);

  const int current = stackNodes(viewedRaster, rect.getP00(), nullptr);

  if (m_vs.m_colorMask != 0) {
    TRop::setChannel(ras, ras, m_vs.m_colorMask, false);
    TRop::quickPut(ras2, ras, TAffine());
  }

  // Now, output the raster buffer, which is premultiplied, on top of the
  // raster or of the OpenGL buffer: its bottom left corner at rect's
  bool isPut = false;
  if (m_record)
    m_record->addRaster(ras2, rect.getP00());
  else
    isPut = putRaster(ras2, rect.getP00());
  ras->unlock();

  if (isPut && !m_target && m_vs.m_showBBox && current > -1)
    rasterPainterGl()->drawBBox(m_nodes[current].m_aff,
                                m_nodes[current].m_raster->getSize());

  m_nodes.clear();
}

//-----------------------------------------------------------------------------

int RasterPainter::stackNodes(const TRaster32P &viewedRaster, const TPoint &pos,
                              const TRect *only) {
  const int nodesCount = m_nodes.size();
  int current          = -1;

  // Retrieve preferences-related data
  int tc    = m_checkFlags ? ToonzCheck::instance()->getChecks() : 0;
  int index = ToonzCheck::instance()->getColorIndex();

  TPixel32 frontOnionColor, backOnionColor;
  bool onionInksOnly;

  Preferences::instance()->getOnionData(frontOnionColor, backOnionColor,
                                        onionInksOnly);

  // Stack every node on top of the raster buffer
  for (int i = 0; i < nodesCount; ++i) {
    if (m_nodes[i].m_isCurrentColumn) current = i;

    if (m_range && m_range->m_layers) {
      const auto layer = m_range->m_layers->find(m_nodes[i].m_part);
      if (layer != m_range->m_layers->end()) {
        putLayer(viewedRaster, layer->second, *only);
        continue;
      }
    }

    TAffine aff         = TTranslation(-pos.x, -pos.y) * m_nodes[i].m_aff;
    TDimension imageDim = m_nodes[i].m_raster->getSize();
    TPointD offset(0.5, 0.5);
    aff *= TTranslation(offset);  // very quick and very dirty fix: in
                                  // camerastand the images seems shifted of an
                                  // half pixel...it's a quickput approximation?

    TPixel32 colorscale = TPixel32(0, 0, 0, m_nodes[i].m_alpha);
    int inksOnly;

    if (m_nodes[i].m_onionMode != Node::eOnionSkinNone) {
      inksOnly = onionInksOnly;

      if (m_nodes[i].m_onionMode == Node::eOnionSkinFront)
        colorscale = TPixel32(frontOnionColor.r, frontOnionColor.g,
                              frontOnionColor.b, m_nodes[i].m_alpha);
      else if (m_nodes[i].m_onionMode == Node::eOnionSkinBack)
        colorscale = TPixel32(backOnionColor.r, backOnionColor.g,
                              backOnionColor.b, m_nodes[i].m_alpha);
    } else {
      if (m_nodes[i].m_filterColor != TPixel32::Black) {
        colorscale   = m_nodes[i].m_filterColor;
        colorscale.m = (typename TPixel32::Channel)((int)colorscale.m *
                                                    (int)m_nodes[i].m_alpha /
                                                    TPixel32::maxChannelValue);
      }
      inksOnly = tc & ToonzCheck::eInksOnly;
    }

    if (TRaster32P src32 = m_nodes[i].m_raster)
      TRop::quickPut(viewedRaster, src32, aff, colorscale,
                     m_nodes[i].m_doPremultiply, m_nodes[i].m_whiteTransp,
                     m_nodes[i].m_isFirstColumn, m_doRasterDarkenBlendedView,
                     only);
    else if (TRasterGR8P srcGr8 = m_nodes[i].m_raster)
      TRop::quickPut(viewedRaster, srcGr8, aff, colorscale, false, false, false,
                     false, only);
    else if (TRasterCM32P srcCm = m_nodes[i].m_raster) {
      assert(m_nodes[i].m_palette);
      int oldframe = m_nodes[i].m_palette->getFrame();
      m_nodes[i].m_palette->setFrame(m_nodes[i].m_frame);

      TPaletteP plt;
      int gapCheckIndex = -1;
      TRasterCM32P aux;
      if ((tc & ToonzCheck::eGap || tc & ToonzCheck::eAutoclose) &&
          m_nodes[i].m_isCurrentColumn) {
        aux           = srcCm->clone();
        srcCm         = Preferences::instance()->getFillOnlySavebox()
                            ? (TRasterCM32P)aux->extract(m_nodes[i].m_savebox)
                            : aux;
        plt           = m_nodes[i].m_palette->clone();
        gapCheckIndex = plt->addStyle(TPixel::Magenta);
        if (srcCm && srcCm->getLx() > 0 && srcCm->getLy() > 0) {
          if (tc & ToonzCheck::eGap)
            AreaFiller(srcCm).rectFastFill(m_nodes[i].m_savebox, 1);
        }
        if (tc & ToonzCheck::eAutoclose &&
            m_nodes[i].m_onionMode == Node::eOnionSkinNone) {
          auto autocloseSettings =
              ToonzCheck::instance()->getAutocloseSettings();
          std::set<int> autoPaints;
          if (autocloseSettings.m_ignoreAPInks) {
            for (int styleIdx = 0; styleIdx < plt->getStyleCount(); ++styleIdx)
              if (plt->getStyle(styleIdx)->getFlags() != 0)
                autoPaints.insert(styleIdx);
          }
          TAutocloser ac(srcCm, gapCheckIndex, autocloseSettings,
                         std::move(autoPaints));

          if (srcCm && srcCm->getLx() > 0 && srcCm->getLy() > 0) {
            bool hasContent = false;
            srcCm->lock();
            TPixelCM32 *pix = srcCm->pixels();
            TPixelCM32 *end = pix + srcCm->getLx() * srcCm->getLy();
            for (; pix < end; ++pix) {
              if (pix->getInk() != 0 || pix->getPaint() != 0) {
                hasContent = true;
                break;
              }
            }
            srcCm->unlock();
            if (hasContent) {
              if (ac.hasSegmentCache(m_currentImageId))
                ac.draw(ac.getSegmentCache(m_currentImageId));
              else
                ac.exec(m_currentImageId);
            }
          }
          if (tc & ToonzCheck::eGap) {
            int gapFillIndex = plt->addStyle(TPixelRGBM32(244, 186, 148, 0xff));
            plt->getStyle(gapFillIndex)->setFlags(1);
            if (srcCm && srcCm->getLx() > 0 && srcCm->getLy() > 0) {
              AreaFiller(srcCm).rectFastFill(m_nodes[i].m_savebox,
                                             gapFillIndex);
            }
          }
        }
        srcCm = aux;
      } else {
        plt = m_nodes[i].m_palette;
      }

      if (tc == 0 || tc == ToonzCheck::eBlackBg ||
          !m_nodes[i].m_isCurrentColumn) {
        TRop::quickPut(viewedRaster, srcCm, plt, aff, colorscale, inksOnly,
                       only);
      } else {
        TRop::CmappedQuickputSettings settings;

        settings.m_globalColorScale = colorscale;
        settings.m_inksOnly         = inksOnly;
        settings.m_transparencyCheck =
            tc & (ToonzCheck::eTransparency | ToonzCheck::eGap);
        settings.m_blackBgCheck = tc & ToonzCheck::eBlackBg;

        settings.m_inkIndex = m_nodes[i].m_isCurrentColumn ? index : -1;

        settings.m_paintIndex = m_nodes[i].m_isCurrentColumn
                                    ? (tc & ToonzCheck::ePaint ? index : -1)
                                    : -1;

        settings.m_inkCheckEnabled   = (tc & ToonzCheck::eInk) != 0;
        settings.m_ink1CheckEnabled  = (tc & ToonzCheck::eInk1) != 0;
        settings.m_paintCheckEnabled = (tc & ToonzCheck::ePaint) != 0;

        Preferences::instance()->getTranspCheckData(
            settings.m_transpCheckBg, settings.m_transpCheckInk,
            settings.m_transpCheckPaint);

        settings.m_isOnionSkin = m_nodes[i].m_onionMode != Node::eOnionSkinNone;
        settings.m_gapCheckIndex = gapCheckIndex;

        settings.m_inkCheckColor = Preferences::instance()->getInkCheckColor();
        settings.m_ink1CheckColor =
            Preferences::instance()->getInk1CheckColor();
        settings.m_paintCheckColor =
            Preferences::instance()->getPaintCheckColor();

        // ==============================================================
        // Transparency Check: (see helper above)
        // Apply high-tone empty pixel fix
        // When "Inks Only" check is ON, the high-tone modification will not be
        // applied
        // ==============================================================
        TRasterCM32P rasterToUse = srcCm;

        if (settings.m_transparencyCheck && !settings.m_inksOnly) {
          const int threshold = 80;  // Minimum tone for "false" high antialias

          // Clone and adjust high-tone empty pixels
          rasterToUse = srcCm->clone();
          forceHighToneEmptyPixels(rasterToUse, threshold);
        }

        // Final render using original OpenToonz quickPut behavior
        TRop::quickPut(viewedRaster, rasterToUse, plt, aff, settings, only);
        // Temporary clone automatically destroyed when leaving scope
      }

      srcCm = TRasterCM32P();
      plt   = TPaletteP();

      m_nodes[i].m_palette->setFrame(oldframe);
    } else {
      assert(!"Cannot use quickput with this raster combination!");
    }
  }
  return current;
}

//-----------------------------------------------------------------------------

//! stackNodes() for a snapshot: what it works out for each, with no checks
void RasterPainter::freezeNodes() {
  if (m_nodes.empty()) return;
  assert(!m_checkFlags && m_vs.m_colorMask == 0);
  TPixel32 frontOnionColor, backOnionColor;
  bool onionInksOnly;
  Preferences::instance()->getOnionData(frontOnionColor, backOnionColor,
                                        onionInksOnly);
  for (const Node &node : m_nodes) {
    FrozenRaster raster;
    raster.m_raster = node.m_raster;
    raster.m_placed = node.m_placed;
    raster.m_shift  = node.m_shift;
    raster.m_color  = TPixel32(0, 0, 0, node.m_alpha);
    if (node.m_onionMode != Node::eOnionSkinNone) {
      const TPixel32 &c = node.m_onionMode == Node::eOnionSkinFront
                              ? frontOnionColor
                              : backOnionColor;
      raster.m_color    = TPixel32(c.r, c.g, c.b, node.m_alpha);
      raster.m_inksOnly = onionInksOnly;
    } else if (node.m_filterColor != TPixel32::Black) {
      raster.m_color = node.m_filterColor;
      raster.m_color.m =
          (TPixel32::Channel)((int)raster.m_color.m * node.m_alpha /
                              TPixel32::maxChannelValue);
    }
    if ((TRaster32P)node.m_raster) {
      raster.m_doPremultiply = node.m_doPremultiply;
      raster.m_whiteTransp   = node.m_whiteTransp;
      raster.m_isFirstColumn = node.m_isFirstColumn;
      raster.m_isDarkened    = m_doRasterDarkenBlendedView;
    }
    if (node.m_palette) {
      const int frame = node.m_palette->getFrame();
      node.m_palette->setFrame(node.m_frame);
      raster.m_palette = m_frozen->frozen(node.m_palette);
      node.m_palette->setFrame(frame);
    }
    m_frozen->addRaster(raster, node.m_part, node.m_column);
  }
  m_frozen->endRasters();
  m_nodes.clear();
}

//-----------------------------------------------------------------------------

void RasterPainter::keepRasterImages() {
  if (m_nodes.empty()) return;
  assert(m_range && m_vs.m_colorMask == 0);
  const TRaster32P group = m_range->m_group;
  TRect only             = m_range->m_only;
  group->lock();
  if (!m_range->m_isGroupOpen)
    TParallel::forRows(
        only.y0, only.y1 + 1, only.getLx(), [&](int from, int to) {
          group->extract(only.x0, from, only.x1, to - 1)->clear();
        });
  stackNodes(group, TPoint(), &only);
  group->unlock();
  m_range->m_isGroupOpen = true;
  m_nodes.clear();
}

//! flushRasterImages(), of what setRange() says only. The buffer is as large
//! as the target there too: a raster node's box is the whole view.
void RasterPainter::flushRange() {
  keepRasterImages();
  if (!m_range->m_isGroupOpen) return;
  m_range->m_isGroupOpen = false;
  if (m_targetFailed) return;
  TRect only = m_range->m_only;
  TRop::over(m_target->extract(only), m_range->m_group->extract(only));
}

//-----------------------------------------------------------------------------
static void buildAutocloseImage(
    TVectorImage *vaux, TVectorImage *vi,
    const std::vector<std::pair<int, double>> &startPoints,
    const std::vector<std::pair<int, double>> &endPoints) {
  for (UINT i = 0; i < startPoints.size(); i++) {
    TThickPoint p1 = vi->getStroke(startPoints[i].first)
                         ->getThickPoint(startPoints[i].second);
    TThickPoint p2 =
        vi->getStroke(endPoints[i].first)->getThickPoint(endPoints[i].second);
    std::vector<TThickPoint> points(3);
    points[0]       = p1;
    points[1]       = 0.5 * (p1 + p2);
    points[2]       = p2;
    points[0].thick = points[1].thick = points[2].thick = 0.0;
    TStroke *auxStroke                                  = new TStroke(points);
    auxStroke->setStyle(2);
    vaux->addStroke(auxStroke);
  }
}

static void noteVectorImage(FrameParts &parts, const TCanvasIRect &area,
                            const TVectorImage *vi, const TVectorRenderData &rd,
                            const Player &player) {
  const auto look = parts.lookOf(*rd.m_palette);
  const FramePart *before =
      parts.m_palette == rd.m_palette && vi != parts.m_image
          ? parts.before(player, vi)
          : nullptr;
  if (before && before->m_madeWith && before->m_madeWith->isWhereWith(*look)) {
    // only colours: the outlines, which take long, are where they were
    FramePart part   = *before;
    part.m_shownWith = look;
    parts.m_parts.push_back(std::move(part));
    return;
  }
  FramePart part;
  part.m_image  = vi;
  part.m_player = FrameParts::key(player);
  if (tcanvasCanDraw(rd, vi)) {
    TCanvasTrace trace(area);
    std::size_t count = 0;
    tcanvasDraw(trace, rd, vi, [&](int style) {
      TCanvasIRect where;
      for (; count < trace.calls().size(); ++count)
        where = uniteRects(where, trace.calls()[count].where);
      TCanvasIRect &all = part.m_styles[style];
      // (an edge may be drawn otherwise for a colour that is not opaque)
      if (!where.isEmpty())
        all = uniteRects(all, TCanvasIRect(where.x0 - 2, where.y0 - 2,
                                           where.x1 + 2, where.y1 + 2));
    });
    part.m_calls    = trace.takeCalls();
    part.m_madeWith = part.m_shownWith = look;
  }
  parts.m_parts.push_back(std::move(part));
}

static TEnv::DoubleVar AutocloseFactor("InknpaintAutocloseFactor", 4.0);

//! On \p target instead of the current OpenGL context, if there is one;
//! sets \p failed if it cannot be drawn there.
static void drawAutocloses(TVectorImage *vi, TVectorRenderData &rd,
                           const TRaster32P &target = TRaster32P(),
                           bool *failed = nullptr) {
  static TPalette *plt = 0;
  if (!plt) {
    plt = new TPalette();
    plt->addStyle(TPixel::Magenta);
  }

  std::vector<std::pair<int, double>> startPoints, endPoints;
  getClosingPoints(vi->getBBox(), AutocloseFactor, vi, startPoints, endPoints);
  TVectorImage *vaux = new TVectorImage();

  rd.m_palette = plt;
  buildAutocloseImage(vaux, vi, startPoints, endPoints);
  // temporarily disable fill check, to preserve the gap indicator color
  bool tCheckEnabledOriginal = rd.m_tcheckEnabled;
  rd.m_tcheckEnabled         = false;
  // draw (with no target the painter has OpenGL)
  if (!target)
    rasterPainterGl()->drawVectorImage(rd, vaux, false, nullptr);
  else if (!TVectorRasterizer::draw(target, vaux, rd))
    *failed = true;
  // restore original value
  rd.m_tcheckEnabled = tCheckEnabledOriginal;
  delete vaux;
}

//-----------------------------------------------------------------------------

/*! Take image from \b Stage::Player \b data and recall the right method for
this kind of image, for vector image recall \b onVectorImage(),for raster
image recall \b onRasterImage() for toonz image    recall \b onToonzImage().
*/
void RasterPainter::onImage(const Stage::Player &player) {
  if (m_singleColumnEnabled && !player.m_isCurrentColumn) return;
  if (m_targetFailed) return;
  if (m_hiddenMaskLevel > 0) return;  // a mask's shape, not drawn

  const RasterPainterGl *gl = rasterPainterGl();
  if (!m_target && !gl && !m_record) {
    cannotDraw(WithoutOpenGl::NoContext);  // nowhere to draw
    return;
  }

  if (m_look) {
    // each layer in its own plane
    m_viewAff = m_look->plane(player.m_z);
    TRectD layer;
    if (!Stage::plasticDeformedObject(player, m_vs.m_plasticVisualSettings) &&
        (player.m_onionSkinDistance == c_noOnionSkin ||
         player.m_onionSkinDistance == 0) &&
        layerBBox(player, layer)) {
      flushRasterImages();
      onTarget([&](TCanvas &canvas) {
        canvas.concat(toCanvas(m_viewAff));
        Viewer3D::drawLayerShadow(canvas, layer, m_look->phi);
      });
    }
  }

  // Attempt Plastic-deformed drawing
  // For now generating icons of plastic-deformed image causes crash as
  // QOffscreenSurface is created outside the gui thread.
  // As a quick workaround, ignore the deformation if this is called from
  // non-gui thread (i.e. icon generator thread)
  // 12/1/2018 Now the scene icon is rendered without deformation either
  // since it causes unknown error with opengl contexts..
  TStageObject *obj =
      ::plasticDeformedObj(player, m_vs.m_plasticVisualSettings);
  // (The scene icon is asked about first. Whether this is the interface's
  // thread was a comparison with qGuiApp's until step 17.1d; without
  // OpenGL it is never.)
  if (obj && !m_vs.m_forSceneIcon && m_target) {
    if (!nextPart()) return;
    flushRasterImages();
    bool isKept = true;
    if (!onTarget([&](TCanvas &canvas) {
          isKept = StageMesh::drawDeformed(canvas, obj, player, m_viewAff,
                                           m_textures, m_textureSet);
        }))
      cannotDraw(WithoutOpenGl::Plastic);
    else if (m_frozen && !isKept)
      m_frozen->setShared(player.m_ancestorColumnIndex);
  } else if (obj && !m_vs.m_forSceneIcon && gl && gl->canDrawPlasticHere()) {
    flushRasterImages();
    gl->drawPlasticDeformedImage(obj, player, m_vs, m_viewAff);
  } else {
    // Common image draw
    const TImageP &img = player.image();
    if (m_parts && m_parts->takeOver(player, img.getPointer())) return;

    if (TVectorImageP vi = img)
      onVectorImage(vi.getPointer(), player);
    else if (TRasterImageP ri = img)
      onRasterImage(ri.getPointer(), player);
    else if (TToonzImageP ti = img)
      onToonzImage(ti.getPointer(), player);
    else if (TMeshImageP mi = img) {
      if (m_target || m_record) {
        // drawMeshImage() draws nothing unless one of these is on
        const PlasticVisualSettings &pvs = m_vs.m_plasticVisualSettings;
        if (!pvs.m_drawMeshesWireframe && !pvs.m_drawSO && !pvs.m_drawRigidity)
          return;
        if (!nextPart()) return;
        flushRasterImages();
        if (m_record || !onTarget([&](TCanvas &canvas) {
              StageMesh::draw(canvas, mi.getPointer(), player, m_vs, m_viewAff);
            }))
          cannotDraw(WithoutOpenGl::Mesh);
        return;
      }
      flushRasterImages();
      gl->drawMeshImage(mi.getPointer(), player, m_vs, m_viewAff);
    }
  }
}

//-----------------------------------------------------------------------------

bool RasterPainter::nextPart() {
  const int part = m_partCount++;
  return !m_range || (m_range->m_from <= part &&
                      (m_range->m_to < 0 || part < m_range->m_to));
}

//-----------------------------------------------------------------------------

void RasterPainter::noteNode(const Node &node, const TImage *image,
                             const Stage::Player &player) {
  FramePart part;
  part.m_kind   = FramePart::Pixels;
  part.m_aff    = node.m_aff;
  part.m_size   = node.m_raster->getSize();
  part.m_image  = image;
  part.m_player = FrameParts::key(player);

  // Everything stackNodes() looks at but the pixels, with no checks on
  const int how[]    = {node.m_alpha,
                        node.m_onionMode,
                        node.m_isFirstColumn,
                        node.m_doPremultiply,
                        node.m_whiteTransp,
                        node.m_filterColor.r,
                        node.m_filterColor.g,
                        node.m_filterColor.b,
                        node.m_filterColor.m,
                        part.m_size.lx,
                        part.m_size.ly,
                        node.m_raster->getPixelSize(),
                        m_doRasterDarkenBlendedView};
  part.m_how         = canvasHash(how, sizeof how);
  const double aff[] = {node.m_aff.a11, node.m_aff.a12, node.m_aff.a13,
                        node.m_aff.a21, node.m_aff.a22, node.m_aff.a23};
  part.m_how         = canvasHash(aff, sizeof aff, part.m_how);
  if (node.m_onionMode != Node::eOnionSkinNone) {
    TPixel32 onion[2];
    bool inksOnly;
    Preferences::instance()->getOnionData(onion[0], onion[1], inksOnly);
    part.m_how = canvasHash(onion, sizeof onion, part.m_how + inksOnly);
  }
  if (TPalette *palette = node.m_palette) {
    const int frame = palette->getFrame();
    palette->setFrame(node.m_frame);
    std::vector<TPixel32> colors(palette->getStyleCount());
    for (int i = 0; i < (int)colors.size(); ++i)
      colors[i] = palette->getStyle(i)->getAverageColor();
    palette->setFrame(frame);
    part.m_how =
        canvasHash(colors.data(), colors.size() * sizeof(TPixel32), part.m_how);
  }
  part.m_canBeLayer = !m_doRasterDarkenBlendedView &&
                      ((TRasterCM32P)node.m_raster ||
                       ((TRaster32P)node.m_raster && !node.m_doPremultiply));

  // and the pixels: where they may be others, the rest as before
  TRect look(node.m_raster->getBounds());
  const FramePart *before = m_parts->before(player, image);
  const bool isLike =
      before && before->m_kind == part.m_kind && before->m_size == part.m_size;
  if (isLike && m_parts->m_palette && image != m_parts->m_image) {
    // its colours are in m_how
    part.m_tiles = before->m_tiles;
    m_parts->m_parts.push_back(std::move(part));
    return;
  }
  if (isLike && !m_parts->m_where.isEmpty() && FrameParts::isWorkedOn(player) &&
      fabs(node.m_aff.det()) > 1e-6) {
    part.m_tiles           = before->m_tiles;
    const TCanvasIRect &at = m_parts->m_where;
    const TRectD box =
        (node.m_aff.inv() * TRectD(at.x0, at.y0, at.x1, at.y1)).enlarge(2);
    look = look *
           TRect(tfloor(box.x0), tfloor(box.y0), tceil(box.x1), tceil(box.y1));
  }
  part.setPixels(node.m_raster, look);
  m_parts->m_parts.push_back(std::move(part));
}

//-----------------------------------------------------------------------------
/*! View a vector cell images.
\n	If onion-skin is active compute \b TOnionFader value.
Create and boot a \b TVectorRenderData and recall \b tglDraw().
*/
void RasterPainter::onVectorImage(TVectorImage *vi,
                                  const Stage::Player &player) {
  if (!nextPart()) return;
  flushRasterImages();

  // When loaded, vectorimages needs to have regions recomputed, but doing
  // that while loading them is quite slow (think about loading whole
  // scenes!..). They are recomputed the first time they are selected and
  // shown on screen...except when playing back, to avoid slowness!

  // (Daniele) This function should *NOT* be responsible of that.
  //           It's the *image itself* that should recalculate or initialize
  //           said data
  //           if queried about it and turns out it's not available...

  if (!player.m_isPlaying && player.m_isCurrentColumn)
    vi->recomputeRegionsIfNeeded();

  if (m_record) {
    m_record->addVectorImage(vi, player);
    return;
  }

  const Preferences &prefs = *Preferences::instance();

  TColorFunction *cf = 0, *guidedCf = 0;
  TPalette *vPalette = vi->getPalette();
  TPixel32 bgColor   = TPixel32::White;

  int tc        = (m_checkFlags && player.m_isCurrentColumn)
                      ? ToonzCheck::instance()->getChecks()
                      : 0;
  bool inksOnly = tc & ToonzCheck::eInksOnly;

  int oldFrame = vPalette->getFrame();
  vPalette->setFrame(player.m_frame);

  if (player.m_onionSkinDistance != c_noOnionSkin) {
    TPixel32 frontOnionColor, backOnionColor;

    if (player.m_onionSkinDistance != 0 &&
        (!player.m_isShiftAndTraceEnabled ||
         Preferences::instance()->areOnionColorsUsedForShiftAndTraceGhosts())) {
      prefs.getOnionData(frontOnionColor, backOnionColor, inksOnly);
      bgColor =
          (player.m_onionSkinDistance < 0) ? backOnionColor : frontOnionColor;
    }

    double m[4] = {1.0, 1.0, 1.0, 1.0}, c[4];

    // Weighted addition to RGB and matte multiplication
    m[3] = getOnionSkinOpacity(player);
    c[0] = (1.0 - m[3]) * bgColor.r, c[1] = (1.0 - m[3]) * bgColor.g,
    c[2] = (1.0 - m[3]) * bgColor.b;
    c[3] = 0.0;

    cf = new TGenericColorFunction(m, c);
  } else if (player.m_filterColor != TPixel::Black) {
    TPixel32 colorScale = player.m_filterColor;
    colorScale.m        = player.m_opacity;
    cf                  = new TColumnColorFilterFunction(colorScale);
  } else if (player.m_opacity < 255)
    cf = new TTranspFader(player.m_opacity / 255.0);

  TVectorRenderData rd(m_viewAff * player.m_placement, TRect(), vPalette, cf,
                       true  // alpha enabled
  );

  rd.m_drawRegions           = !inksOnly;
  rd.m_inkCheckEnabled       = tc & ToonzCheck::eInk;
  rd.m_ink1CheckEnabled      = tc & ToonzCheck::eInk1;
  rd.m_paintCheckEnabled     = tc & ToonzCheck::ePaint;
  rd.m_blackBgEnabled        = tc & ToonzCheck::eBlackBg;
  rd.m_colorCheckIndex       = ToonzCheck::instance()->getColorIndex();
  rd.m_paintIndex            = ToonzCheck::instance()->getColorIndex();
  rd.m_inkCheckColor         = Preferences::instance()->getInkCheckColor();
  rd.m_ink1CheckColor        = Preferences::instance()->getInk1CheckColor();
  rd.m_paintCheckColor       = Preferences::instance()->getPaintCheckColor();
  rd.m_show0ThickStrokes     = prefs.getShow0ThickLines();
  rd.m_regionAntialias       = prefs.getRegionAntialias();
  rd.m_animatedGuidedDrawing = prefs.getAnimatedGuidedDrawing();
  if (player.m_onionSkinDistance != 0 &&
      (player.m_isCurrentColumn || player.m_isCurrentXsheetLevel)) {
    if (player.m_isGuidedDrawingEnabled == 3         // show guides on all
        || (player.m_isGuidedDrawingEnabled == 1 &&  // show guides on closest
            (player.m_onionSkinDistance == player.m_firstBackOnionSkin ||
             player.m_onionSkinDistance == player.m_firstFrontOnionSkin)) ||
        (player.m_isGuidedDrawingEnabled == 2 &&  // show guides on farthest
         (player.m_onionSkinDistance == player.m_onionSkinBackSize ||
          player.m_onionSkinDistance == player.m_onionSkinFrontSize)) ||
        (player.m_isEditingLevel &&  // fix for level editing mode sending
                                     // extra players
         player.m_isGuidedDrawingEnabled == 2 &&
         player.m_onionSkinDistance == player.m_lastBackVisibleSkin)) {
      rd.m_showGuidedDrawing = player.m_isGuidedDrawingEnabled > 0;
      int currentStrokeCount = 0;
      int totalStrokes       = vi->getStrokeCount();
      TXshSimpleLevel *sl    = player.m_sl;

      if (sl) {
        TImageP image          = sl->getFrame(player.m_currentFrameId, false);
        TVectorImageP vecImage = image;
        if (vecImage) currentStrokeCount = vecImage->getStrokeCount();
        if (currentStrokeCount < 0) currentStrokeCount = 0;
        if (player.m_guidedFrontStroke != -1 &&
            (player.m_onionSkinDistance == player.m_onionSkinFrontSize ||
             player.m_onionSkinDistance == player.m_firstFrontOnionSkin))
          rd.m_indexToHighlight = player.m_guidedFrontStroke;
        else if (player.m_guidedBackStroke != -1 &&
                 (player.m_onionSkinDistance == player.m_onionSkinBackSize ||
                  player.m_onionSkinDistance == player.m_firstBackOnionSkin))
          rd.m_indexToHighlight = player.m_guidedBackStroke;
        else if (currentStrokeCount < totalStrokes)
          rd.m_indexToHighlight = currentStrokeCount;

        double guidedM[4] = {1.0, 1.0, 1.0, 1.0}, guidedC[4];
        TPixel32 bgColor  = TPixel32::Blue;
        guidedM[3] = getOnionSkinOpacity(player);

        guidedC[0] = (1.0 - guidedM[3]) * bgColor.r,
        guidedC[1] = (1.0 - guidedM[3]) * bgColor.g,
        guidedC[2] = (1.0 - guidedM[3]) * bgColor.b;
        guidedC[3] = 0.0;

        guidedCf      = new TGenericColorFunction(guidedM, guidedC);
        rd.m_guidedCf = guidedCf;
      }
    }
  }

  if (tc & (ToonzCheck::eTransparency | ToonzCheck::eGap)) {
    TPixel dummy;
    rd.m_tcheckEnabled = true;

    if (rd.m_blackBgEnabled)
      prefs.getTranspCheckData(rd.m_tCheckInk, dummy, rd.m_tCheckPaint);
    else
      prefs.getTranspCheckData(dummy, rd.m_tCheckInk, rd.m_tCheckPaint);
  }

  const RasterPainterGl *gl = rasterPainterGl();
  if (!m_target && !gl) {
    cannotDraw(WithoutOpenGl::NoContext);
    vPalette->setFrame(oldFrame);
    delete cf;
    delete guidedCf;
    return;
  }

  if (m_target && (m_vs.m_colorMask != 0 || rd.m_showGuidedDrawing)) {
    // Neither can be drawn on a raster: left out when the painter goes on
    if (!cannotDraw(m_vs.m_colorMask != 0 ? WithoutOpenGl::ColorMask
                                          : WithoutOpenGl::GuidedDrawing)) {
      vPalette->setFrame(oldFrame);
      delete cf;
      delete guidedCf;
      return;
    }
    if (rd.m_showGuidedDrawing) {
      m_missing |= WithoutOpenGl::GuidedDrawing;
      rd.m_showGuidedDrawing = false;
    }
    if (m_vs.m_colorMask != 0) m_missing |= WithoutOpenGl::ColorMask;
  }

  if (m_vs.m_colorMask != 0 && !m_target) gl->setColorMask(m_vs.m_colorMask);
  TVectorImageP viDelete;
  if (tc & ToonzCheck::eGap) {
    viDelete = vi->clone();
    vi       = viDelete.getPointer();
    vi->selectFill(vi->getBBox(), 0, 1, true, true, false);
  }

  TStroke *guidedStroke = 0;
  if (m_target) {
    // The context's origin is the raster's centre
    rd.m_aff          = TTranslation(m_origin) * rd.m_aff;
    const TRect *only = m_range ? &m_range->m_only : nullptr;
    if (m_parts) noteVectorImage(*m_parts, m_area, vi, rd, player);
    const bool canDraw = !(m_parts || m_frozen) || tcanvasCanDraw(rd, vi);
    if (m_frozen && canDraw)
      m_frozen->addCalls([&](TCanvas &canvas) { tcanvasDraw(canvas, rd, vi); },
                         m_partCount - 1);
    if (m_parts || m_frozen ? !canDraw
                            : !TVectorRasterizer::draw(m_target, vi, rd, only))
      cannotDraw(WithoutOpenGl::VectorStyle);
    else if (tc & ToonzCheck::eAutoclose) {
      bool failed = false;
      drawAutocloses(vi, rd, m_target, &failed);
      if (failed) cannotDraw(WithoutOpenGl::Autoclose);
    }
  } else {
    gl->drawVectorImage(rd, vi, m_maskLevel > 0, &guidedStroke);

    if (tc & ToonzCheck::eAutoclose) drawAutocloses(vi, rd);

    gl->setColorMask(0);
  }
  vPalette->setFrame(oldFrame);

  delete cf;
  delete guidedCf;

  if (guidedStroke) m_guidedStrokes.push_back(guidedStroke);
}

//-----------------------------------------------------

/*! Create a \b Node and put it in \b m_nodes.
 */
void RasterPainter::onRasterImage(TRasterImage *ri,
                                  const Stage::Player &player) {
  TRasterP r = ri->getRaster();

  TAffine aff;
  aff = m_viewAff * player.m_placement * player.m_dpiAff;

  const TAffine placed = aff;
  const TPointD shift =
      -r->getCenterD() + convert(ri->getOffset());  // this offset is !=0 only
                                                    // if in cleanup camera
                                                    // test mode
  aff = TTranslation(m_origin) * aff * TTranslation(shift);

  TRectD bbox = TRectD(0, 0, m_dim.lx, m_dim.ly);
  bbox *= convert(m_clipRect);
  if (bbox.isEmpty()) return;
  const int part = m_partCount;
  if (!nextPart()) return;

  int alpha                 = 255;
  Node::OnionMode onionMode = Node::eOnionSkinNone;
  if (player.m_onionSkinDistance != c_noOnionSkin) {
    // GetOnionSkinFade is good for vector while raster works the opposite way
    // 1 opaque -> 0 completely transparent
    // So I invert the result of the function, being careful about case 0
    // (where the value 0.9 was carved)
    double onionSkinOpacity = getOnionSkinOpacity(player);
    alpha = tcrop(tround(onionSkinOpacity * 255.0), 0, 255);
    if (player.m_isShiftAndTraceEnabled &&
        !Preferences::instance()->areOnionColorsUsedForShiftAndTraceGhosts())
      onionMode = Node::eOnionSkinNone;
    else {
      onionMode =
          (player.m_onionSkinDistance > 0)
              ? Node::eOnionSkinFront
              : ((player.m_onionSkinDistance < 0) ? Node::eOnionSkinBack
                                                  : Node::eOnionSkinNone);
    }
  } else if (player.m_opacity < 255)
    alpha = player.m_opacity;
  TXshSimpleLevel *sl = player.m_sl;
  bool doPremultiply  = false;
  bool whiteTransp    = false;
  if (sl) {
    LevelProperties *levelProp = sl->getProperties();
    if (levelProp->doPremultiply())
      doPremultiply = true;
    else if (levelProp->whiteTransp())
      whiteTransp = true;
  }

  bool ignoreAlpha =
      (Preferences::instance()->isIgnoreAlphaonColumn1Enabled() &&
       player.m_column == 0 &&
       isSubsheetChainOnColumn0(sl->getScene()->getTopXsheet(), player.m_xsh,
                                player.m_frame));

  Node node(r, 0, alpha, aff, ri->getSavebox(), bbox, player.m_frame,
            player.m_isCurrentColumn, onionMode, doPremultiply, whiteTransp,
            ignoreAlpha, player.m_filterColor);
  node.m_part   = part;
  node.m_placed = placed;
  node.m_shift  = shift;
  node.m_column = player.m_ancestorColumnIndex;
  if (m_parts)
    noteNode(node, ri, player);
  else
    m_nodes.push_back(node);
}

//-----------------------------------------------------------------------------
/*! Create a \b Node and put it in \b m_nodes.
 */
void RasterPainter::onToonzImage(TToonzImage *ti, const Stage::Player &player) {
  TRasterCM32P r = ti->getRaster();
  if (!ti->getPalette()) return;

  TAffine aff = m_viewAff * player.m_placement * player.m_dpiAff;

  const TAffine placed = aff;
  const TPointD shift  = -r->getCenterD();
  aff                  = TTranslation(m_origin) * aff * TTranslation(shift);

  TRectD bbox = TRectD(0, 0, m_dim.lx, m_dim.ly);
  bbox *= convert(m_clipRect);
  if (bbox.isEmpty()) return;
  const int part = m_partCount;
  if (!nextPart()) return;

  int alpha                 = 255;
  Node::OnionMode onionMode = Node::eOnionSkinNone;
  if (player.m_onionSkinDistance != c_noOnionSkin) {
    // GetOnionSkinFade is good for the vector while the raster works at the
    //    Opposite 1 opaque -> 0 completely transparent
    //    I therefore reverse the result of the function by being attentive to
    //    case 0
    //    (where the value 0.9 was carved)
    double onionSkinOpacity = getOnionSkinOpacity(player);
    alpha = tcrop(tround(onionSkinOpacity * 255.0), 0, 255);

    if (player.m_isShiftAndTraceEnabled &&
        !Preferences::instance()->areOnionColorsUsedForShiftAndTraceGhosts())
      onionMode = Node::eOnionSkinNone;
    else {
      onionMode =
          (player.m_onionSkinDistance > 0)
              ? Node::eOnionSkinFront
              : ((player.m_onionSkinDistance < 0) ? Node::eOnionSkinBack
                                                  : Node::eOnionSkinNone);
    }

  } else if (player.m_opacity < 255)
    alpha = player.m_opacity;

  Node node(r, ti->getPalette(), alpha, aff, ti->getSavebox(), bbox,
            player.m_frame, player.m_isCurrentColumn, onionMode, false, false,
            false, player.m_filterColor);
  node.m_part   = part;
  node.m_placed = placed;
  node.m_shift  = shift;
  node.m_column = player.m_ancestorColumnIndex;
  if (m_parts)
    noteNode(node, ti, player);
  else
    m_nodes.push_back(node);
}

//**********************************************************************************************
//    Plastic functions  implementation
//**********************************************************************************************

namespace {

TStageObject *plasticDeformedObj(const Stage::Player &player,
                                 const PlasticVisualSettings &pvs) {
  struct locals {
    static inline bool isDeformableMeshColumn(
        TXshColumn *column, const PlasticVisualSettings &pvs) {
      return (column->getColumnType() == TXshColumn::eMeshType) &&
             (pvs.m_showOriginalColumn != column);
    }

    static inline bool isDeformableMeshLevel(TXshSimpleLevel *sl) {
      return sl && (sl->getType() == MESH_XSHLEVEL);
    }
  };  // locals

  if (pvs.m_applyPlasticDeformation && player.m_column >= 0) {
    // Check whether the player's column is a direct stage-schematic child of
    // a mesh object
    TStageObject *playerObj =
        player.m_xsh->getStageObject(TStageObjectId::ColumnId(player.m_column));
    assert(playerObj);

    const TStageObjectId &parentId = playerObj->getParent();
    if (parentId.isColumn() && playerObj->getParentHandle()[0] != 'H') {
      TXshColumn *parentCol = player.m_xsh->getColumn(parentId.getIndex());

      if (locals::isDeformableMeshColumn(parentCol, pvs) &&
          !locals::isDeformableMeshLevel(player.m_sl)) {
        const SkDP &sd = player.m_xsh->getStageObject(parentId)
                             ->getPlasticSkeletonDeformation();

        const TXshCell &parentCell =
            player.m_xsh->getCell(player.m_frame, parentId.getIndex());
        TXshSimpleLevel *parentSl = parentCell.getSimpleLevel();

        if (sd && locals::isDeformableMeshLevel(parentSl)) return playerObj;
      }
    }
  }

  return 0;
}

}  // namespace

//-----------------------------------------------------------------------------

bool Stage::layerBBox(const Player &player, TRectD &bbox) {
  const TImageP image = player.image();
  if (const TVectorImageP vi = image)
    bbox = vi->getBBox();
  else if (const TRasterImageP ri = image) {
    // from the image's coordinates to the level's
    bbox = ri->getBBox();
    bbox -= ri->getRaster()->getCenterD() - convert(ri->getOffset());
  } else if (const TToonzImageP ti = image) {
    bbox = ti->getBBox();
    bbox -= ti->getRaster()->getCenterD();
  } else
    return false;
  bbox = player.m_placement * player.m_dpiAff * bbox;
  return true;
}

//-----------------------------------------------------------------------------

TStageObject *Stage::plasticDeformedObject(const Player &player,
                                           const PlasticVisualSettings &pvs) {
  return ::plasticDeformedObj(player, pvs);
}

//**********************************************************************************************
//    RasterPainter's OpenGL  (step 17.1d)
//**********************************************************************************************

namespace {
std::atomic<const RasterPainterGl *> installedGl{nullptr};
}

const RasterPainterGl *Stage::setRasterPainterGl(const RasterPainterGl *gl) {
  return installedGl.exchange(gl);
}

const RasterPainterGl *Stage::rasterPainterGl() { return installedGl.load(); }
