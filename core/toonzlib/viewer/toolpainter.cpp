#include "toonz/viewer/toolpainter.h"

#include "tconvert.h"
#include "tcurves.h"
#include "tcurveutil.h"
#include "tmathutil.h"
#include "tpalette.h"
#include "trop.h"
#include "tropcm.h"
#include "tstroke.h"
#include "tvectorcanvas.h"
#include "tvectorimage.h"
#include "tvectorrenderdata.h"

#include <algorithm>
#include <cmath>

namespace {

TCanvasPoint point(const TPointD &p) { return TCanvasPoint(p.x, p.y); }

TCanvasAffine inverse(const TCanvasAffine &t) {
  const double det = t.det();
  return TCanvasAffine(t.a22 / det, -t.a12 / det,
                       (t.a12 * t.a23 - t.a22 * t.a13) / det, -t.a21 / det,
                       t.a11 / det, (t.a21 * t.a13 - t.a11 * t.a23) / det);
}

// How many sides it takes for a circle to stray from the round by less than
// half a pixel.
int slicesFor(double radius, double pixelSize) {
  const double part = pixelSize * 0.5 / radius;
  const double step =
      std::fabs(1.0 - part) <= 1 ? std::acos(1.0 - part) : M_PI_4;
  // a whole number for some radii (six at one pixel), which the last bit of
  // the pixel's size must not turn into one less
  const int slices = (int)(M_2PI / step + 1e-6);
  return std::max(3, slices != 0 ? slices : 2);
}

// The part of a curve between \p from and \p to as a line of segments, by
// forward differencing. (drawStrokeCenterline() of drawutil.h does the same
// for OpenGL.)
void addCurve(TCanvasPath &path, const TQuadratic &curve, double pixelSize,
              double from, double to) {
  to   = std::max(0.0, std::min(to, 1.0));
  from = std::max(0.0, std::min(from, to));

  TQuadratic quad(curve), first, second;
  double newFrom = from;
  if (to != 1.0) {
    quad.split(to, first, second);
    quad    = first;
    newFrom = from / to;
  }
  if (from != 0.0) {
    quad.split(newFrom, first, second);
    quad = second;
  }

  const double h = computeStep(quad, pixelSize);
  if (h < 0 || isAlmostZero(h)) return;

  const TPointD p0 = quad.getP0(), p1 = quad.getP1(), p2 = quad.getP2();
  const TPointD a = p0 - 2 * p1 + p2, b = p0 - p1;
  const double h2 = h * h;
  TPointD p = p0, d2 = 2 * h2 * a, d1 = a * h2 - 2 * b * h;

  path.moveTo(point(p0));
  for (double t = from + h; t < to; t = t + h) {
    p  = p + d1;
    d1 = d1 + d2;
    path.lineTo(point(p));
  }
  path.lineTo(point(p2));
}

}  // namespace

//-----------------------------------------------------------------------------

TToolPainter::TToolPainter(TCanvas &canvas) : TToolPainter(canvas, View()) {}

TToolPainter::TToolPainter(TCanvas &canvas, const View &view)
    : m_canvas(canvas), m_view(view) {}

TToolPainter::~TToolPainter() {
  flush();
  while (m_saved > 0) restore();
}

TCanvas &TToolPainter::canvas() {
  flush();
  return m_canvas;
}

double TToolPainter::pixelSize() const { return m_canvas.pixelSize(); }

double TToolPainter::pixelSize2() const {
  const double size = m_canvas.pixelSize();
  return size * size;
}

//-----------------------------------------------------------------------------

TCanvasPaint TToolPainter::paint() const {
  TCanvasPaint paint(m_style.color);
  paint.antialias = m_style.smooth;
  if (m_style.contrast) paint.blend = TCanvasBlend::Contrast;
  return paint;
}

TCanvasPen TToolPainter::pen() const {
  TCanvasPen pen;
  pen.width = m_style.lineWidth;
  if (m_style.stipple != 0xFFFF) {
    pen.dash = stippleToDash(m_style.stipple);
    for (double &length : pen.dash) length *= m_style.stippleFactor;
  }
  return pen;
}

void TToolPainter::flush() {
  if (!m_lines.isEmpty()) {
    m_canvas.strokePath(m_lines, pen(), paint());
    m_lines.clear();
  }
  if (!m_points.isEmpty()) {
    TCanvasPen dots;
    dots.width = m_style.pointSize;
    dots.cap   = TCanvasPen::Cap::Round;
    m_canvas.strokePath(m_points, dots, paint());
    m_points.clear();
  }
}

//-----------------------------------------------------------------------------

void TToolPainter::save() {
  flush();
  m_canvas.save();
  ++m_saved;
}

void TToolPainter::restore() {
  if (m_saved == 0) return;
  flush();
  m_canvas.restore();
  --m_saved;
}

void TToolPainter::concat(const TAffine &aff) {
  flush();
  m_canvas.concat(
      TCanvasAffine(aff.a11, aff.a12, aff.a13, aff.a21, aff.a22, aff.a23));
}

void TToolPainter::translate(double x, double y) {
  flush();
  m_canvas.concat(TCanvasAffine::translation(x, y));
}

void TToolPainter::scale(double sx, double sy) {
  flush();
  m_canvas.concat(TCanvasAffine::scale(sx, sy));
}

void TToolPainter::rotate(double degrees) {
  flush();
  m_canvas.concat(TCanvasAffine::rotation(degrees));
}

void TToolPainter::resetTransform() {
  const TCanvasAffine &t = m_canvas.transform();
  if (t.det() == 0) return;
  flush();
  m_canvas.concat(inverse(t));
}

TAffine TToolPainter::toVisibleArea() const {
  const TCanvasIRect area = m_canvas.deviceBounds();
  const TCanvasAffine t   = m_canvas.transform();
  const double sx = 2.0 / (area.x1 - area.x0), sy = 2.0 / (area.y1 - area.y0);
  return TAffine(sx, 0, -1 - sx * area.x0, 0, sy, -1 - sy * area.y0) *
         TAffine(t.a11, t.a12, t.a13, t.a21, t.a22, t.a23);
}

TPointD TToolPainter::depth() const {
  const TCanvasAffine &t = m_canvas.transform();
  const double det       = t.det();
  const TPointD &z       = m_view.zAxis;
  if (det == 0) return TPointD();
  return TPointD((t.a22 * z.x - t.a12 * z.y) / det,
                 (t.a11 * z.y - t.a21 * z.x) / det);
}

//-----------------------------------------------------------------------------

void TToolPainter::setColor(const TPixel32 &c) {
  const TCanvasColor color = TCanvasColor::fromBytes(c.r, c.g, c.b, c.m);
  if (color == m_style.color) return;
  flush();
  m_style.color = color;
}

void TToolPainter::setColor(const TPixelD &c) { setColor(c.r, c.g, c.b, c.m); }

void TToolPainter::setColor(double r, double g, double b, double a) {
  const TCanvasColor color((float)r, (float)g, (float)b, (float)a);
  if (color == m_style.color) return;
  flush();
  m_style.color = color;
}

void TToolPainter::setLineWidth(double width) {
  if (width == m_style.lineWidth) return;
  flush();
  m_style.lineWidth = width;
}

void TToolPainter::setPointSize(double size) {
  if (size == m_style.pointSize) return;
  flush();
  m_style.pointSize = size;
}

void TToolPainter::setStipple(unsigned short stipple, int factor) {
  if (stipple == m_style.stipple && factor == m_style.stippleFactor) return;
  flush();
  m_style.stipple       = stipple;
  m_style.stippleFactor = factor;
}

void TToolPainter::setSmooth(bool on) {
  if (on == m_style.smooth) return;
  flush();
  m_style.smooth = on;
}

void TToolPainter::setContrast(bool on) {
  if (on == m_style.contrast) return;
  flush();
  m_style.contrast = on;
}

void TToolPainter::saveStyle() { m_styles.push_back(m_style); }

void TToolPainter::restoreStyle() {
  if (m_styles.empty()) return;
  flush();
  m_style = m_styles.back();
  m_styles.pop_back();
}

//-----------------------------------------------------------------------------

void TToolPainter::pushId(int id) {
  flush();
  m_canvas.pushId(id);
}

void TToolPainter::popId() {
  flush();
  m_canvas.popId();
}

//-----------------------------------------------------------------------------

void TToolPainter::drawSegment(const TPointD &a, const TPointD &b) {
  m_lines.moveTo(point(a)).lineTo(point(b));
}

void TToolPainter::drawCircle(const TPointD &center, double radius) {
  if (radius <= 0) return;
  const int slices  = slicesFor(radius, pixelSize());
  const double step = M_2PI / (double)slices;
  const double c = std::cos(step), s = std::sin(step);

  save();
  translate(center);
  double x = radius, y = 0.0;
  m_lines.moveTo({x, y});
  for (int i = slices - 1; i; --i) {
    const double before = x;
    x                   = c * before - s * y;
    y                   = s * before + c * y;
    m_lines.lineTo({x, y});
  }
  m_lines.lineTo({radius, 0.0});
  restore();
}

void TToolPainter::drawDisk(const TPointD &center, double radius) {
  if (radius <= 0) return;
  flush();
  TCanvasPen dot;
  dot.unit  = TCanvasPen::Unit::Local;
  dot.cap   = TCanvasPen::Cap::Round;
  dot.width = 2 * radius;
  m_canvas.strokePath(TCanvasPath().moveTo(point(center)), dot, paint());
}

void TToolPainter::drawRect(const TRectD &rect) {
  begin(LineLoop);
  vertex(rect.getP00());
  vertex(rect.getP10());
  vertex(rect.getP11());
  vertex(rect.getP01());
  end();
}

void TToolPainter::fillRect(const TRectD &rect) {
  begin(Polygon);
  vertex(rect.getP00());
  vertex(rect.getP10());
  vertex(rect.getP11());
  vertex(rect.getP01());
  end();
}

void TToolPainter::drawPolyline(const std::vector<TPointD> &points) {
  begin(LineStrip);
  for (const TPointD &p : points) vertex(p);
  end();
}

void TToolPainter::drawStrokeCenterline(const TStroke &stroke, double pixelSize,
                                        double from, double to) {
  int c1 = 0, c2 = 0;
  double t1 = 1.0, t2 = 0.0;
  if (stroke.getChunkCount() == 0) return;
  stroke.getChunkAndT(from, c1, t1);
  stroke.getChunkAndT(to, c2, t2);

  if (c1 == c2) {
    if (from != to) addCurve(m_lines, *stroke.getChunk(c1), pixelSize, t1, t2);
    return;
  }
  addCurve(m_lines, *stroke.getChunk(c1), pixelSize, t1, 1.0);
  for (int c = c1 + 1; c < c2; ++c)
    addCurve(m_lines, *stroke.getChunk(c), pixelSize, 0.0, 1.0);
  addCurve(m_lines, *stroke.getChunk(c2), pixelSize, 0.0, t2);
}

//-----------------------------------------------------------------------------

void TToolPainter::drawText(const TPointD &pos, const std::string &text) {
  if (!m_view.shell) return;
  flush();
  m_view.shell->drawText(*this, pos, text);
}

void TToolPainter::drawText(const TPointD &pos, const std::wstring &text) {
  drawText(pos, ::to_string(text));
}

double TToolPainter::textWidth(const std::string &text) const {
  return m_view.shell ? m_view.shell->textWidth(text) : 0;
}

void TToolPainter::drawPixels(const TPointD &anchor, const TPointD &offset,
                              const TCanvasImage &image) {
  flush();
  const TCanvasAffine toDevice = m_canvas.transform();
  const TCanvasIRect bounds    = m_canvas.deviceBounds();
  const TCanvasPoint at        = toDevice * point(anchor);
  if (toDevice.det() == 0 || at.x < bounds.x0 || at.x > bounds.x1 ||
      at.y < bounds.y0 || at.y > bounds.y1)
    return;
  // On whole pixels: the first whose middle is not before the corner.
  const double x = std::ceil(at.x + offset.x - 0.5);
  const double y = std::ceil(at.y + offset.y - 0.5);
  TCanvasImageOptions options;
  options.filter = TCanvasFilter::Nearest;
  m_canvas.drawImage(
      image, inverse(toDevice) * TCanvasAffine::translation(x, y), options);
}

//-----------------------------------------------------------------------------

void TToolPainter::drawImage(const TVectorRenderData &rd,
                             const TVectorImage *image) {
  flush();
  if (tcanvasCanDraw(rd, image))
    tcanvasDraw(m_canvas, rd, image);
  else if (m_view.shell)
    m_view.shell->drawImage(*this, rd, image);
}

void TToolPainter::drawStroke(const TVectorRenderData &rd,
                              const TStroke *stroke) {
  flush();
  if (tcanvasCanDraw(rd, stroke))
    tcanvasDraw(m_canvas, rd, stroke);
  else if (m_view.shell)
    m_view.shell->drawStroke(*this, rd, stroke);
}

void TToolPainter::drawRaster(const TAffine &aff, const TRasterP &raster,
                              bool premultiplied) {
  if (!raster || raster->isEmpty()) return;
  flush();
  TRaster32P pixels = raster;
  if (!pixels) {
    pixels = TRaster32P(raster->getSize());
    TRop::convert(pixels, raster);
  }
  save();
  concat(aff * TTranslation(-0.5 * raster->getLx(), -0.5 * raster->getLy()));
  pixels->lock();
  TCanvasImage image;
  image.pixels        = pixels->getRawData();
  image.width         = pixels->getLx();
  image.height        = pixels->getLy();
  image.rowBytes      = std::ptrdiff_t(pixels->getWrap()) * 4;
  image.premultiplied = premultiplied;
  TCanvasImageOptions options;
  if (m_canvas.pixelSize() <= 1) options.filter = TCanvasFilter::Nearest;
  m_canvas.drawImage(image, TCanvasAffine(), options);
  pixels->unlock();
  restore();
}

void TToolPainter::drawRaster(const TAffine &aff, const TToonzImageP &image) {
  const TRect box = image->getSavebox();
  if (box.isEmpty()) return;
  const TRasterCM32P raster = image->getRaster();
  TRaster32P pixels(raster->getSize());
  TRop::convert(pixels, raster, image->getPalette(), box);
  // the savebox's own centre, from the raster's
  const TPointD center(0.5 * (box.x0 + box.x1 + 1 - raster->getLx()),
                       0.5 * (box.y0 + box.y1 + 1 - raster->getLy()));
  TRect part = box;
  drawRaster(aff * TTranslation(center), pixels->extract(part), true);
}

//-----------------------------------------------------------------------------

void TToolPainter::begin(Shape shape) {
  m_shape = shape;
  m_vertices.clear();
  m_colors.clear();
}

void TToolPainter::vertex(double x, double y) {
  m_vertices.emplace_back(x, y);
  m_colors.push_back(m_style.color);
}

void TToolPainter::end() {
  if (m_vertices.empty()) return;
  if (std::count(m_colors.begin(), m_colors.end(), m_colors[0]) ==
      (int)m_colors.size())
    m_colors.clear();
  if (m_shape == Points) {
    for (const TCanvasPoint &p : m_vertices) m_points.moveTo(p);
  } else if (m_shape == Lines || m_shape == LineStrip || m_shape == LineLoop) {
    endLines();
  } else {
    endMesh();
  }
}

void TToolPainter::endLines() {
  const std::size_t count = m_vertices.size();
  if (count < 2) return;

  if (m_colors.empty()) {
    if (m_shape == Lines) {
      for (std::size_t i = 0; i + 1 < count; i += 2)
        m_lines.moveTo(m_vertices[i]).lineTo(m_vertices[i + 1]);
    } else {
      m_lines.addPolygon(m_vertices.data(), count, m_shape == LineLoop);
    }
    return;
  }

  // Colours that change along the way: segment by segment.
  flush();
  const std::size_t step = m_shape == Lines ? 2 : 1;
  const std::size_t last = m_shape == LineLoop ? count : count - 1;
  for (std::size_t i = 0; i < last; i += step) {
    const std::size_t j = (i + 1) % count;
    TCanvasPaint each   = paint();
    each.color          = m_colors[i];
    if (!(m_colors[i] == m_colors[j])) {
      each.color        = TCanvasColor(1, 1, 1, 1);
      each.shader.kind  = TCanvasShader::Kind::LinearGradient;
      each.shader.p0    = m_vertices[i];
      each.shader.p1    = m_vertices[j];
      each.shader.stops = {{0, m_colors[i]}, {1, m_colors[j]}};
    }
    m_canvas.strokePath(
        TCanvasPath().moveTo(m_vertices[i]).lineTo(m_vertices[j]), pen(), each);
  }
}

void TToolPainter::endMesh() {
  flush();
  TCanvasMesh mesh;
  switch (m_shape) {
  case Triangles:
    mesh.mode = TCanvasMesh::Mode::Triangles;
    break;
  case TriangleFan:
    mesh.mode = TCanvasMesh::Mode::TriangleFan;
    break;
  case Quads:
    mesh.mode = TCanvasMesh::Mode::Quads;
    break;
  case Polygon:
    mesh.mode = TCanvasMesh::Mode::Polygon;
    break;
  default:
    mesh.mode = TCanvasMesh::Mode::TriangleStrip;
    break;
  }
  mesh.positions    = m_vertices;
  mesh.colors       = m_colors;
  mesh.smoothEdges  = false;
  TCanvasPaint fill = paint();
  fill.antialias    = false;
  if (!mesh.colors.empty()) fill.color = TCanvasColor(1, 1, 1, 1);
  m_canvas.drawMesh(mesh, fill);
}
