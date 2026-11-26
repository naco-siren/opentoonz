// TRectUnion (step 10f of doc/nexttoonz_core_noqt.md): a union of integer
// rectangles kept as disjoint rectangles. No Qt.

#include "trectunion.h"

#include <algorithm>

namespace {

inline bool overlap(const TRect &a, const TRect &b) {
  return a.x0 <= b.x1 && b.x0 <= a.x1 && a.y0 <= b.y1 && b.y0 <= a.y1;
}

inline TRect intersection(const TRect &a, const TRect &b) {
  return TRect(std::max(a.x0, b.x0), std::max(a.y0, b.y0),
               std::min(a.x1, b.x1), std::min(a.y1, b.y1));
}

inline long long areaOf(const TRect &r) {
  return r.isEmpty() ? 0 : (long long)r.getLx() * (long long)r.getLy();
}

// The parts of a that are not in b (up to four rectangles: the bands above
// and below b, then the parts left and right of it), appended to out.
void subtractRect(const TRect &a, const TRect &b, std::vector<TRect> &out) {
  if (!overlap(a, b)) {
    out.push_back(a);
    return;
  }
  int y0 = a.y0, y1 = a.y1;
  if (a.y0 < b.y0) {
    out.push_back(TRect(a.x0, a.y0, a.x1, b.y0 - 1));
    y0 = b.y0;
  }
  if (b.y1 < a.y1) {
    out.push_back(TRect(a.x0, b.y1 + 1, a.x1, a.y1));
    y1 = b.y1;
  }
  if (a.x0 < b.x0) out.push_back(TRect(a.x0, y0, b.x0 - 1, y1));
  if (b.x1 < a.x1) out.push_back(TRect(b.x1 + 1, y0, a.x1, y1));
}

}  // namespace

//-----------------------------------------------------------------------------

TRectUnion::TRectUnion(const TRect &rect) {
  if (!rect.isEmpty()) m_rects.push_back(rect);
}

//-----------------------------------------------------------------------------

TRect TRectUnion::boundingRect() const {
  if (m_rects.empty()) return TRect();
  TRect box = m_rects.front();
  for (const TRect &r : m_rects) box += r;
  return box;
}

//-----------------------------------------------------------------------------

long long TRectUnion::area() const {
  long long sum = 0;
  for (const TRect &r : m_rects) sum += areaOf(r);
  return sum;
}

//-----------------------------------------------------------------------------

bool TRectUnion::contains(const TPoint &p) const {
  for (const TRect &r : m_rects)
    if (r.contains(p)) return true;
  return false;
}

//-----------------------------------------------------------------------------

bool TRectUnion::contains(const TRect &rect) const {
  if (rect.isEmpty()) return true;
  // the rectangles are disjoint: rect is covered when the parts of it they
  // hold add up to all of it
  long long covered = 0;
  for (const TRect &r : m_rects)
    if (overlap(r, rect)) covered += areaOf(intersection(r, rect));
  return covered == areaOf(rect);
}

//-----------------------------------------------------------------------------

bool TRectUnion::intersects(const TRect &rect) const {
  if (rect.isEmpty()) return false;
  for (const TRect &r : m_rects)
    if (overlap(r, rect)) return true;
  return false;
}

//-----------------------------------------------------------------------------

bool TRectUnion::intersects(const TRectUnion &other) const {
  for (const TRect &r : other.m_rects)
    if (intersects(r)) return true;
  return false;
}

//-----------------------------------------------------------------------------

TRectUnion TRectUnion::intersected(const TRect &rect) const {
  TRectUnion result;
  if (rect.isEmpty()) return result;
  for (const TRect &r : m_rects)
    if (overlap(r, rect)) result.m_rects.push_back(intersection(r, rect));
  return result;
}

//-----------------------------------------------------------------------------

TRectUnion &TRectUnion::operator+=(const TRect &rect) {
  if (rect.isEmpty()) return *this;
  // add the parts of rect that are not in the union yet
  std::vector<TRect> pieces(1, rect), next;
  for (const TRect &r : m_rects) {
    next.clear();
    for (const TRect &piece : pieces) subtractRect(piece, r, next);
    pieces.swap(next);
    if (pieces.empty()) return *this;
  }
  m_rects.insert(m_rects.end(), pieces.begin(), pieces.end());
  return *this;
}

//-----------------------------------------------------------------------------

TRectUnion &TRectUnion::operator-=(const TRect &rect) {
  if (rect.isEmpty() || m_rects.empty()) return *this;
  std::vector<TRect> kept;
  kept.reserve(m_rects.size());
  for (const TRect &r : m_rects) subtractRect(r, rect, kept);
  m_rects.swap(kept);
  return *this;
}
