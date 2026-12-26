#pragma once

// ImagePainter::paintImage() and what the flipbook and the popups' samples
// drew around it, as they were at 8268ecbe8, before step 8 of
// doc/nexttoonz_phase3_canvas.md: to compare with, for no other use. Out of
// toonzglview/imagepainter.cpp, without the way through textures, which
// nothing could switch on, and the switching off of extensions that nothing
// switched on; toonz/imageviewer.cpp, toonzqt/planeviewer.cpp and
// toonz/vectorizerswatch.cpp, with what they read from the widget turned into
// arguments; and without two assertions that a channel is never looked at by
// itself, which the flipbook has buttons for. It goes when the OpenGL canvas goes (question Q6).

#include "tenv.h"
#include "tgl.h"
#include "timagecache.h"
#include "tpalette.h"
#include "trasterimage.h"
#include "trastercm.h"
#include "trop.h"
#include "tropcm.h"
#include "ttoonzimage.h"
#include "tvectorgl.h"
#include "tvectorimage.h"
#include "tvectorrenderdata.h"

#include "toonz/fill.h"
#include "toonz/imagepainter.h"
#include "toonz/preferences.h"
#include "toonz/sceneproperties.h"
#include "toonz/stage.h"
#include "toonz/stage2.h"

#include "tmeshimage.h"

#include "ext/meshutils.h"

#include "drawutil.h"

namespace Old {

using namespace ImagePainter;

//-----------------------------------------------------------------------------

TRasterP keepChannels(const TRasterP &rin, TPalette *palette, UCHAR channel) {
  TRasterP rout;
  if ((TRasterFP)rin) {
    rout = rin->clone();

    TPixelF *pix = (TPixelF *)rout->getRawData();

    int i;
    for (i = 0; i < rout->getLx() * rout->getLy(); i++, pix++) {
      if (!(channel & TRop::RChan)) pix->r = 0.f;
      if (!(channel & TRop::GChan)) pix->g = 0.f;
      if (!(channel & TRop::BChan)) pix->b = 0.f;
    }
  } else {
    rout = TRaster32P(rin->getSize());

    if ((TRasterCM32P)rin)
      TRop::convert(rout, (TRasterCM32P)rin, TPaletteP(palette));
    else
      TRop::copy(rout, rin);

    TPixel32 *pix = (TPixel32 *)rout->getRawData();

    int i;

    for (i = 0; i < rout->getLx() * rout->getLy(); i++, pix++) {
      if (!(channel & TRop::RChan)) pix->r = 0;
      if (!(channel & TRop::GChan)) pix->g = 0;
      if (!(channel & TRop::BChan)) pix->b = 0;
    }
  }
  return rout;
}

//-----------------------------------------------------------------------------

inline void quickput(const TRasterP &rout, const TRasterP &rin,
                     const TPaletteP &palette, const TAffine &aff,
                     bool useChecks) {
  if (TRasterCM32P srcCM32 = rin) {
    if (useChecks) {
      bool inksOnly       = false;
      TPixel32 colorscale = TPixel32(0, 0, 0, 255);
      int tc              = ToonzCheck::instance()->getChecks();
      int index           = ToonzCheck::instance()->getColorIndex();

      if (tc & ToonzCheck::eGap) {
        srcCM32 = srcCM32->clone();
        AreaFiller(srcCM32).rectFill(srcCM32->getBounds(), 1, true, true,
                                     false);
      }

      if (tc == 0 || tc == ToonzCheck::eBlackBg)
        TRop::quickPut(rout, srcCM32, palette, aff, colorscale, inksOnly);
      else {
        TRop::CmappedQuickputSettings settings;
        settings.m_globalColorScale = colorscale;
        settings.m_inksOnly         = inksOnly;
        settings.m_transparencyCheck =
            tc & (ToonzCheck::eTransparency | ToonzCheck::eGap);
        settings.m_blackBgCheck = tc & ToonzCheck::eBlackBg;
        settings.m_inkIndex =
            tc & ToonzCheck::eInk ? index : (tc & ToonzCheck::eInk1 ? 1 : -1);
        settings.m_paintIndex = tc & ToonzCheck::ePaint ? index : -1;
        Preferences::instance()->getTranspCheckData(
            settings.m_transpCheckBg, settings.m_transpCheckInk,
            settings.m_transpCheckPaint);

        settings.m_inkCheckColor = Preferences::instance()->getInkCheckColor();
        settings.m_ink1CheckColor =
            Preferences::instance()->getInk1CheckColor();
        settings.m_paintCheckColor =
            Preferences::instance()->getPaintCheckColor();

        TRop::quickPut(rout, srcCM32, palette, aff, settings);
      }
      srcCM32 = TRasterCM32P();

    } else
      TRop::quickPut(rout, rin, palette, aff);
  } else
    TRop::quickPut(rout, rin, aff);
}

//-----------------------------------------------------------------------------

TPixel32 *getBuffer(const TRect &rect) {
  static std::vector<char> buffer;
  int size = rect.getLx() * rect.getLy() * 4;
  if (size > (int)buffer.size()) buffer.resize(size);
  return (TPixel32 *)&buffer[0];
}

//-----------------------------------------------------------------------------

TRaster32P getCheckBoard(const TRect &rect, const TAffine &aff,
                         TSceneProperties *sprop) {
  double scale = sqrt(fabs(aff.det()));
  TPixel32 col1, col2;
  Preferences::instance()->getChessboardColors(col1, col2);
  TRaster32P ras(rect.getLx(), rect.getLy(), rect.getLx(), getBuffer(rect));
  TRop::checkBoard(ras, col1, col2, TDimensionD(50 * scale, 50 * scale),
                   TPointD(-aff.a13, -aff.a23));
  return ras;
}

//-----------------------------------------------------------------------------

void drawCompareLines(const TDimension &dim, double compareX, double compareY) {
  glPushMatrix();
  glLoadIdentity();

  glColor3d(0.0, 0.0, 0.0);

  glBegin(GL_LINES);
  glVertex2d(dim.lx * compareX - 1, 0);
  glVertex2d(dim.lx * compareX - 1, dim.ly - 1);
  glVertex2d(dim.lx * compareX + 1, 0);
  glVertex2d(dim.lx * compareX + 1, dim.ly - 1);

  glVertex2d(0, dim.ly * compareY - 1);
  glVertex2d(dim.lx - 1, dim.ly * compareY - 1);
  glVertex2d(0, dim.ly * compareY + 1);
  glVertex2d(dim.lx - 1, dim.ly * compareY + 1);
  glEnd();
  glColor3d(1.0, 0.0, 0.0);
  glBegin(GL_LINES);
  glVertex2d(dim.lx * compareX, 0);
  glVertex2d(dim.lx * compareX, dim.ly - 1);

  glVertex2d(0, dim.ly * compareY);
  glVertex2d(dim.lx - 1, dim.ly * compareY);
  glEnd();
  glPopMatrix();
}

//-----------------------------------------------------------------------------

class Painter {
  TDimension m_dim;
  TDimension m_imageSize;
  TAffine m_aff;
  TAffine m_finalAff;

  TPalette *m_palette;
  TRectD m_bbox;
  TRasterP m_raster;
  bool m_drawExternalBG;
  VisualSettings m_vSettings;

public:
  Painter(const TDimension &dim, const TDimension &imageSize,
          const TAffine &viewAff, TPalette *palette,
          const VisualSettings &visualSettings);

  void flushRasterImages(const TRect &loadbox, double compareX, double compareY,
                         bool swapCompared);
  void doFlushRasterImages(const TRasterP &rin, int bg,
                           const TPointD &offs = TPointD());
  void onVectorImage(TVectorImage *vi);
  void onRasterImage(TRasterImage *ri);
  void onToonzImage(TToonzImage *ti);
  void drawBlank();
  TRasterP buildCheckboard(int bg, const TDimension &dim,
                           TRasterP templateRas = TRaster32P());
};

//-----------------------------------------------------------------------------

Painter::Painter(const TDimension &dim, const TDimension &imageSize,
                 const TAffine &viewAff, TPalette *palette,
                 const VisualSettings &visualSettings)
    : m_dim(dim)
    , m_imageSize(imageSize)
    , m_aff(viewAff)
    , m_palette(palette)
    , m_bbox()
    , m_raster()
    , m_vSettings(visualSettings)
//, m_channel(visualSettings.m_colorMask)
//, m_greytones(visualSettings.m_greytones)
//, m_sceneProperties(visualSettings.m_sceneProperties)
//, m_drawExternalBG(visualSettings.m_drawExternalBG)
{}

//-----------------------------------------------------------------------------

void Painter::flushRasterImages(const TRect &loadbox, double compareX,
                                double compareY, bool swapCompare) {
  if (!m_raster) return;
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_DITHER);
  glDisable(GL_LOGIC_OP);
  glDisable(GL_STENCIL_TEST);

  UCHAR m = m_vSettings.m_colorMask;
  bool showBg =
      (m == 0 || (m & TRop::MChan && !m_vSettings.m_greytones &&
                  (m & TRop::RChan || m & TRop::GChan || m & TRop::BChan)));

  int bg = showBg ? m_vSettings.m_bg : 0x40000;

  if (m_vSettings.m_drawExternalBG) {
    if (m_vSettings.m_colorMask != 0) {
      glClearColor(0, 0, 0, 1.0);
      glClear(GL_COLOR_BUFFER_BIT);
    } else {
      TPixel bgColor = Preferences::instance()->getPreviewBgColor();
      glClearColor(bgColor.r / 255.0f, bgColor.g / 255.0f, bgColor.b / 255.0f,
                   1.0);
      glClear(GL_COLOR_BUFFER_BIT);
    }
  }
  UCHAR chan = m_vSettings.m_colorMask;
  if (chan != 0 && !(chan & TRop::MChan) &&
      !(chan != TRop::MChan && chan & TRop::MChan) && !m_vSettings.m_greytones)
    glColorMask((chan & TRop::RChan) ? GL_TRUE : GL_FALSE,
                (chan & TRop::GChan) ? GL_TRUE : GL_FALSE,
                (chan & TRop::BChan) ? GL_TRUE : GL_FALSE, GL_TRUE);

  if (compareX != DefaultCompareValue || compareY != DefaultCompareValue) {
    glEnable(GL_SCISSOR_TEST);
    // draw right/down part of the screen...
    if (swapCompare)
      glScissor(0, 0,
                m_dim.lx * (compareX == DefaultCompareValue ? 1 : compareX),
                m_dim.ly * (compareY == DefaultCompareValue ? 1 : compareY));
    else
      glScissor(m_dim.lx * (compareX == DefaultCompareValue ? 0 : compareX),
                m_dim.ly * (compareY == DefaultCompareValue ? 0 : compareY),
                m_dim.lx, m_dim.ly);
    doFlushRasterImages(m_raster, bg, convert(loadbox.getP00()));

    TImageP refimg =
        TImageCache::instance()->get(std::string("TnzCompareImg"), false);
    if ((TToonzImageP)refimg || (TRasterImageP)refimg) {
      // draw left/up part of the screen...
      TRasterP raux, rref;
      if ((TToonzImageP)refimg) {
        rref      = ((TToonzImageP)refimg)->getCMapped();
        m_palette = refimg->getPalette();
      } else
        rref = ((TRasterImageP)refimg)->getRaster();

      TRect rect = loadbox;
      raux       = loadbox != TRect() ? rref->extract(rect) : rref;

      TPointD cmpOffs = TPointD(
          0.5 * (((m_imageSize.lx == 0) ? m_raster->getLx() : m_imageSize.lx) -
                 rref->getLx()),
          0.5 * (((m_imageSize.ly == 0) ? m_raster->getLy() : m_imageSize.ly) -
                 rref->getLy()));

      if (swapCompare)
        glScissor(m_dim.lx * (compareX == DefaultCompareValue ? 0 : compareX),
                  m_dim.ly * (compareY == DefaultCompareValue ? 0 : compareY),
                  m_dim.lx, m_dim.ly);
      else
        glScissor(0, 0,
                  m_dim.lx * (compareX == DefaultCompareValue ? 1 : compareX),
                  m_dim.ly * (compareY == DefaultCompareValue ? 1 : compareY));
      doFlushRasterImages(raux, bg, cmpOffs + convert(loadbox.getP00()));
    }
    glDisable(GL_SCISSOR_TEST);
  } else
    doFlushRasterImages(m_raster, bg, convert(loadbox.getP00()));

  m_raster  = TRasterP();
  m_palette = 0;
}

//-----------------------------------------------------------------------------

TRasterP Painter::buildCheckboard(int bg, const TDimension &dim,
                                  TRasterP templateRas) {
  TRaster32P ras32(templateRas);
  TRaster64P ras64(templateRas);
  TRasterFP rasF(templateRas);
  templateRas = 0;
  TRasterP checkBoard;
  if (ras32)
    checkBoard = TRaster32P(100, 100);
  else if (ras64)
    checkBoard = TRaster64P(100, 100);
  else if (rasF)
    checkBoard = TRasterFP(100, 100);

  TPixel col1, col2;
  Preferences::instance()->getChessboardColors(col1, col2);
  TPointD p = TPointD(0, 0);
  assert(checkBoard.getPointer());
  TRop::checkBoard(checkBoard, col1, col2, TDimensionD(50, 50), p);

  assert(checkBoard.getPointer());
  int lx = (m_imageSize.lx == 0 ? dim.lx : m_imageSize.lx);
  int ly = (m_imageSize.ly == 0 ? dim.ly : m_imageSize.ly);
  int x, y;

  TRasterP checkBoardRas;

  if (ras32)
    checkBoardRas = TRaster32P(lx, ly);
  else if (ras64)
    checkBoardRas = TRaster64P(lx, ly);
  else if (rasF)
    checkBoardRas = TRasterFP(lx, ly);

  for (y = 0; y < ly; y += 100) {
    for (x = 0; x < lx; x += 100) {
      // TAffine checkTrans = TTranslation(x,y);
      quickput(checkBoardRas, checkBoard, m_palette, TTranslation(x, y), false);
    }
  }

  return checkBoardRas;
}

//---------------------------------------------------------------------

void Painter::doFlushRasterImages(const TRasterP &rin, int bg,
                                  const TPointD &offs) {
  if (!rin) return;
  TRectD viewRect(0.0, 0.0, m_dim.lx - 1, m_dim.ly - 1);
  TRectD bbox;
  {
    double delta = sqrt(fabs(m_finalAff.det()));
    bbox         = m_bbox.enlarge(delta / 2) * viewRect;
    // bbox = m_bbox * viewRect;
  }

  UCHAR chan = m_vSettings.m_colorMask;
  TRect rect(tfloor(bbox.x0), tfloor(bbox.y0), tceil(bbox.x1), tceil(bbox.y1));
  if (rect.isEmpty()) return;

  TRasterP ras;
  // TRaster32P ras;
  TRasterP _rin = rin;
  TAffine aff;
  GLenum bpcType = TGL_TYPE;
  // is16bpc = false;
  {
    int lx = rect.getLx(), ly = rect.getLy();
    // when the "30bit display" preference option is enabled,
    // image previewed in 16bpc is not dithered & converted to 8bpc,
    // but is kept the channel depth as 16bpc.
    if (_rin->getPixelSize() == 8) {
      ras     = TRaster64P(lx, ly);
      bpcType = TGL_TYPE16;
    } else if (_rin->getPixelSize() == 16) {
      ras     = TRasterFP(lx, ly);
      bpcType = TGL_TYPE32F;
    } else
      ras = TRaster32P(lx, ly);

    aff = TTranslation(-rect.x0, -rect.y0) * m_finalAff;

    if (bg == 0x100000)
      quickput(ras, buildCheckboard(bg, _rin->getSize(), ras), m_palette, aff,
               false);
    else {
      if (bpcType == TGL_TYPE16)
        ((TRaster64P)ras)
            ->fill(bg == 0x40000 ? TPixel64::Black : TPixel64::White);
      else if (bpcType == TGL_TYPE32F)
        ((TRasterFP)ras)->fill(bg == 0x40000 ? TPixelF::Black : TPixelF::White);
      else
        ((TRaster32P)ras)->fill(bg == 0x40000 ? TPixel::Black : TPixel::White);
    }
  }

  ras->lock();

  bool showChannelsOnMatte =
      (chan != TRop::MChan && chan != 0 && !m_vSettings.m_greytones);

  {
    if (showChannelsOnMatte)
      quickput(ras, keepChannels(_rin, m_palette, chan), m_palette,
               aff * TTranslation(offs),
               m_vSettings.m_useChecks);
    else if (chan != 0) {
      TRasterP app = ras->create(_rin->getLx(), _rin->getLy());
      quickput(app, _rin, m_palette, TAffine(), m_vSettings.m_useChecks);
      try {
        TRop::setChannel(app, app, chan, m_vSettings.m_greytones);
      } catch (...) {
      }
      quickput(ras, app, m_palette, aff * TTranslation(offs),
               m_vSettings.m_useChecks);
    } else {
      quickput(ras, _rin, m_palette, aff * TTranslation(offs),
               m_vSettings.m_useChecks);
    }

    glDisable(GL_BLEND);

    glPushMatrix();
    glLoadIdentity();

    glRasterPos2d(rect.x0, rect.y0);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);

    glDrawPixels(ras->getWrap(), ras->getLy(), TGL_FMT, bpcType,
                 (GLvoid *)ras->getRawData());

    ras->unlock();
    glPopMatrix();
  }
}

//-----------------------------------------------------------------------------

void Painter::onVectorImage(TVectorImage *vi) {
  TRect clipRect = m_dim;
  clipRect -= TPoint(m_dim.lx * 0.5, m_dim.ly * 0.5);

  bool thereIsColorFilter =
      (m_vSettings.m_colorMask != 0 && m_vSettings.m_colorMask != TRop::MChan);

  if (m_vSettings.m_bg == 0x100000 && !thereIsColorFilter) {
    TRaster32P check =
        getCheckBoard(clipRect, m_aff, m_vSettings.m_sceneProperties);

    glDisable(GL_BLEND);

    glPushMatrix();
    glLoadIdentity();
    glRasterPos2d(0, 0);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);

    glDrawPixels(check->getLx(), check->getLy(), TGL_FMT, TGL_TYPE,
                 check->getRawData());
    glPopMatrix();
  } else {
    if (m_vSettings.m_bg == 0x40000 || thereIsColorFilter)
      glClearColor(0.0, 0.0, 0.0, 1.0);
    else if (m_vSettings.m_bg == 0x80000)
      glClearColor(1.0, 1.0, 1.0, 1.0);

    glClear(GL_COLOR_BUFFER_BIT);
  }

  TVectorRenderData rd(m_aff, clipRect, vi->getPalette(), 0,
                       true  // alfa enabled
  );
  if (m_vSettings.m_useChecks) {
    ToonzCheck *tc         = ToonzCheck::instance();
    int checks             = tc->getChecks();  // &ToonzCheck::eBlackBg
    rd.m_inkCheckEnabled   = checks & ToonzCheck::eInk;
    rd.m_paintCheckEnabled = checks & ToonzCheck::ePaint;
    rd.m_colorCheckIndex   = tc->getColorIndex();
  }
  tglDraw(rd, vi);
}

//-----------------------------------------------------------------------------

void Painter::onRasterImage(TRasterImage *ri) {
  TDimension imageSize =
      (m_imageSize.lx == 0 ? ri->getRaster()->getSize() : m_imageSize);

  m_finalAff = TTranslation(m_dim.lx * 0.5, m_dim.ly * 0.5) * m_aff *
                         // Shift to image Center
                         TTranslation(-TPointD(0.5 * (imageSize.lx - 1),
                                               0.5 * (imageSize.ly - 1)));

  TRectD bbox = TRectD(0, 0, imageSize.lx - 1, imageSize.ly - 1);
  m_bbox      = m_finalAff * bbox;

  if (!m_bbox.overlaps(TRectD(0, 0, m_dim.lx - 1, m_dim.ly - 1))) return;
  m_raster = ri->getRaster();
}

//-----------------------------------------------------------------------------

void Painter::onToonzImage(TToonzImage *ti) {
  TDimension imageSize =
      (m_imageSize.lx == 0 ? ti->getRaster()->getSize() : m_imageSize);

  m_finalAff = TTranslation(m_dim.lx * 0.5, m_dim.ly * 0.5) * m_aff *
                         // Shift to image Center
                         TTranslation(-TPointD(0.5 * (imageSize.lx - 1),
                                               0.5 * (imageSize.ly - 1)));

  TRectD bbox = TRectD(0, 0, imageSize.lx - 1, imageSize.ly - 1);
  m_bbox      = m_finalAff * bbox;
  if (!m_bbox.overlaps(TRectD(0, 0, m_dim.lx - 1, m_dim.ly - 1))) return;
  m_raster = ti->getRaster();
}

//-----------------------------------------------------------------------------

void Painter::drawBlank() {
  TPixel bgColor = Preferences::instance()->getPreviewBgColor();
  glClearColor(bgColor.r / 255.0f, bgColor.g / 255.0f, bgColor.b / 255.0f, 1.0);
  glClear(GL_COLOR_BUFFER_BIT);
  glPushMatrix();
  glLoadIdentity();
  tglColor(m_vSettings.m_blankColor);
  tglFillRect(m_bbox);
  glPopMatrix();
}


//=============================================================================

inline void paintImage(const TImageP &image, const TDimension &imageSize,
                              const TDimension &viewerSize, const TAffine &aff,
                              const VisualSettings &visualSettings,
                              const CompareSettings &compareSettings,
                              const TRect &loadbox) {
  glDisable(GL_DEPTH_TEST);

  if (visualSettings.m_drawExternalBG) {
    glClearColor(0.0, 0.0, 0.0, 0.0);
    glClear(GL_COLOR_BUFFER_BIT);
  }

  GLenum error = glGetError();
  // assert(error==GL_NO_ERROR);
  if (error != GL_NO_ERROR) {
    printf("ImagePainter::paintImage() gl_error:%d\n", error);
  }

  if (!image) return;

  TRasterImageP rimg = (TRasterImageP)image;
  TVectorImageP vimg = (TVectorImageP)image;
  TToonzImageP timg  = (TToonzImageP)image;

  TRect clipRect(viewerSize);
  clipRect -= TPoint(viewerSize.lx * 0.5, viewerSize.ly * 0.5);
  Painter painter(viewerSize, imageSize, aff, image->getPalette(),
                  visualSettings);

  if (rimg)
    painter.onRasterImage(rimg.getPointer());
  else if (vimg)
    painter.onVectorImage(vimg.getPointer());
  else if (timg)
    painter.onToonzImage(timg.getPointer());

  if (visualSettings.m_blankColor != TPixel::Transparent) {
    painter.drawBlank();
    return;
  }

  // if I have a color filter applied using a glmask, , drawing of images must
  // be done on black bg!
  if (!vimg)
    painter.flushRasterImages(
        loadbox,
        visualSettings.m_doCompare ? compareSettings.m_compareX
                                   : DefaultCompareValue,
        visualSettings.m_doCompare ? compareSettings.m_compareY
                                   : DefaultCompareValue,
        compareSettings.m_swapCompared);

  glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);

  if (visualSettings.m_doCompare)
    drawCompareLines(viewerSize, compareSettings.m_compareX,
                     compareSettings.m_compareY);
}

//-----------------------------------------------------------------------------
// imageviewer.cpp

inline void drawSafeArea(const TRectD box,
                         const std::vector<std::vector<double>> &sizeList) {
  glPushMatrix();
  glLoadIdentity();

  tglColor(TPixel32::Red);
  glLineStipple(1, 0xCCCC);
  glEnable(GL_LINE_STIPPLE);

  tglDrawRect(box);

  for (int i = 0; i < (int)sizeList.size(); i++) {
    std::vector<double> curSize = sizeList.at(i);
    if (curSize.size() == 5)
      tglColor(
          TPixel((int)curSize.at(2), (int)curSize.at(3), (int)curSize.at(4)));
    else
      tglColor(TPixel32::Red);

    double facX = -0.5 * (1 - curSize.at(0) / 100.0);
    double facY = -0.5 * (1 - curSize.at(1) / 100.0);
    tglDrawRect(box.enlarge(facX * box.getLx(), facY * box.getLy()));
  }

  glDisable(GL_LINE_STIPPLE);
  glPopMatrix();
}

inline void drawPending(int width, int height) {
  glPushMatrix();
  glLoadIdentity();
  glColor3d(1.0, 0.0, 0.0);

  glBegin(GL_LINE_LOOP);
  glVertex2d(5, 5);
  glVertex2d(5, height - 5);
  glVertex2d(width - 5, height - 5);
  glVertex2d(width - 5, 5);
  glEnd();

  glBegin(GL_LINE_LOOP);
  glVertex2d(10, 10);
  glVertex2d(10, height - 10);
  glVertex2d(width - 10, height - 10);
  glVertex2d(width - 10, 10);
  glEnd();
  glPopMatrix();
}

inline void drawSelection(const TPoint &fromPos, const TPoint &toPos,
                          bool rectRGBPick, bool draggingZoomSelection) {
  if (rectRGBPick) {
    tglColor(TPixel32::Red);
    glLineStipple(1, 0x3F33);
    glEnable(GL_LINE_STIPPLE);

    glBegin(GL_LINE_STRIP);
    // do not draw the rect around the mouse cursor
    int margin = (fromPos.y < toPos.y) ? -3 : 3;
    glVertex2i(toPos.x, toPos.y + margin);
    glVertex2i(toPos.x, fromPos.y);
    glVertex2i(fromPos.x, fromPos.y);
    glVertex2i(fromPos.x, toPos.y);
    margin = (fromPos.x < toPos.x) ? -3 : 3;
    glVertex2i(toPos.x + margin, toPos.y);
    glEnd();
    glDisable(GL_LINE_STIPPLE);
  } else {
    tglColor(draggingZoomSelection ? TPixel32::Red : TPixel32::Blue);
    glBegin(GL_LINE_STRIP);
    glVertex2i(fromPos.x, fromPos.y);
    glVertex2i(fromPos.x, toPos.y);
    glVertex2i(toPos.x, toPos.y);
    glVertex2i(toPos.x, fromPos.y);
    glVertex2i(fromPos.x, fromPos.y);
    glEnd();
  }
}

//-----------------------------------------------------------------------------
// planeviewer.cpp, vectorizerswatch.cpp, meshifypopup.cpp

struct PlaneViewer {
  TAffine m_aff;
  float m_bgColorF[6];
  double m_chessSize = 40.0;
  int m_width, m_height;
  GLdouble m_matrix[16];
  TRaster32P m_rasterBuffer;

  int width() const { return m_width; }
  int height() const { return m_height; }
  TPointD winToWorld(int x, int y) { return m_aff.inv() * TPointD(x, y); }

  void drawBackground() {
    glClearColor(m_bgColorF[0], m_bgColorF[1], m_bgColorF[2], 1.0);
    glClear(GL_COLOR_BUFFER_BIT);

    if (m_bgColorF[0] != m_bgColorF[3] || m_bgColorF[1] != m_bgColorF[4] ||
        m_bgColorF[2] != m_bgColorF[5]) {
      // Cast the widget rect to world rect
      TRectD rect(winToWorld(0, 0), winToWorld(width(), height()));

      // Deduce chess geometry
      TRect chessRect(tfloor(rect.x0 / m_chessSize),
                      tfloor(rect.y0 / m_chessSize), tceil(rect.x1 / m_chessSize),
                      tceil(rect.y1 / m_chessSize));

      // Draw chess squares
      glColor3f(m_bgColorF[3], m_bgColorF[4], m_bgColorF[5]);
      glBegin(GL_QUADS);

      int x, y;
      TPointD pos;
      double chessSize2 = 2.0 * m_chessSize;

      for (y = chessRect.y0; y < chessRect.y1; ++y) {
        pos.y = y * m_chessSize;
        for (x = chessRect.x0 + ((chessRect.x0 + y) % 2), pos.x = x * m_chessSize;
             x < chessRect.x1; x += 2, pos.x += chessSize2) {
          glVertex2d(pos.x, pos.y);
          glVertex2d(pos.x + m_chessSize, pos.y);
          glVertex2d(pos.x + m_chessSize, pos.y + m_chessSize);
          glVertex2d(pos.x, pos.y + m_chessSize);
        }
      }

      glEnd();
    }
  }

  void pushGLWorldCoordinates() {
    m_matrix[0]  = m_aff.a11;
    m_matrix[4]  = m_aff.a12;
    m_matrix[12] = m_aff.a13;
    m_matrix[1]  = m_aff.a21;
    m_matrix[5]  = m_aff.a22;
    m_matrix[13] = m_aff.a23;

    m_matrix[2] = m_matrix[3] = m_matrix[6] = m_matrix[7] = m_matrix[8] =
        m_matrix[9] = m_matrix[10] = m_matrix[11] = m_matrix[14] = 0;

    m_matrix[15] = 1.0;

    glPushMatrix();
    glLoadMatrixd(m_matrix);  //(GLdouble*) &m_matrix
  }

  void pushGLWinCoordinates() {
    glPushMatrix();
    glLoadIdentity();
  }

  void popGLCoordinates() { glPopMatrix(); }

  TRaster32P rasterBuffer() {
    if (!m_rasterBuffer || m_rasterBuffer->getLx() != width() ||
        m_rasterBuffer->getLy() != height())
      m_rasterBuffer = TRaster32P(width(), height());

    return m_rasterBuffer;
  }

  void flushRasterBuffer() {
    assert(m_rasterBuffer);

    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glRasterPos2d(0, 0);
    glDrawPixels(width(), height(), TGL_FMT, TGL_TYPE,
                 m_rasterBuffer->getRawData());
  }

  void draw(TRasterP ras, double dpiX, double dpiY, TPalette *pal = 0) {
    TPointD rasCenter(ras->getCenterD());

    TRaster32P aux(rasterBuffer());

    aux->lock();
    ras->lock();

    glGetDoublev(GL_MODELVIEW_MATRIX, m_matrix);
    TAffine viewAff(m_matrix[0], m_matrix[4], m_matrix[12], m_matrix[1],
                    m_matrix[5], m_matrix[13]);
    viewAff = viewAff * TScale(Stage::inch / dpiX, Stage::inch / dpiY) *
              TTranslation(-rasCenter);

    pushGLWinCoordinates();

    aux->clear();
    if (pal)
      TRop::quickPut(aux, (TRasterCM32P)ras, pal, viewAff);
    else
      TRop::quickPut(aux, ras, viewAff);

    flushRasterBuffer();
    popGLCoordinates();
  }

  void draw(TRasterImageP ri) {
    double dpiX, dpiY;
    ri->getDpi(dpiX, dpiY);

    if (dpiX == 0.0 || dpiY == 0.0) dpiX = dpiY = Stage::inch;

    draw(ri->getRaster(), dpiX, dpiY);
  }

  void draw(TToonzImageP ti) {
    double dpiX, dpiY;
    ti->getDpi(dpiX, dpiY);

    if (dpiX == 0.0 || dpiY == 0.0) dpiX = dpiY = Stage::inch;

    draw(ti->getRaster(), dpiX, dpiY, ti->getPalette());
  }

  void draw(TVectorImageP vi) {
    TRectD bbox(vi->getBBox());
    TRect bboxI(tfloor(bbox.x0), tfloor(bbox.y0), tceil(bbox.x1) - 1,
                tceil(bbox.y1) - 1);
    TVectorRenderData rd(TAffine(), bboxI, vi->getPalette(), 0, true, true);
    tglDraw(rd, vi.getPointer());
  }

  void drawVectors(const TVectorImageP &vi) {
    glColor3d(1.0, 0.0, 0.0);

    double pixelSize = sqrt(tglGetPixelSize2());
    for (int i = 0; i < (int)vi->getStrokeCount(); ++i) {
      TStroke *stroke = vi->getStroke(i);
      drawStrokeCenterline(*stroke, pixelSize);
    }
  }

  void drawInProgress() {
    glColor3d(1.0, 0.0, 0.0);
    glLineWidth(3.0);

    pushGLWinCoordinates();

    glBegin(GL_LINE_STRIP);

    glVertex2d(0.5, 0.5);
    glVertex2d(width() - 0.5, 0.5);
    glVertex2d(width() - 0.5, height() - 0.5);
    glVertex2d(0.5, height() - 0.5);
    glVertex2d(0.5, 0.5);

    glEnd();

    popGLCoordinates();

    glLineWidth(1.0);
  }

  void drawMesh(const TMeshImageP &m_meshImg) {
    glEnable(GL_BLEND);
    glEnable(GL_LINE_SMOOTH);

    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // Retrieve mesh dpi
    TPointD meshDpi;
    m_meshImg->getDpi(meshDpi.x, meshDpi.y);

    // Push mesh-to-world coordinates change
    pushGLWorldCoordinates();
    glScaled(Stage::inch / meshDpi.x, Stage::inch / meshDpi.y, 1.0);

    glColor4f(0.0, 1.0, 0.0, 0.7);  // Translucent green
    tglDrawEdges(*m_meshImg);

    popGLCoordinates();

    glDisable(GL_LINE_SMOOTH);
    glDisable(GL_BLEND);
  }
};

}  // namespace Old
