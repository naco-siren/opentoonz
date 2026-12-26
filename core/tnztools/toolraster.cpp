#include "tools/toolraster.h"

#include "tcurves.h"
#include "tstroke.h"

#include <algorithm>
#include <cmath>

namespace {

const TToolRaster *installedRaster = nullptr;

//-----------------------------------------------------------------------------

// x * a / 255, rounded.
inline int mul(int x, int a) {
  const int t = x * a + 128;
  return (t + (t >> 8)) >> 8;
}

inline int toByte(double v) { return tcrop(tround(v * 255.0), 0, 255); }

//-----------------------------------------------------------------------------

// How much of each pixel a closed outline covers: the outline's signed area
// is added to the pixels it crosses, and summed along each row.
class Coverage {
  TRect m_rect;
  std::vector<float> m_area;

  void add(int x, int y, double value) {
    m_area[size_t(y) * (m_rect.getLx() + 2) + x] += float(value);
  }

public:
  // rect must hold the outline.
  explicit Coverage(const TRect &rect)
      : m_rect(rect), m_area(size_t(rect.getLx() + 2) * rect.getLy(), 0.0f) {}

  const TRect &rect() const { return m_rect; }

  void addLine(TPointD a, TPointD b) {
    a -= convert(m_rect.getP00());
    b -= convert(m_rect.getP00());
    double direction = 1;
    if (a.y > b.y) std::swap(a, b), direction = -1;
    if (a.y == b.y) return;
    const double slope = (b.x - a.x) / (b.y - a.y);

    double x        = a.x;
    const int yLast = std::min(m_rect.getLy(), tceil(b.y));
    for (int y = tfloor(a.y); y < yLast; ++y) {
      const double dy    = std::min(y + 1.0, b.y) - std::max(double(y), a.y);
      const double xNext = x + slope * dy, height = direction * dy;
      const double x0 = std::min(x, xNext), x1 = std::max(x, xNext);
      const int first = tfloor(x0), last = std::max(first, tceil(x1) - 1);
      if (first == last) {
        const double right = 1 - (0.5 * (x0 + x1) - first);
        add(first, y, height * right);
        add(first + 1, y, height * (1 - right));
      } else {
        // the area right of the line, pixel by pixel
        const double s = 1 / (x1 - x0);
        double before  = 0;
        for (int i = first; i <= last; ++i) {
          const double l = std::max(x0, double(i)), r = std::min(x1, i + 1.0);
          const double passed = (l - x0) * s, crossed = (r - l) * s;
          const double covered = passed + crossed * (1 - (0.5 * (l + r) - i));
          add(i, y, height * (covered - before));
          before = covered;
        }
        add(last + 1, y, height * (1 - before));
      }
      x = xNext;
    }
  }

  // The coverage of row y (of the raster), 0 to 1. evenOdd: a place the
  // outline goes round twice is outside.
  void row(int y, bool evenOdd, std::vector<double> &out) const {
    const int lx      = m_rect.getLx();
    const float *area = &m_area[size_t(y - m_rect.y0) * (lx + 2)];
    out.resize(lx);
    double sum = 0;
    for (int i = 0; i < lx; ++i) {
      sum += area[i];
      double c = std::abs(sum);
      if (evenOdd) {
        c = std::fmod(c, 2.0);
        if (c > 1) c = 2 - c;
      }
      out[i] = std::min(c, 1.0);
    }
  }
};

//-----------------------------------------------------------------------------

// Calls f(pixel, coverage 1 to 255, x, y) for the pixels of the disk.
template <class F>
void overDisk(const TRaster32P &ras, const TPointD &center, double radius,
              F f) {
  if (radius <= 0) return;
  const TRect box(tfloor(center.x - radius), tfloor(center.y - radius),
                  tceil(center.x + radius), tceil(center.y + radius));
  const TRect visible = box * ras->getBounds();
  if (visible.isEmpty()) return;

  Coverage coverage(box);
  // sides that leave less than a 200th of a pixel out
  const int sides =
      std::max(16, tceil(M_PI / std::acos(1 - std::min(0.5, 0.005 / radius))));
  TPointD last = center + TPointD(radius, 0);
  for (int i = 1; i <= sides; ++i) {
    const double angle = M_2PI * (i % sides) / sides;
    const TPointD p =
        center + radius * TPointD(std::cos(angle), std::sin(angle));
    coverage.addLine(last, p);
    last = p;
  }

  std::vector<double> row;
  ras->lock();
  for (int y = visible.y0; y <= visible.y1; ++y) {
    coverage.row(y, false, row);
    TPixel32 *pix = ras->pixels(y);
    for (int x = visible.x0; x <= visible.x1; ++x)
      if (const int c = toByte(row[x - box.x0])) f(pix[x], c, x, y);
  }
  ras->unlock();
}

//-----------------------------------------------------------------------------

// The opacities of the tip, looked up by the distance from its center.
std::vector<int> opacityTable(const BrushPad &pad, double opacity) {
  const int size = 1024;
  std::vector<int> table(size);
  const auto &stops = pad.m_stops;
  size_t s          = 0;
  for (int i = 0; i < size; ++i) {
    const double t = (i + 0.5) / size;
    while (s + 1 < stops.size() && stops[s + 1].first < t) ++s;
    double v = stops[s].second;
    if (s + 1 < stops.size() && t > stops[s].first)
      v += (stops[s + 1].second - v) * (t - stops[s].first) /
           (stops[s + 1].first - stops[s].first);
    table[i] = tcrop(tround(v * opacity), 0, 255);
  }
  return table;
}

//-----------------------------------------------------------------------------

inline void paintPixel(TPixel32 &pix, int r, int g, int b, int m) {
  pix.r = r + mul(pix.r, 255 - m);
  pix.g = g + mul(pix.g, 255 - m);
  pix.b = b + mul(pix.b, 255 - m);
  pix.m = m + mul(pix.m, 255 - m);
}

// The points of an outline, the curves as lines.
std::vector<TPointD> outlinePoints(const TStroke &stroke,
                                   const TPointD &origin) {
  std::vector<TPointD> points;
  for (int i = 0; i < stroke.getChunkCount(); ++i) {
    const TThickQuadratic *q = stroke.getChunk(i);
    if (points.empty()) points.push_back(q->getP0() - origin);
    const double bend = norm(q->getP0() - 2.0 * q->getP1() + q->getP2());
    const int count   = std::max(1, tceil(std::sqrt(bend * 10)));
    for (int j = 1; j <= count; ++j)
      points.push_back(q->getPoint(double(j) / count) - origin);
  }
  return points;
}

double distance(const TPointD &p, const TPointD &a, const TPointD &b) {
  const TPointD d  = b - a;
  const double len = norm2(d);
  const double t   = len > 0 ? tcrop(((p - a) * d) / len, 0.0, 1.0) : 0.0;
  return norm(p - (a + t * d));
}

}  // namespace

//=============================================================================

const TToolRaster *TToolRaster::instance() {
  static const TToolRaster *own = new TToolRaster;  // never destroyed
  return installedRaster ? installedRaster : own;
}

void TToolRaster::install(const TToolRaster *raster) {
  installedRaster = raster;
}

//-----------------------------------------------------------------------------

void TToolRaster::addTip(const TRaster32P &tips, const BrushPad &pad,
                         const TThickPoint &p, double opacity) const {
  const double radius = p.thick * 0.5;
  if (pad.m_stops.empty() || radius <= 0) return;
  const std::vector<int> table = opacityTable(pad, opacity);
  overDisk(tips, p, radius, [&](TPixel32 &pix, int c, int x, int y) {
    const double d = norm(TPointD(x + 0.5, y + 0.5) - TPointD(p)) / radius;
    const int m    = mul(table[std::min(1023, int(d * 1023 + 0.5))], c);
    pix            = TPixel32(0, 0, 0, m + mul(pix.m, 255 - m));
  });
}

//-----------------------------------------------------------------------------

void TToolRaster::stampDisk(const TRaster32P &tips, const TThickPoint &p,
                            double opacity) const {
  const int full = toByte(opacity);
  overDisk(tips, p, p.thick * 0.5, [&](TPixel32 &pix, int c, int, int) {
    const int m = mul(full, c);
    pix = TPixel32(0, 0, 0,
                   (pix.m * (m + 255 - c) + m * (255 - pix.m) + 127) / 255);
  });
}

//-----------------------------------------------------------------------------

void TToolRaster::paint(const TRasterP &ras, const TRasterP &backup,
                        const TRaster32P &tips, const TPixel32 &color,
                        const TRect &rect, double opacity) const {
  const int full = toByte(opacity);
  TRect area     = rect;
  ras->copy(backup->extract(area), rect.getP00());
  TRaster32P ras32 = ras;
  TRasterGR8P ras8 = ras;
  if (!ras32 && !ras8) return;
  ras->lock();
  for (int y = rect.y0; y <= rect.y1; ++y) {
    const TPixel32 *tip = tips->pixels(y);
    for (int x = rect.x0; x <= rect.x1; ++x) {
      if (!tip[x].m) continue;
      const int m = mul(tip[x].m, full);
      const int r = mul(mul(color.r, tip[x].m), full);
      const int g = mul(mul(color.g, tip[x].m), full);
      const int b = mul(mul(color.b, tip[x].m), full);
      if (ras32)
        paintPixel(ras32->pixels(y)[x], r, g, b, m);
      else {
        TPixelGR8 &pix = ras8->pixels(y)[x];
        const int rest = mul(pix.value, 255 - m);
        // the gray nearest to the color
        pix.value =
            rest + std::max(std::min(r, g), std::min(std::max(r, g), b));
      }
    }
  }
  ras->unlock();
}

//-----------------------------------------------------------------------------

void TToolRaster::erase(const TRasterP &ras, const TRasterP &backup,
                        const TRaster32P &tips, const TRect &rect,
                        double opacity) const {
  if (TRasterGR8P(ras))  // has no matte: the paper is white
    return TToolRaster::paint(ras, backup, tips, TPixel32::White, rect,
                              opacity);
  const int full = toByte(opacity);
  TRect area     = rect;
  ras->copy(backup->extract(area), rect.getP00());
  TRaster32P ras32 = ras;
  if (!ras32) return;
  ras32->lock();
  for (int y = rect.y0; y <= rect.y1; ++y) {
    const TPixel32 *tip = tips->pixels(y);
    TPixel32 *pix       = ras32->pixels(y);
    for (int x = rect.x0; x <= rect.x1; ++x) {
      if (!tip[x].m) continue;
      const int rest = mul(255 - tip[x].m, full) + 255 - full;
      pix[x]         = TPixel32(mul(pix[x].r, rest), mul(pix[x].g, rest),
                                mul(pix[x].b, rest), mul(pix[x].m, rest));
    }
  }
  ras32->unlock();
}

//-----------------------------------------------------------------------------

TRaster32P TToolRaster::fillShape(const TStroke &outline,
                                  const TDimension &size, const TPoint &origin,
                                  bool antialias) const {
  TRaster32P ras(size);
  ras->clear();
  const std::vector<TPointD> points = outlinePoints(outline, convert(origin));
  if (points.size() < 2) return ras;

  TRectD bounds(points[0], points[0]);
  for (const TPointD &p : points) {
    bounds.x0 = std::min(bounds.x0, p.x), bounds.x1 = std::max(bounds.x1, p.x);
    bounds.y0 = std::min(bounds.y0, p.y), bounds.y1 = std::max(bounds.y1, p.y);
  }
  Coverage coverage(TRect(tfloor(bounds.x0), tfloor(bounds.y0),
                          tceil(bounds.x1), tceil(bounds.y1)));
  for (size_t i = 0; i < points.size(); ++i)
    coverage.addLine(points[i], points[(i + 1) % points.size()]);

  ras->lock();
  std::vector<double> row;
  const TRect visible = coverage.rect() * ras->getBounds();
  for (int y = visible.y0; y <= visible.y1; ++y) {
    coverage.row(y, true, row);
    for (int x = visible.x0; x <= visible.x1; ++x) {
      const double c    = row[x - coverage.rect().x0];
      ras->pixels(y)[x] = TPixel32(0, 0, 0,
                                   antialias  ? toByte(c)
                                   : c >= 0.5 ? 255
                                              : 0);
    }
  }

  // the line along the outline
  std::vector<unsigned char> line(size_t(size.lx) * size.ly, 0);
  for (size_t i = 0; i + 1 < points.size(); ++i) {
    const TPointD &a = points[i], &b = points[i + 1];
    const TRect box =
        TRect(tfloor(std::min(a.x, b.x)) - 1, tfloor(std::min(a.y, b.y)) - 1,
              tceil(std::max(a.x, b.x)) + 1, tceil(std::max(a.y, b.y)) + 1) *
        ras->getBounds();
    for (int y = box.y0; y <= box.y1; ++y)
      for (int x = box.x0; x <= box.x1; ++x) {
        const double d       = distance(TPointD(x + 0.5, y + 0.5), a, b);
        const int c          = antialias ? toByte(1 - d) : d <= 0.5 ? 255 : 0;
        unsigned char &there = line[size_t(y) * size.lx + x];
        there                = std::max(int(there), c);
      }
  }
  for (int y = 0; y < size.ly; ++y)
    for (int x = 0; x < size.lx; ++x) {
      const int m   = line[size_t(y) * size.lx + x];
      TPixel32 &pix = ras->pixels(y)[x];
      pix           = TPixel32(0, 0, 0, m + mul(pix.m, 255 - m));
    }
  ras->unlock();
  return ras;
}
