#include "ttextoutlines.h"

#include <atomic>

namespace TTextOutlines {

namespace {
std::atomic<Service *> currentService{nullptr};

// How often the segment from a to b goes round p, up or down across the
// horizontal line through it.
int crossing(const TPointD &a, const TPointD &b, const TPointD &p) {
  if ((a.y <= p.y) == (b.y <= p.y)) return 0;
  const double x = a.x + (p.y - a.y) * (b.x - a.x) / (b.y - a.y);
  if (x <= p.x) return 0;
  return a.y < b.y ? 1 : -1;
}
}  // namespace

//-----------------------------------------------------------------------------

Path Path::transformed(const TAffine &aff) const {
  Path out = *this;
  for (Element &e : out.elements) {
    e.p = aff * e.p;
    if (e.op == Op::Cubic) e.c0 = aff * e.c0, e.c1 = aff * e.c1;
  }
  return out;
}

bool Path::contains(const TPointD &point) const {
  int count = 0;
  TPointD start, at;
  for (const Element &e : elements) {
    switch (e.op) {
    case Op::Move:
      count += crossing(at, start, point);
      start = e.p;
      break;
    case Op::Line:
      count += crossing(at, e.p, point);
      break;
    case Op::Cubic: {
      const int pieces = 32;
      TPointD from     = at;
      for (int i = 1; i <= pieces; ++i) {
        const double t = double(i) / pieces, s = 1 - t;
        const TPointD to = i == pieces
                               ? e.p
                               : s * s * s * at + 3 * s * s * t * e.c0 +
                                     3 * s * t * t * e.c1 + t * t * t * e.p;
        count += crossing(from, to, point);
        from = to;
      }
      break;
    }
    }
    at = e.p;
  }
  count += crossing(at, start, point);
  // each contour adds one or takes one away: odd is odd either way
  return winding ? count != 0 : count % 2 != 0;
}

//-----------------------------------------------------------------------------

Font::~Font() {}
Service::~Service() {}

bool Service::layOut(const Document &, Layout &) const { return false; }

TRasterGR8P Service::picture(const Layout &, TPoint &) const {
  return TRasterGR8P();
}

Service *service() { return currentService.load(); }

Service *setService(Service *service) {
  return currentService.exchange(service);
}

}  // namespace TTextOutlines
