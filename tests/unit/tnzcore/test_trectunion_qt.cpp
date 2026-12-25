// TRectUnion against QRegion, which it replaced in the fx cache (step 10f
// of doc/nexttoonz_core_noqt.md): random sequences of the operations the
// cache uses, from a fixed seed, and after each one every query the cache
// makes must answer the same, point by point.

#include <gtest/gtest.h>

#include "trectunion.h"

#include <QRect>
#include <QRegion>

#include <random>

namespace {

const int kSpan = 40;  // the points tested are [0, kSpan)^2

QRect toQRect(const TRect &r) {
  return QRect(r.x0, r.y0, r.getLx(), r.getLy());
}

TRect randomRect(std::mt19937 &rng) {
  std::uniform_int_distribution<int> pos(-5, kSpan + 4), len(0, 18);
  int x = pos(rng), y = pos(rng);
  // len 0 gives an empty rect, as QRect(x, y, 0, h)
  return TRect(TPoint(x, y), TDimension(len(rng), len(rng)));
}

// QRegion's "every point of rect is in it", as the cache wrote it
bool qtContains(const QRegion &region, const TRect &rect) {
  return QRegion(toQRect(rect)).subtracted(region).isEmpty();
}

void expectSame(const TRectUnion &u, const QRegion &q, std::mt19937 &rng,
                int step) {
  SCOPED_TRACE("after operation " + std::to_string(step));
  ASSERT_EQ(u.isEmpty(), q.isEmpty());
  QRect qb = q.boundingRect();
  TRect tb = u.boundingRect();
  if (!q.isEmpty()) {
    EXPECT_EQ(tb, TRect(qb.left(), qb.top(), qb.right(), qb.bottom()));
  } else {
    EXPECT_TRUE(tb.isEmpty());
  }
  for (int y = -6; y < kSpan + 6; ++y)
    for (int x = -6; x < kSpan + 6; ++x)
      ASSERT_EQ(u.contains(TPoint(x, y)), q.contains(QPoint(x, y)))
          << "point " << x << "," << y;
  for (int i = 0; i < 20; ++i) {
    TRect r = randomRect(rng);
    // An empty rect has no point to share. QRegion::intersects() special
    // cases only the null QRect (0 x 0): with one side 0 its answer depends
    // on where the rect is. The cache never asks with an empty rect (tile
    // rects, lattice cells, overlaps it has checked), so the two are
    // compared on the others.
    if (r.isEmpty())
      EXPECT_FALSE(u.intersects(r));
    else
      EXPECT_EQ(u.intersects(r), q.intersects(toQRect(r)))
          << "rect " << r.x0 << "," << r.y0 << " " << r.getLx() << "x"
          << r.getLy();
    EXPECT_EQ(u.contains(r), qtContains(q, r));
    TRectUnion ui = u.intersected(r);
    QRegion qi    = q.intersected(QRegion(toQRect(r)));
    for (int y = r.y0; y <= r.y1; ++y)
      for (int x = r.x0; x <= r.x1; ++x)
        ASSERT_EQ(ui.contains(TPoint(x, y)), qi.contains(QPoint(x, y)));
    TRectUnion other(r);
    other += randomRect(rng);
    QRegion qother;
    for (const TRect &o : other.rects()) qother += toQRect(o);
    EXPECT_EQ(u.intersects(other), q.intersects(qother));
  }
}

}  // namespace

TEST(RectUnionQt, AnswersAsQRegionDoes) {
  std::mt19937 rng(20261120);
  for (int run = 0; run < 30; ++run) {
    TRectUnion u;
    QRegion q;
    for (int step = 0; step < 25; ++step) {
      TRect r = randomRect(rng);
      // more additions than subtractions, as in the cache
      if (rng() % 3 != 0) {
        u += r;
        q += toQRect(r);
      } else {
        u -= r;
        q -= toQRect(r);
      }
      expectSame(u, q, rng, step);
      if (HasFatalFailure()) return;
    }
  }
}
