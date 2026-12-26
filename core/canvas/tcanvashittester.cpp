#include "canvas/tcanvashittester.h"

#include <algorithm>
#include <cmath>

namespace {

struct Contour {
  std::vector<TCanvasPoint> points;
  bool closed = false;
};

// The path as polylines in device pixels, within a tenth of a pixel of it.
std::vector<Contour> flatten(const TCanvasPath &path,
                             const TCanvasAffine &toDevice) {
  std::vector<Contour> contours;
  std::size_t p   = 0;
  const auto next = [&] { return toDevice * path.points()[p++]; };
  for (TCanvasPath::Verb verb : path.verbs()) {
    switch (verb) {
    case TCanvasPath::MoveTo:
      contours.emplace_back();
      contours.back().points.push_back(next());
      break;
    case TCanvasPath::LineTo:
      contours.back().points.push_back(next());
      break;
    case TCanvasPath::QuadTo: {
      const TCanvasPoint a = contours.back().points.back();
      const TCanvasPoint b = next(), c = next();
      // A piece 1/n of the curve long strays from its chord by at most
      // |a - 2b + c| / (4 n^2).
      const double bend = std::hypot(a.x - 2 * b.x + c.x, a.y - 2 * b.y + c.y);
      const int n = (int)std::min(std::ceil(std::sqrt(bend / 0.4)), 1000.0);
      for (int i = 1; i < n; ++i) {
        const double t = i / (double)n, s = 1 - t;
        contours.back().points.emplace_back(
            s * s * a.x + 2 * s * t * b.x + t * t * c.x,
            s * s * a.y + 2 * s * t * b.y + t * t * c.y);
      }
      contours.back().points.push_back(c);
      break;
    }
    case TCanvasPath::Close:
      contours.back().closed = true;
      break;
    }
  }
  return contours;
}

}  // namespace

//-----------------------------------------------------------------------------

TCanvasHitTester::TCanvasHitTester(const TCanvasIRect &deviceBounds,
                                   const TCanvasAffine &baseToDevice,
                                   const TCanvasPoint &center, double size)
    : TCanvas(baseToDevice)
    , m_bounds(deviceBounds)
    , m_x0(center.x - 0.5 * size)
    , m_y0(center.y - 0.5 * size)
    , m_x1(center.x + 0.5 * size)
    , m_y1(center.y + 0.5 * size) {}

bool TCanvasHitTester::contains(const TCanvasPoint &p) const {
  return m_x0 <= p.x && p.x <= m_x1 && m_y0 <= p.y && p.y <= m_y1;
}

// What is left of the segment between each pair of sides.
bool TCanvasHitTester::touchesSegment(const TCanvasPoint &a,
                                      const TCanvasPoint &b) const {
  double from = 0, to = 1;
  const auto within = [&](double p, double d, double low, double high) {
    if (d == 0) return low <= p && p <= high;
    double t0 = (low - p) / d, t1 = (high - p) / d;
    if (t0 > t1) std::swap(t0, t1);
    from = std::max(from, t0), to = std::min(to, t1);
    return from <= to;
  };
  return within(a.x, b.x - a.x, m_x0, m_x1) &&
         within(a.y, b.y - a.y, m_y0, m_y1);
}

// A convex one: a side of it touches the rectangle, or it lies around it.
bool TCanvasHitTester::touchesPolygon(const TCanvasPoint *points,
                                      std::size_t count) const {
  bool left = false, right = false;
  for (std::size_t i = 0; i < count; ++i) {
    const TCanvasPoint &a = points[i], &b = points[(i + 1) % count];
    if (touchesSegment(a, b)) return true;
    const double side = (b.x - a.x) * (m_y0 - a.y) - (b.y - a.y) * (m_x0 - a.x);
    left |= side > 0, right |= side < 0;
  }
  return left != right;
}

//-----------------------------------------------------------------------------

void TCanvasHitTester::onFillPath(const TCanvasPath &path, TCanvasFillRule rule,
                                  const TCanvasPaint &) {
  if (m_ids.empty()) return;
  int winding = 0;
  for (const Contour &contour : flatten(path, transform())) {
    const std::size_t n = contour.points.size();
    for (std::size_t i = 0; i < n; ++i) {
      const TCanvasPoint &a = contour.points[i];
      const TCanvasPoint &b = contour.points[(i + 1) % n];
      if (touchesSegment(a, b)) {
        m_hit = m_ids.front();
        return;
      }
      // no side touches it: all of the rectangle is where its corner is
      if ((a.y <= m_y0) != (b.y <= m_y0) &&
          a.x + (m_y0 - a.y) * (b.x - a.x) / (b.y - a.y) > m_x0)
        winding += a.y <= m_y0 ? 1 : -1;
    }
  }
  if (rule == TCanvasFillRule::EvenOdd ? winding % 2 != 0 : winding != 0)
    m_hit = m_ids.front();
}

void TCanvasHitTester::onFillPathAndClip(const TCanvasPath &path,
                                         TCanvasFillRule rule,
                                         const TCanvasPaint &paint) {
  onFillPath(path, rule, paint);
}

void TCanvasHitTester::onStrokePath(const TCanvasPath &path,
                                    const TCanvasPen &pen,
                                    const TCanvasPaint &) {
  if (m_ids.empty()) return;
  bool touched = false;
  for (const Contour &contour : flatten(path, transform())) {
    const std::vector<TCanvasPoint> &p = contour.points;
    if (p.size() == 1) {
      if (pen.cap != TCanvasPen::Cap::Round) continue;
      if (pen.unit == TCanvasPen::Unit::Device) {
        touched |= contains(p[0]);
      } else {
        // the disc, cut as the OpenGL canvas cuts it
        const TCanvasAffine &aff = transform();
        TCanvasPoint disc[60];
        for (int i = 0; i < 60; ++i) {
          const double angle = i * 3.14159265358979323846 / 30;
          const double x     = 0.5 * pen.width * std::sin(angle);
          const double y     = 0.5 * pen.width * std::cos(angle);
          disc[i]            = TCanvasPoint(p[0].x + aff.a11 * x + aff.a12 * y,
                                            p[0].y + aff.a21 * x + aff.a22 * y);
        }
        touched |= touchesPolygon(disc, 60);
      }
      continue;
    }
    for (std::size_t i = 0; i + 1 < p.size() && !touched; ++i)
      touched = touchesSegment(p[i], p[i + 1]);
    if (contour.closed && !touched) touched = touchesSegment(p.back(), p[0]);
  }
  if (touched) m_hit = m_ids.front();
}

void TCanvasHitTester::onDrawMesh(const TCanvasMesh &mesh,
                                  const TCanvasPaint &) {
  if (m_ids.empty()) return;
  std::vector<TCanvasPoint> p;
  p.reserve(mesh.positions.size());
  for (const TCanvasPoint &q : mesh.positions) p.push_back(transform() * q);

  bool touched        = false;
  const auto triangle = [&](std::size_t a, std::size_t b, std::size_t c) {
    if (touched) return;
    const TCanvasPoint corners[3] = {p[a], p[b], p[c]};
    touched                       = touchesPolygon(corners, 3);
  };
  switch (mesh.mode) {
  case TCanvasMesh::Mode::Triangles:
    for (std::size_t i = 0; i + 2 < p.size(); i += 3) triangle(i, i + 1, i + 2);
    break;
  case TCanvasMesh::Mode::TriangleStrip:
    for (std::size_t i = 0; i + 2 < p.size(); ++i) triangle(i, i + 1, i + 2);
    break;
  case TCanvasMesh::Mode::Quads:
    for (std::size_t i = 0; i + 3 < p.size(); i += 4) {
      triangle(i, i + 1, i + 2);
      triangle(i, i + 2, i + 3);
    }
    break;
  case TCanvasMesh::Mode::TriangleFan:
  case TCanvasMesh::Mode::Polygon:
    for (std::size_t i = 1; i + 1 < p.size(); ++i) triangle(0, i, i + 1);
    break;
  }
  if (touched) m_hit = m_ids.front();
}

void TCanvasHitTester::onDrawImage(const TCanvasImage &image,
                                   const TCanvasAffine &imageToLocal,
                                   const TCanvasImageOptions &) {
  if (m_ids.empty()) return;
  const TCanvasAffine aff       = transform() * imageToLocal;
  const TCanvasPoint corners[4] = {
      aff * TCanvasPoint(0, 0), aff * TCanvasPoint(image.width, 0),
      aff * TCanvasPoint(image.width, image.height),
      aff * TCanvasPoint(0, image.height)};
  if (touchesPolygon(corners, 4)) m_hit = m_ids.front();
}
