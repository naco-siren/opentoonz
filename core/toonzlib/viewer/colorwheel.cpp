// HexagonalColorWheel of toonzqt/styleeditor.cpp without the window, since
// step 8 of doc/nexttoonz_phase3_canvas.md. The arithmetic, floats and all,
// is as it was there: a click picks the same colour.

#include "toonz/viewer/colorwheel.h"

#include "canvas/tcanvas.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <vector>

namespace {

int rounded(double x) { return (int)std::floor(x + 0.5); }

// Whether \p pos is in the polygon with its corners on whole pixels.
bool contains(const TPointD *points, int count, const TPointD &origin,
              const TPoint &pos) {
  bool inside = false;
  for (int i = 0; i < count; ++i) {
    TPointD p = origin + points[i], q = origin + points[(i + 1) % count];
    int x1 = rounded(p.x), y1 = rounded(p.y);
    int x2 = rounded(q.x), y2 = rounded(q.y);
    if (y1 == y2) continue;
    if (y2 < y1) std::swap(x1, x2), std::swap(y1, y2);
    if (pos.y < y1 || pos.y >= y2) continue;
    const double x = x1 + (x2 - x1) / double(y2 - y1) * (pos.y - y1);
    if (x <= pos.x) inside = !inside;
  }
  return inside;
}

// The hue at full saturation and value.
TCanvasColor pureColor(int hue) {
  const double h = hue / 60.0;
  const int i    = (int)h;
  const double f = h - i;
  const float up = (float)f, down = (float)(1 - f);
  switch (i) {
  case 0:
    return TCanvasColor(1, up, 0);
  case 1:
    return TCanvasColor(down, 1, 0);
  case 2:
    return TCanvasColor(0, 1, up);
  case 3:
    return TCanvasColor(0, down, 1);
  case 4:
    return TCanvasColor(up, 0, 1);
  default:
    return TCanvasColor(1, 0, down);
  }
}

void fan(TCanvas &canvas, std::vector<TCanvasPoint> points,
         std::vector<TCanvasColor> colors) {
  TCanvasMesh mesh;
  mesh.mode        = TCanvasMesh::Mode::TriangleFan;
  mesh.positions   = std::move(points);
  mesh.colors      = std::move(colors);
  mesh.smoothEdges = false;
  TCanvasPaint paint(TCanvasColor(1, 1, 1));
  paint.antialias = false;
  canvas.drawMesh(mesh, paint);
}

void mark(TCanvas &canvas, const TPointD &pos, const TCanvasColor &color) {
  TCanvasPath path;
  path.moveTo(TCanvasPoint(pos.x - 3, pos.y - 3))
      .lineTo(TCanvasPoint(pos.x + 3, pos.y - 3))
      .lineTo(TCanvasPoint(pos.x + 3, pos.y + 3))
      .lineTo(TCanvasPoint(pos.x - 3, pos.y + 3))
      .close();
  TCanvasPaint paint(color);
  paint.antialias = false;
  canvas.strokePath(path, TCanvasPen(), paint);
}

}  // namespace

//=============================================================================

// QColor::fromHsvF() and red(), green(), blue(): 16 bits a channel in between
TPixel32 ColorWheel::toPixel(const Color &color, int matte) {
  const int hue        = rounded(color.hue / 360. * 36000);
  const int saturation = rounded(color.saturation / 100. * 65535);
  const int value      = rounded(color.value / 100. * 65535);
  int r = value, g = value, b = value;
  if (saturation != 0) {
    const double h = hue == 36000 ? 0 : hue / 6000., s = saturation / 65535.,
                 v = value / 65535.;
    const int i    = (int)h;
    const double f = h - i;
    const int p    = rounded(v * (1 - s) * 65535);
    const int q    = rounded(v * (1 - s * f) * 65535);
    const int t    = rounded(v * (1 - s * (1 - f)) * 65535);
    switch (i) {
    case 0:
      g = t, b = p;
      break;
    case 1:
      r = q, b = p;
      break;
    case 2:
      r = p, b = t;
      break;
    case 3:
      r = p, g = q;
      break;
    case 4:
      r = t, g = p;
      break;
    default:
      g = p, b = q;
      break;
    }
  }
  // (of 65535 to of 255, to the nearest: qt_div_257())
  const auto byte = [](int x) { return (x + 128 - ((x + 128) >> 8)) >> 8; };
  return TPixel32(byte(r), byte(g), byte(b), matte);
}

// QColor::hue(), saturationF(), valueF()
ColorWheel::Color ColorWheel::fromPixel(const TPixel32 &pixel) {
  const double r = pixel.r / 255., g = pixel.g / 255., b = pixel.b / 255.;
  const double most = std::max({r, g, b}), delta = most - std::min({r, g, b});
  Color color;
  color.value = rounded(rounded(most * 65535) / 65535. * 100);
  if (delta == 0) return color;
  double hue = r == most   ? (g - b) / delta
               : g == most ? 2 + (b - r) / delta
                           : 4 + (r - g) / delta;
  hue *= 60;
  if (hue < 0) hue += 360;
  color.hue        = rounded(hue * 100) / 100;
  color.saturation = rounded(rounded(delta / most * 65535) / 65535. * 100);
  return color;
}

//=============================================================================

ColorWheel::Layout::Layout(const TDimension &size) : m_size(size) {
  const int w = size.lx, h = size.ly;
  const float d = (w - 5.0f) / 2.5f;
  if (d * 1.732f < h) {
    m_edge   = d;
    m_height = m_edge * 0.866f;
    m_origin = TPointD(0, ((float)h - m_height * 2.0f) / 2.0f);
  } else {
    m_edge   = (float)h / 1.732f;
    m_height = (float)h / 2.0f;
    m_origin = TPointD(((float)w - (m_edge * 2.5f + 5.0f)) / 2.0f, 0);
  }

  m_wheel[0] = TPointD(m_edge, m_height);
  m_wheel[1] = TPointD(m_edge * 0.5f, 0);
  m_wheel[2] = TPointD(0, m_height);
  m_wheel[3] = TPointD(m_edge * 0.5f, m_height * 2.0f);
  m_wheel[4] = TPointD(m_edge * 1.5f, m_height * 2.0f);
  m_wheel[5] = TPointD(m_edge * 2.0f, m_height);
  m_wheel[6] = TPointD(m_edge * 1.5f, 0);

  m_triangle[0] = TPointD(m_wheel[6].x + 5.0, 0);
  m_triangle[1] = TPointD(m_triangle[0].x + m_edge, m_height * 2.0f);
  m_triangle[2] = TPointD(m_triangle[1].x, 0);
}

//-----------------------------------------------------------------------------

ColorWheel::Part ColorWheel::Layout::partAt(const TPoint &pos) const {
  if (contains(m_wheel + 1, 6, m_origin, pos)) return Part::Wheel;
  if (contains(m_triangle, 3, m_origin, pos)) return Part::Triangle;
  return Part::None;
}

//-----------------------------------------------------------------------------

ColorWheel::Color ColorWheel::Layout::pick(Part part, const TPoint &pos,
                                           Color color) const {
  if (part == Part::Wheel) {
    const TPointD p = TPointD(pos.x, pos.y) - (m_wheel[0] + m_origin);
    double angle    = std::atan2(-p.y, p.x) * 360.0 / (2 * M_PI);
    if (angle < 0) angle += 360;
    const float theta = (float)angle;
    float phi         = theta;
    while (phi >= 60.0f) phi -= 60.0f;
    phi -= 30.0f;
    // from the centre to the edge of the wheel, where the saturation is 100
    const float d = m_height / cosf(phi / 180.0f * 3.1415f);

    color.hue        = std::min((int)theta, 359);
    color.saturation = (int)(std::min(norm(p) / d, 1.0) * 100.0f);
  } else if (part == Part::Triangle) {
    const TPointD p  = m_triangle[1] + m_origin - TPointD(pos.x, pos.y);
    color.saturation = color.value = 0;
    if (p.y > 0) {
      const float v    = std::min((float)(p.y / (m_height * 2.0f)), 1.0f);
      const float s    = p.x / (m_edge * v);
      color.value      = (int)(v * 100.0f);
      color.saturation = (int)(std::min(std::max(s, 0.0f), 1.0f) * 100.0f);
    }
  }
  return color;
}

//-----------------------------------------------------------------------------

void ColorWheel::Layout::draw(TCanvas &canvas, const Color &color) const {
  const float s = (float)color.saturation / 100.0f;
  const float v = (float)color.value / 100.0f;

  canvas.save();
  canvas.concat(TCanvasAffine(1, 0, m_origin.x, 0, -1, m_size.ly - m_origin.y));

  const auto at = [](const TPointD &p) { return TCanvasPoint(p.x, p.y); };
  std::vector<TCanvasPoint> points;
  for (int i : {0, 1, 2, 3, 4, 5, 6, 1}) points.push_back(at(m_wheel[i]));
  fan(canvas, points,
      {TCanvasColor(v, v, v), TCanvasColor(0, v, 0), TCanvasColor(0, v, v),
       TCanvasColor(0, 0, v), TCanvasColor(v, 0, v), TCanvasColor(v, 0, 0),
       TCanvasColor(v, v, 0), TCanvasColor(0, v, 0)});
  fan(canvas, {at(m_triangle[0]), at(m_triangle[1]), at(m_triangle[2])},
      {pureColor(color.hue), TCanvasColor(0, 0, 0), TCanvasColor(1, 1, 1)});

  // The hues go round counterclockwise.
  const int h     = 360 - color.hue;
  const float phi = (float)(h % 60 - 30) / 180.0f * 3.1415f;
  const float d   = s * m_height / cosf(phi);
  const double a  = h * M_PI / 180;
  const TCanvasColor ink =
      v > 0.4f ? TCanvasColor(0, 0, 0) : TCanvasColor(1, 1, 1);
  mark(canvas, m_wheel[0] + d * TPointD(std::cos(a), std::sin(a)), ink);
  mark(canvas, m_triangle[1] + TPointD(-m_edge * v * s, -m_height * v * 2.0f),
       ink);
  canvas.restore();
}
