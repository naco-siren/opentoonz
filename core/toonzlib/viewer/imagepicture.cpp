// The drawing of toonzglview/imagepainter.cpp, toonzqt/planeviewer.cpp and
// toonz/imageviewer.cpp, out of OpenGL with step 8 of
// doc/nexttoonz_phase3_canvas.md.

#include "toonz/viewer/imagepicture.h"

#include "tcanvasutil.h"
#include "timagecache.h"
#include "tmeshimage.h"
#include "tpalette.h"
#include "trasterimage.h"
#include "trop.h"
#include "tropcm.h"
#include "tstroke.h"
#include "ttoonzimage.h"
#include "tvectorcanvas.h"
#include "tvectorimage.h"
#include "tvectorrasterizer.h"
#include "tvectorrenderdata.h"

#include "toonz/fill.h"
#include "toonz/preferences.h"
#include "toonz/stage.h"
#include "toonz/stage2.h"
#include "toonz/toonzscene.h"
#include "toonz/viewer/toolpainter.h"
#include "toonz/viewer/vieweroverlay.h"

#include <algorithm>
#include <cmath>

using namespace ImagePainter;
using ImagePicture::Surface;

namespace {

// VisualSettings::m_bg, FlipConsole's gadgets.
enum { kBlackBg = 0x40000, kWhiteBg = 0x80000, kCheckBg = 0x100000 };

const TCanvasColor kBlack(0, 0, 0), kWhite(1, 1, 1), kRed(1, 0, 0),
    kBlue(0, 0, 1);

TPixel32 pixelOf(const TCanvasColor &c) {
  const auto byte = [](float v) {
    return (int)std::lround(255 * std::min(std::max(v, 0.f), 1.f));
  };
  return TPixel32(byte(c.r), byte(c.g), byte(c.b), byte(c.a));
}

TCanvasColor opaque(const TPixel32 &c) {
  return TCanvasColor::fromBytes(c.r, c.g, c.b);
}

//-----------------------------------------------------------------------------
// Lines and rectangles

// \p width pixels wide; \p stipple 0xFFFF is a solid line.
void line(TCanvas &canvas, const TCanvasPath &path, const TCanvasColor &color,
          double width = 1, unsigned short stipple = 0xFFFF) {
  TCanvasPen pen;
  pen.width = width;
  if (stipple != 0xFFFF) pen.dash = stippleToDash(stipple);
  TCanvasPaint paint(color);
  paint.antialias = false;
  canvas.strokePath(path, pen, paint);
}

void mesh(TCanvas &canvas, TCanvasMesh::Mode mode,
          std::vector<TCanvasPoint> points, const TCanvasColor &color) {
  TCanvasMesh mesh;
  mesh.mode        = mode;
  mesh.positions   = std::move(points);
  mesh.smoothEdges = false;
  TCanvasPaint paint(color);
  paint.antialias = false;
  canvas.drawMesh(mesh, paint);
}

TCanvasPath closed(const TPointD &a, const TPointD &b, const TPointD &c,
                   const TPointD &d) {
  TCanvasPath path;
  path.moveTo(toCanvas(a)).lineTo(toCanvas(b)).lineTo(toCanvas(c));
  return path.lineTo(toCanvas(d)).close();
}

TCanvasPath rectPath(const TRectD &r) {
  return closed(r.getP00(), r.getP10(), r.getP11(), r.getP01());
}

void segment(TCanvasPath &path, double x0, double y0, double x1, double y1) {
  path.moveTo({x0, y0}).lineTo({x1, y1});
}

//-----------------------------------------------------------------------------
// Rasters

template <class PIXEL>
void dropChannels(const TRasterPT<PIXEL> &ras, UCHAR keep) {
  for (int y = 0; y < ras->getLy(); ++y) {
    PIXEL *pix = ras->pixels(y), *end = pix + ras->getLx();
    for (; pix < end; ++pix) {
      if (!(keep & TRop::RChan)) pix->r = 0;
      if (!(keep & TRop::GChan)) pix->g = 0;
      if (!(keep & TRop::BChan)) pix->b = 0;
    }
  }
}

// A copy of \p in with the other channels black: in floats if it is, in 8
// bits otherwise.
TRasterP keepChannels(const TRasterP &in, TPalette *palette, UCHAR channels) {
  if (TRasterFP(in)) {
    const TRasterFP out = in->clone();
    dropChannels<TPixelF>(out, channels);
    return out;
  }
  const TRaster32P out(in->getSize());
  if (TRasterCM32P cm = in)
    TRop::convert(out, cm, TPaletteP(palette));
  else
    TRop::copy(out, in);
  dropChannels<TPixel32>(out, channels);
  return out;
}

// \p in placed by \p aff over \p out, with the viewers' checks (ink, paint,
// gaps...) if \p useChecks.
void put(const TRasterP &out, const TRasterP &in, const TPaletteP &palette,
         const TAffine &aff, bool useChecks) {
  TRasterCM32P cm = in;
  if (!cm) return TRop::quickPut(out, in, aff);
  if (!useChecks) return TRop::quickPut(out, cm, palette, aff);

  const int checks          = ToonzCheck::instance()->getChecks();
  const int index           = ToonzCheck::instance()->getColorIndex();
  const TPixel32 colorScale = TPixel32(0, 0, 0, 255);

  if (checks & ToonzCheck::eGap) {
    cm = cm->clone();
    AreaFiller(cm).rectFill(cm->getBounds(), 1, true, true, false);
  }
  if (checks == 0 || checks == ToonzCheck::eBlackBg)
    return TRop::quickPut(out, cm, palette, aff, colorScale, false);

  const Preferences *preferences = Preferences::instance();
  TRop::CmappedQuickputSettings settings;
  settings.m_globalColorScale = colorScale;
  settings.m_inksOnly         = false;
  settings.m_transparencyCheck =
      checks & (ToonzCheck::eTransparency | ToonzCheck::eGap);
  settings.m_blackBgCheck = checks & ToonzCheck::eBlackBg;
  settings.m_inkIndex =
      checks & ToonzCheck::eInk ? index : (checks & ToonzCheck::eInk1 ? 1 : -1);
  settings.m_paintIndex = checks & ToonzCheck::ePaint ? index : -1;
  preferences->getTranspCheckData(settings.m_transpCheckBg,
                                  settings.m_transpCheckInk,
                                  settings.m_transpCheckPaint);
  settings.m_inkCheckColor   = preferences->getInkCheckColor();
  settings.m_ink1CheckColor  = preferences->getInk1CheckColor();
  settings.m_paintCheckColor = preferences->getPaintCheckColor();
  TRop::quickPut(out, cm, palette, aff, settings);
}

// A raster of the depth of \p like.
TRasterP rasterLike(const TRasterP &like, int lx, int ly) {
  if (TRaster64P(like)) return TRaster64P(lx, ly);
  if (TRasterFP(like)) return TRasterFP(lx, ly);
  return TRaster32P(lx, ly);
}

void fill(const TRasterP &ras, bool white) {
  if (TRaster64P ras64 = ras)
    ras64->fill(white ? TPixel64::White : TPixel64::Black);
  else if (TRasterFP rasF = ras)
    rasF->fill(white ? TPixelF::White : TPixelF::Black);
  else
    TRaster32P(ras)->fill(white ? TPixel32::White : TPixel32::Black);
}

// Squares of 50 pixels.
TRasterP chessboard(const TDimension &size, const TRasterP &like) {
  const TRasterP tile = rasterLike(like, 100, 100);
  TPixel32 color1, color2;
  Preferences::instance()->getChessboardColors(color1, color2);
  TRop::checkBoard(tile, color1, color2, TDimensionD(50, 50), TPointD());

  const TRasterP board = rasterLike(like, size.lx, size.ly);
  for (int y = 0; y < size.ly; y += 100)
    for (int x = 0; x < size.lx; x += 100)
      put(board, tile, TPaletteP(), TTranslation(x, y), false);
  return board;
}

//-----------------------------------------------------------------------------
// Vectors

// The pixels of the surface, counted from its centre.
TRect rectFromCentre(const TDimension &size) {
  TRect rect(size);
  rect -= TPoint(size.lx * 0.5, size.ly * 0.5);
  return rect;
}

void drawVectorFrame(Surface &surface, TVectorImage *image, const TAffine &view,
                     const VisualSettings &vs) {
  const TDimension size = surface.getSize();
  const TRect clip      = rectFromCentre(size);
  const bool filtered   = vs.m_colorMask != 0 && vs.m_colorMask != TRop::MChan;

  if (vs.m_bg == kCheckBg && !filtered) {
    const double side = 50 * std::sqrt(std::fabs(view.det()));
    TPixel32 color1, color2;
    Preferences::instance()->getChessboardColors(color1, color2);
    const TRaster32P board(size);
    TRop::checkBoard(board, color1, color2, TDimensionD(side, side),
                     TPointD(-view.a13, -view.a23));
    surface.putRaster(board, Surface::Put());
  } else
    surface.clear(vs.m_bg == kWhiteBg && !filtered ? kWhite : kBlack);

  TVectorRenderData rd(view, clip, image->getPalette(), 0, true);
  if (vs.m_useChecks) {
    const ToonzCheck *check = ToonzCheck::instance();
    const int checks        = check->getChecks();
    rd.m_inkCheckEnabled    = checks & ToonzCheck::eInk;
    rd.m_paintCheckEnabled  = checks & ToonzCheck::ePaint;
    rd.m_colorCheckIndex    = check->getColorIndex();
  }
  surface.drawVectorImage(TTranslation(0.5 * size.lx, 0.5 * size.ly), rd,
                          image);
}

//-----------------------------------------------------------------------------
// A raster frame

class RasterFrame {
  Surface &m_surface;
  const VisualSettings &m_vs;
  const TDimension m_size;

  TRasterP m_raster;
  TPaletteP m_palette;
  TDimension m_imageSize;
  TAffine m_aff;  // from the frame's pixels to the surface's
  TRectD m_box;   // where the frame is

public:
  RasterFrame(Surface &surface, const TRasterP &raster,
              const TPaletteP &palette, const TDimension &imageSize,
              const TAffine &view, const VisualSettings &vs)
      : m_surface(surface)
      , m_vs(vs)
      , m_size(surface.getSize())
      , m_raster(raster)
      , m_palette(palette)
      , m_imageSize(imageSize.lx == 0 ? raster->getSize() : imageSize) {
    const TDimension &frame = m_imageSize;
    m_aff = TTranslation(m_size.lx * 0.5, m_size.ly * 0.5) * view *
            TTranslation(-0.5 * (frame.lx - 1), -0.5 * (frame.ly - 1));
    m_box = m_aff * TRectD(0, 0, frame.lx - 1, frame.ly - 1);
  }

  const TRectD &box() const { return m_box; }
  bool isVisible() const {
    return m_box.overlaps(TRectD(0, 0, m_size.lx - 1, m_size.ly - 1));
  }

  void draw(const CompareSettings &compare, const TRect &loadbox);

private:
  void put(const TRasterP &raster, const TPointD &offset, const TRect *clip);
};

void RasterFrame::draw(const CompareSettings &compare, const TRect &loadbox) {
  const UCHAR channels = m_vs.m_colorMask;
  if (m_vs.m_drawExternalBG)
    m_surface.clear(channels
                        ? kBlack
                        : opaque(Preferences::instance()->getPreviewBgColor()));

  const TPointD offset = convert(loadbox.getP00());
  const double x = m_vs.m_doCompare ? compare.m_compareX : DefaultCompareValue;
  const double y = m_vs.m_doCompare ? compare.m_compareY : DefaultCompareValue;
  const bool splitX = x != DefaultCompareValue;
  const bool splitY = y != DefaultCompareValue;
  if (!splitX && !splitY) return put(m_raster, offset, nullptr);

  // the frame to the right of the line or above it, the other below and to
  // the left; or the other way round
  const int atX = splitX ? (int)(m_size.lx * x) : 0;
  const int atY = splitY ? (int)(m_size.ly * y) : 0;
  const TRect after(atX, atY, atX + m_size.lx - 1, atY + m_size.ly - 1);
  const TRect before(0, 0, (splitX ? atX : m_size.lx) - 1,
                     (splitY ? atY : m_size.ly) - 1);
  put(m_raster, offset, compare.m_swapCompared ? &before : &after);

  const TImageP image =
      TImageCache::instance()->get(std::string("TnzCompareImg"), false);
  TRasterP other;
  if (TToonzImageP ti = image) {
    other     = ti->getCMapped();
    m_palette = image->getPalette();
  } else if (TRasterImageP ri = image)
    other = ri->getRaster();
  if (!other) return;

  const TPointD centred(0.5 * (m_imageSize.lx - other->getLx()),
                        0.5 * (m_imageSize.ly - other->getLy()));
  TRect part = loadbox;
  put(loadbox != TRect() ? other->extract(part) : other, centred + offset,
      compare.m_swapCompared ? &after : &before);
}

void RasterFrame::put(const TRasterP &raster, const TPointD &offset,
                      const TRect *clip) {
  if (!raster) return;
  const double delta = std::sqrt(std::fabs(m_aff.det()));
  const TRectD box =
      m_box.enlarge(delta / 2) * TRectD(0, 0, m_size.lx - 1, m_size.ly - 1);
  const TRect rect(tfloor(box.x0), tfloor(box.y0), tceil(box.x1),
                   tceil(box.y1));
  if (rect.isEmpty()) return;

  // With the bits of the image, for windows that show more than 8.
  const TRasterP out = rasterLike(raster, rect.getLx(), rect.getLy());
  const TAffine aff  = TTranslation(-rect.x0, -rect.y0) * m_aff;

  const UCHAR channels = m_vs.m_colorMask;
  const bool colors    = channels & (TRop::RChan | TRop::GChan | TRop::BChan);
  const bool backShown =
      channels == 0 || (channels & TRop::MChan && !m_vs.m_greytones && colors);
  if (backShown && m_vs.m_bg == kCheckBg)
    ::put(out, chessboard(m_imageSize, out), TPaletteP(), aff, false);
  else
    fill(out, backShown && m_vs.m_bg != kBlackBg);

  TRasterP in     = raster;
  bool withChecks = m_vs.m_useChecks;
  if (channels != 0 && channels != TRop::MChan && !m_vs.m_greytones)
    in = keepChannels(raster, m_palette.getPointer(), channels);
  else if (channels != 0) {
    in = rasterLike(raster, raster->getLx(), raster->getLy());
    in->clear();
    ::put(in, raster, m_palette, TAffine(), withChecks);
    TRop::setChannel(in, in, channels, m_vs.m_greytones);
  }
  ::put(out, in, m_palette, aff * TTranslation(offset), withChecks);

  Surface::Put how;
  how.pos  = rect.getP00();
  how.clip = clip;
  if (!(channels & TRop::MChan) && !m_vs.m_greytones) how.channels = channels;
  m_surface.putRaster(out, how);
}

void drawCompareLines(TCanvas &canvas, const TDimension &size,
                      const CompareSettings &compare) {
  const double x   = size.lx * compare.m_compareX;
  const double y   = size.ly * compare.m_compareY;
  const auto cross = [&](double dx, double dy) {
    TCanvasPath path;
    segment(path, x + dx, 0, x + dx, size.ly - 1);
    segment(path, 0, y + dy, size.lx - 1, y + dy);
    return path;
  };
  line(canvas, cross(-1, -1), kBlack);
  line(canvas, cross(1, 1), kBlack);
  line(canvas, cross(0, 0), kRed);
}

}  // namespace

//=============================================================================

void ImagePicture::RasterSurface::clear(const TCanvasColor &color) {
  m_ras->fill(pixelOf(color));
}

void ImagePicture::RasterSurface::putRaster(const TRasterP &ras,
                                            const Put &put) {
  TRect rect = (ras->getBounds() + put.pos) * m_ras->getBounds();
  if (put.clip) rect = rect * *put.clip;
  if (rect.isEmpty()) return;

  const TRaster32P to = m_ras->extract(rect);
  TRect part          = rect - put.pos;
  const TRasterP from = ras->extract(part);
  TRaster32P from32   = from;
  if (!from32) {
    from32 = TRaster32P(from->getSize());
    TRop::convert(from32, from);
  }
  if (put.over)
    TRop::over(to, from32);
  else if (!put.channels)
    TRop::copy(to, from32);
  else
    for (int y = 0; y < to->getLy(); ++y) {
      TPixel32 *out = to->pixels(y), *end = out + to->getLx();
      const TPixel32 *in = from32->pixels(y);
      for (; out < end; ++out, ++in) {
        if (put.channels & TRop::RChan) out->r = in->r;
        if (put.channels & TRop::GChan) out->g = in->g;
        if (put.channels & TRop::BChan) out->b = in->b;
        out->m = in->m;
      }
    }
}

void ImagePicture::RasterSurface::drawVectorImage(const TAffine &place,
                                                  const TVectorRenderData &rd,
                                                  const TVectorImage *image) {
  if (!tcanvasCanDraw(rd, image)) {
    m_failed = true;
    return;
  }
  drawOnCanvas([&](TCanvas &canvas) {
    canvas.concat(toCanvas(place));
    tcanvasDraw(canvas, rd, image);
  });
}

void ImagePicture::RasterSurface::drawOnCanvas(
    const std::function<void(TCanvas &)> &draw) {
  if (!TVectorRasterizer::drawOnCanvas(m_ras, draw)) m_failed = true;
}

void ImagePicture::RasterSurface::drawStage(
    const TAffine &view, const VisualSettings &settings,
    const std::function<void(Stage::RasterPainter &)> &draw) {
  ToonzScene::drawFrame(m_ras, view, settings, false, draw);
}

//=============================================================================

void ImagePicture::drawImage(Surface &surface, const TImageP &image,
                             const TDimension &imageSize, const TAffine &view,
                             const VisualSettings &visualSettings,
                             const CompareSettings &compareSettings,
                             const TRect &loadbox) {
  if (visualSettings.m_drawExternalBG) surface.clear(TCanvasColor(0, 0, 0, 0));
  if (!image) return;

  const bool blank = visualSettings.m_blankColor != TPixel::Transparent;
  TRectD box;

  if (TVectorImageP vi = image) {
    if (!blank) drawVectorFrame(surface, vi.getPointer(), view, visualSettings);
  } else {
    TRasterP raster;
    if (TRasterImageP ri = image)
      raster = ri->getRaster();
    else if (TToonzImageP ti = image)
      raster = ti->getCMapped();
    if (raster) {
      RasterFrame frame(surface, raster, image->getPalette(), imageSize, view,
                        visualSettings);
      box = frame.box();
      if (!blank && frame.isVisible()) frame.draw(compareSettings, loadbox);
    }
  }

  if (blank) {
    surface.clear(opaque(Preferences::instance()->getPreviewBgColor()));
    surface.drawOnCanvas([&](TCanvas &canvas) {
      mesh(canvas, TCanvasMesh::Mode::Polygon,
           {toCanvas(box.getP00()), toCanvas(box.getP10()),
            toCanvas(box.getP11()), toCanvas(box.getP01())},
           toCanvas(visualSettings.m_blankColor));
    });
    return;
  }

  if (visualSettings.m_doCompare)
    surface.drawOnCanvas([&](TCanvas &canvas) {
      drawCompareLines(canvas, surface.getSize(), compareSettings);
    });
}

//-----------------------------------------------------------------------------

void ImagePicture::drawPendingFrames(TCanvas &canvas, const TDimension &size) {
  for (int inset : {5, 10})
    line(canvas,
         closed(TPointD(inset, inset), TPointD(inset, size.ly - inset),
                TPointD(size.lx - inset, size.ly - inset),
                TPointD(size.lx - inset, inset)),
         kRed);
}

//-----------------------------------------------------------------------------

void ImagePicture::drawSafeAreas(
    TCanvas &canvas, const TRectD &box,
    const std::vector<ViewerOverlay::SafeArea> &areas) {
  const unsigned short dashes = 0xCCCC;
  line(canvas, rectPath(box), kRed, 1, dashes);
  for (const ViewerOverlay::SafeArea &area : areas) {
    const double x = -0.5 * (1 - area.width / 100) * box.getLx();
    const double y = -0.5 * (1 - area.height / 100) * box.getLy();
    line(canvas, rectPath(box.enlarge(x, y)), toCanvas(area.color), 1, dashes);
  }
}

//-----------------------------------------------------------------------------

void ImagePicture::drawSelection(TCanvas &canvas, const TDimension &size,
                                 const TPoint &from, const TPoint &to,
                                 Selection what) {
  canvas.save();
  // Off the edges between pixels, where it would be up to the renderer on
  // which side of them a line goes.
  canvas.concat(
      TCanvasAffine::translation(0.375 + 0.5 * size.lx, 0.375 + 0.5 * size.ly));
  TCanvasPath path;
  const double x0 = from.x, y0 = from.y, x1 = to.x, y1 = to.y;
  if (what == Selection::Pick) {
    // nothing under the pointer
    path.moveTo({x1, y1 + (y0 < y1 ? -3 : 3)})
        .lineTo({x1, y0})
        .lineTo({x0, y0})
        .lineTo({x0, y1})
        .lineTo({x1 + (x0 < x1 ? -3 : 3), y1});
    line(canvas, path, kRed, 1, 0x3F33);
  } else {
    path.moveTo({x0, y0})
        .lineTo({x0, y1})
        .lineTo({x1, y1})
        .lineTo({x1, y0})
        .lineTo({x0, y0});
    line(canvas, path, what == Selection::Zoom ? kRed : kBlue);
  }
  canvas.restore();
}

//=============================================================================

void ImagePicture::drawPlane(Surface &surface, const Plane &plane) {
  surface.clear(plane.colors[0]);
  if (plane.colors[0] == plane.colors[1]) return;

  const TDimension size = surface.getSize();
  const double side     = plane.chessSize;
  const TAffine toPlane = plane.view.inv();
  const TRectD seen(toPlane * TPointD(), toPlane * TPointD(size.lx, size.ly));
  const TRect squares(tfloor(seen.x0 / side), tfloor(seen.y0 / side),
                      tceil(seen.x1 / side), tceil(seen.y1 / side));

  std::vector<TCanvasPoint> corners;
  for (int j = squares.y0; j < squares.y1; ++j) {
    const double y = j * side;
    for (int i = squares.x0 + (squares.x0 + j) % 2; i < squares.x1; i += 2) {
      const double x = i * side;
      corners.insert(
          corners.end(),
          {{x, y}, {x + side, y}, {x + side, y + side}, {x, y + side}});
    }
  }
  if (corners.empty()) return;
  surface.drawOnCanvas([&](TCanvas &canvas) {
    canvas.concat(toCanvas(plane.view));
    mesh(canvas, TCanvasMesh::Mode::Quads, std::move(corners), plane.colors[1]);
  });
}

//-----------------------------------------------------------------------------

void ImagePicture::drawImageOnPlane(Surface &surface, const TImageP &image,
                                    const TAffine &view) {
  if (TVectorImageP vi = image) {
    const TRectD box = vi->getBBox();
    const TRect clip(tfloor(box.x0), tfloor(box.y0), tceil(box.x1) - 1,
                     tceil(box.y1) - 1);
    const TVectorRenderData rd(TAffine(), clip, vi->getPalette(), 0, true,
                               true);
    surface.drawVectorImage(view, rd, vi.getPointer());
    return;
  }

  double dpiX = 0, dpiY = 0;
  TRasterP raster;
  if (TRasterImageP ri = image) {
    raster = ri->getRaster();
    ri->getDpi(dpiX, dpiY);
  } else if (TToonzImageP ti = image) {
    raster = ti->getCMapped();
    ti->getDpi(dpiX, dpiY);
  }
  if (!raster) return;
  if (dpiX == 0 || dpiY == 0) dpiX = dpiY = Stage::inch;
  if (TRasterFP rasF = raster) {  // TRop::quickPut() has no way from floats
    const TRaster64P ras64(rasF->getSize());
    TRop::convert(ras64, rasF);
    raster = ras64;
  }

  const TRaster32P layer(surface.getSize());
  layer->clear();
  put(layer, raster, image->getPalette(),
      view * TScale(Stage::inch / dpiX, Stage::inch / dpiY) *
          TTranslation(-raster->getCenterD()),
      false);
  Surface::Put how;
  how.over = true;
  surface.putRaster(layer, how);
}

//-----------------------------------------------------------------------------

void ImagePicture::drawMeshOnPlane(Surface &surface, const TMeshImage &image,
                                   const TAffine &view) {
  TPointD dpi;
  image.getDpi(dpi.x, dpi.y);
  TCanvasPath path;
  for (const TTextureMeshP &mesh : image.meshes())
    for (auto e = mesh->edges().begin(); e != mesh->edges().end(); ++e) {
      const TPointD &a = mesh->vertex(e->vertex(0)).P();
      const TPointD &b = mesh->vertex(e->vertex(1)).P();
      segment(path, a.x, a.y, b.x, b.y);
    }
  if (path.isEmpty()) return;
  surface.drawOnCanvas([&](TCanvas &canvas) {
    canvas.concat(toCanvas(view));
    canvas.concat(
        TCanvasAffine::scale(Stage::inch / dpi.x, Stage::inch / dpi.y));
    canvas.strokePath(path, TCanvasPen(),
                      TCanvasPaint(TCanvasColor(0, 1, 0, 0.7f)));
  });
}

//-----------------------------------------------------------------------------

void ImagePicture::drawCenterlinesOnPlane(Surface &surface,
                                          const TVectorImage &image,
                                          const TAffine &view) {
  surface.drawOnCanvas([&](TCanvas &canvas) {
    canvas.concat(toCanvas(view));
    TToolPainter painter(canvas);
    painter.setColor(TPixel32::Red);
    for (int i = 0; i < (int)image.getStrokeCount(); ++i)
      painter.drawStrokeCenterline(*image.getStroke(i), painter.pixelSize());
  });
}

//-----------------------------------------------------------------------------

void ImagePicture::drawWorkingFrame(TCanvas &canvas, const TDimension &size) {
  const TRectD r(0.5, 0.5, size.lx - 0.5, size.ly - 0.5);
  TCanvasPath path;
  path.moveTo(toCanvas(r.getP00()))
      .lineTo(toCanvas(r.getP10()))
      .lineTo(toCanvas(r.getP11()))
      .lineTo(toCanvas(r.getP01()))
      .lineTo(toCanvas(r.getP00()));
  line(canvas, path, kRed, 3);
}
