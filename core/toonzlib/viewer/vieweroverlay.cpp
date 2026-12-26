#include "toonz/viewer/vieweroverlay.h"

#include "toonz/stage.h"
#include "tconvert.h"
#include "traster.h"
#include "ttextservice.h"

#include <algorithm>
#include <cmath>
#include <memory>

namespace {

TCanvasPoint point(const TPointD &p) { return TCanvasPoint(p.x, p.y); }

TCanvasColor canvasColor(const TPixel32 &c) {
  return TCanvasColor::fromBytes(c.r, c.g, c.b, c.m);
}

TCanvasColor canvasColor(double r, double g, double b) {
  return TCanvasColor((float)r, (float)g, (float)b);
}

void segment(TCanvasPath &path, const TPointD &a, const TPointD &b) {
  path.moveTo(point(a)).lineTo(point(b));
}

// The sides of a rectangle, right and top drawn \p inset inside of it. An
// open line that ends where it started, not a closed one: the dashes begin
// at the bottom left corner and go up.
void border(TCanvasPath &path, const TRectD &r, double inset) {
  path.moveTo({r.x0, r.y0})
      .lineTo({r.x0, r.y1 - inset})
      .lineTo({r.x1 - inset, r.y1 - inset})
      .lineTo({r.x1 - inset, r.y0})
      .lineTo({r.x0, r.y0});
}

TCanvasPath rectPath(const TRectD &r) {
  TCanvasPath path;
  path.moveTo(point(r.getP00()))
      .lineTo(point(r.getP10()))
      .lineTo(point(r.getP11()))
      .lineTo(point(r.getP01()));
  return path.close();
}

// One pixel wide; \p stipple 0xFFFF is a solid line.
void line(TCanvas &canvas, const TCanvasPath &path, const TCanvasColor &color,
          unsigned short stipple = 0xFFFF) {
  TCanvasPen pen;
  if (stipple != 0xFFFF) pen.dash = stippleToDash(stipple);
  TCanvasPaint paint(color);
  paint.antialias = false;
  canvas.strokePath(path, pen, paint);
}

// A convex polygon, as the one primitive it has always been drawn as.
void polygon(TCanvas &canvas, std::vector<TCanvasPoint> points,
             const TCanvasColor &color) {
  TCanvasMesh mesh;
  mesh.mode        = TCanvasMesh::Mode::Polygon;
  mesh.positions   = std::move(points);
  mesh.smoothEdges = false;
  TCanvasPaint paint(color);
  paint.antialias = false;
  canvas.drawMesh(mesh, paint);
}

void fillRect(TCanvas &canvas, const TRectD &r, const TCanvasColor &color) {
  polygon(canvas,
          {point(r.getP00()), point(r.getP10()), point(r.getP11()),
           point(r.getP01())},
          color);
}

TCanvasColor cameraColor(ViewerOverlay::CameraLine line) {
  return line == ViewerOverlay::CameraLine::Reference
             ? canvasColor(1.0, 0.0, 1.0)
             : canvasColor(1.0, 0.0, 0.0);
}

// The multiples of \p step next to \p x, below and above.
int lowerIndex(double x, double step) {
  const double istep = 1 / step;
  return x >= 0 ? tfloor(x * istep) : -tceil(-x * istep);
}
int upperIndex(double x, double step) { return -lowerIndex(-x, step); }

}  // namespace

//-----------------------------------------------------------------------------

ViewerOverlay::TextPainter ViewerOverlay::textBy(TTextService::Service &service,
                                                 const std::wstring &family) {
  return [&service, family](TCanvas &canvas, const TPointD &pos, double scale,
                            const std::string &text,
                            const TCanvasColor &color) {
    if (text.empty()) return;
    // The old viewer's capitals are 7 units high; a font's take up about 0.7
    // of its size.
    const double unit = canvas.pixelSize();  // local units to a pixel
    TTextService::Font font;
    font.family    = family;
    font.hasFamily = !family.empty();
    font.pixelSize = (int)std::lround(std::min(10 * scale / unit, 500.0));
    if (font.pixelSize < 3) return;  // too small to be read

    const std::wstring letters        = ::to_wstring(text);
    const TTextService::Metrics about = service.metrics(font, letters);
    // glyphs may reach out of their boxes
    const int margin  = 2 + font.pixelSize / 3;
    const int descent = about.height - about.ascent;
    TRaster32P picture(about.horizontalAdvance + 2 * margin,
                       about.height + 2 * margin);
    picture->fill(TPixel32(0, 0, 0, 0));
    if (std::unique_ptr<TTextService::Painter> painter =
            service.paintOn(picture, true)) {
      const auto byte = [](float c) { return (int)std::lround(255 * c); };
      painter->flipVertically(picture->getLy());
      painter->setFont(font);
      painter->setPen(
          TPixel32(byte(color.r), byte(color.g), byte(color.b), byte(color.a)));
      painter->drawText(margin, margin + about.ascent, letters);
    }

    // On whole pixels, if the view is not turned: as sharp as it was drawn.
    const TCanvasAffine &view = canvas.transform();
    TPointD at                = pos;
    if (view.a12 == 0 && view.a21 == 0 && view.a11 != 0 && view.a22 != 0) {
      const TCanvasPoint p = view * point(pos);
      at.x += (std::round(p.x) - p.x) / view.a11;
      at.y += (std::round(p.y) - p.y) / view.a22;
    }
    picture->lock();
    TCanvasImage image;
    image.pixels        = picture->getRawData();
    image.width         = picture->getLx();
    image.height        = picture->getLy();
    image.rowBytes      = std::ptrdiff_t(picture->getWrap()) * 4;
    image.premultiplied = true;
    const double size   = 10 * scale / font.pixelSize;
    canvas.drawImage(image,
                     TCanvasAffine::translation(at.x, at.y) *
                         TCanvasAffine::scale(size, size) *
                         TCanvasAffine::translation(-margin, -margin - descent),
                     TCanvasImageOptions());
    picture->unlock();
  };
}

//-----------------------------------------------------------------------------

void ViewerOverlay::drawTable(TCanvas &canvas, const TPixel32 &tableColor,
                              const TPixel32 &backgroundColor) {
  const int n = 120;
  // the value the table has always been drawn with
  const double pi = 3.1415293;
  const auto rim  = [&](double r, int i) {
    const double angle = 2 * pi * i / n;
    return TCanvasPoint(r * std::cos(angle), r * std::sin(angle));
  };
  double r = 10 * Stage::inch;
  std::vector<TCanvasPoint> disc;
  for (int i = 0; i < n; ++i) disc.push_back(rim(r, i));
  polygon(canvas, disc,
          TCanvasColor::fromBytes(tableColor.r, tableColor.g, tableColor.b));

  TCanvasPath outline;
  outline.addPolygon(disc.data(), disc.size(), false);
  outline.lineTo(disc.front());
  line(canvas, outline, canvasColor(0, 0, 0));

  r *= 0.9;
  const int m = 13;
  std::vector<TCanvasPoint> opening;
  for (int i = n - m; i < n; ++i) opening.push_back(rim(r, i));
  for (int i = 0; i <= m; ++i) opening.push_back(rim(r, i));
  for (int i = n / 2 - m; i <= n / 2 + m; ++i) opening.push_back(rim(r, i));
  polygon(canvas, opening, canvasColor(backgroundColor));
}

//-----------------------------------------------------------------------------

void ViewerOverlay::drawColorCard(TCanvas &canvas, const TRectD &camera,
                                  const TPixel32 &color) {
  fillRect(canvas, camera, canvasColor(color));
}

//-----------------------------------------------------------------------------

void ViewerOverlay::drawCameraBox(TCanvas &canvas, const TRectD &camera,
                                  double pixelSize, CameraLine look) {
  TCanvasPath path;
  border(path, camera, pixelSize);
  const double dx = 0.05 * camera.x0, dy = 0.05 * camera.y0;
  segment(path, TPointD(-dx, -dy), TPointD(dx, dy));
  segment(path, TPointD(-dx, dy), TPointD(dx, -dy));
  line(canvas, path, cameraColor(look),
       look == CameraLine::Reference ? 0xFFFC : 0xCCCC);
}

void ViewerOverlay::drawCameraName(TCanvas &canvas, const TRectD &camera,
                                   const std::string &name, CameraLine look,
                                   const TextPainter &text) {
  if (text)
    text(canvas, camera.getP01() + TPointD(0, 4), 2, name, cameraColor(look));
}

void ViewerOverlay::drawSubCamera(TCanvas &canvas, const TRectD &rect,
                                  double pixelSize) {
  TCanvasPath path;
  border(path, rect, pixelSize);
  line(canvas, path, canvasColor(1.0, 0.0, 1.0), 0xCCCC);
}

//-----------------------------------------------------------------------------

void ViewerOverlay::drawSafeAreas(TCanvas &canvas, const TRectD &camera,
                                  const std::vector<SafeArea> &areas) {
  const double ux = 0.5 * camera.getLx(), uy = 0.5 * camera.getLy();
  for (const SafeArea &area : areas) {
    const double x = ux * (0.01 * area.width), y = uy * (0.01 * area.height);
    line(canvas, rectPath(TRectD(-x, -y, x, y)), canvasColor(area.color),
         0xCCCC);
  }
}

void ViewerOverlay::drawCameraGuide(TCanvas &canvas, const TRectD &rect) {
  if (rect.isEmpty()) return;
  line(canvas, rectPath(rect), canvasColor(0.0, 0.8, 1.0), 0xF0F0);
}

//-----------------------------------------------------------------------------

void ViewerOverlay::drawCameraMask(TCanvas &canvas, const TRectD &deviceRect,
                                   const TRectD &camera,
                                   const TPixel32 &maskColor) {
  const TCanvasAffine &m = canvas.transform();
  // the smallest rectangle that covers deviceRect, in current coordinates
  const TRectD bounds =
      TAffine(m.a11, m.a12, m.a13, m.a21, m.a22, m.a23).inv() * deviceRect;
  const TCanvasColor color =
      TCanvasColor::fromBytes(maskColor.r, maskColor.g, maskColor.b);

  if (!camera.overlaps(bounds)) {
    fillRect(canvas, bounds, color);
    return;
  }
  if (bounds.x0 <= camera.x0)
    fillRect(canvas, TRectD(bounds.x0, bounds.y0, camera.x0, bounds.y1), color);
  if (camera.x1 <= bounds.x1)
    fillRect(canvas, TRectD(camera.x1, bounds.y0, bounds.x1, bounds.y1), color);
  if (camera.x0 < bounds.x1 && camera.x1 > bounds.x0) {
    const double xa = std::max(camera.x0, bounds.x0);
    const double xb = std::min(camera.x1, bounds.x1);
    if (bounds.y0 < camera.y0)
      fillRect(canvas, TRectD(xa, bounds.y0, xb, camera.y0), color);
    if (camera.y1 < bounds.y1)
      fillRect(canvas, TRectD(xa, camera.y1, xb, bounds.y1), color);
  }
}

//-----------------------------------------------------------------------------

void ViewerOverlay::drawGuides(TCanvas &canvas, const TRectD &visible,
                               double scale, const Guides &guides) {
  if (guides.xs.empty() && guides.ys.empty()) return;
  // a grid with 4 to 20 pixels from line to line
  double step = 10;
  scale       = std::abs(scale);
  if (scale * step < 4)
    while (scale > 0 && scale * step < 4) step *= 5;
  else if (scale * step > 20)
    while (scale * step > 20) step *= 0.2;

  const double x0 = lowerIndex(visible.x0, step) * step;
  const double x1 = upperIndex(visible.x1, step) * step;
  const double y0 = lowerIndex(visible.y0, step) * step;
  const double y1 = upperIndex(visible.y1, step) * step;

  TCanvasPath path;
  for (double x : guides.xs) segment(path, TPointD(x, y0), TPointD(x, y1));
  for (double y : guides.ys) segment(path, TPointD(x0, y), TPointD(x1, y));
  line(canvas, path, canvasColor(0.7, 0.7, 0.7), 0xAAAA);
}

//-----------------------------------------------------------------------------

void ViewerOverlay::drawFieldGuide(TCanvas &canvas, int size,
                                   double aspectRatio,
                                   const TextPainter &text) {
  const int n     = std::max(size, 4);
  const double lx = 0.5 * n * Stage::inch, ly = lx / aspectRatio;
  const double ux = lx / n, uy = ly / n;
  const TCanvasColor color = canvasColor(.4, .4, .4);

  TCanvasPath path;
  for (int i = -n; i <= n; ++i) {
    segment(path, TPointD(i * ux, -n * uy), TPointD(i * ux, n * uy));
    segment(path, TPointD(-n * ux, i * uy), TPointD(n * ux, i * uy));
  }
  segment(path, TPointD(-n * ux, -n * uy), TPointD(n * ux, n * uy));
  segment(path, TPointD(-n * ux, n * uy), TPointD(n * ux, -n * uy));
  line(canvas, path, color);

  if (!text) return;
  const TPointD delta = 0.03 * TPointD(ux, uy);
  for (int i = 1; i <= n; ++i) {
    const std::string s = std::to_string(i);
    text(canvas, TPointD(0, i * uy) + delta, 1, s, color);
    text(canvas, TPointD(0, -i * uy) + delta, 1, s, color);
    text(canvas, TPointD(-i * ux, 0) + delta, 1, s, color);
    text(canvas, TPointD(i * ux, 0) + delta, 1, s, color);
  }
}

//-----------------------------------------------------------------------------

void ViewerOverlay::drawLevelBox(TCanvas &canvas, const TRectD &box,
                                 const TPixel32 &color) {
  fillRect(canvas, box, canvasColor(color));
}

void ViewerOverlay::drawPreviewPending(TCanvas &canvas, const TRectD &camera) {
  const TCanvasColor red = canvasColor(1, 0, 0);
  line(canvas, rectPath(camera), red);
  line(canvas, rectPath(camera.enlarge(5)), red);
}

//-----------------------------------------------------------------------------

void ViewerOverlay::drawMotionPath(TCanvas &canvas, const MotionPath &motion,
                                   const TextPainter &text) {
  const TCanvasColor color =
      motion.selected ? canvasColor(1.0, 0.5, 0) : canvasColor(1, 0, 1);

  TCanvasPath path;
  for (std::size_t i = 0; i < motion.line.size(); ++i)
    i == 0 ? path.moveTo(point(motion.line[i]))
           : path.lineTo(point(motion.line[i]));
  line(canvas, path, color, motion.selected ? 0x18FF : 0xCCCC);

  if (text)
    for (std::size_t i = 0; i < motion.points.size(); ++i)
      text(canvas, motion.points[i], 1, std::to_string(i), color);

  if (!motion.hasCentre) return;
  canvas.save();
  canvas.concat(TCanvasAffine(motion.centre.a11, motion.centre.a12,
                              motion.centre.a13, motion.centre.a21,
                              motion.centre.a22, motion.centre.a23));
  TCanvasPen pen;
  pen.unit  = TCanvasPen::Unit::Local;
  pen.cap   = TCanvasPen::Cap::Round;
  pen.width = 2 * motion.centreRadius * canvas.pixelSize();
  TCanvasPaint paint(color);
  paint.antialias = false;
  canvas.strokePath(TCanvasPath().moveTo({0, 0}), pen, paint);
  canvas.restore();
}

//-----------------------------------------------------------------------------

void ViewerOverlay::drawLocatorCross(TCanvas &canvas) {
  TCanvasPath path;
  segment(path, TPointD(-4, 0), TPointD(5, 0));
  segment(path, TPointD(0, -4), TPointD(0, 5));
  line(canvas, path, canvasColor(1.0, 0.0, 0.0));
}

//-----------------------------------------------------------------------------

void ViewerOverlay::drawStatus(TCanvas &canvas, const TPointD &topLeft,
                               double scale,
                               const std::vector<std::string> &lines,
                               const TextPainter &text) {
  if (!text) return;
  canvas.save();
  canvas.concat(TCanvasAffine::scale(scale, scale));
  for (std::size_t i = 0; i < lines.size(); ++i)
    text(canvas, TPointD(topLeft.x / scale, topLeft.y / scale - i * 10.0), 1,
         lines[i], canvasColor(1.0, 0.0, 0.0));
  canvas.restore();
}
