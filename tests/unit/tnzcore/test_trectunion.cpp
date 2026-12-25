// TRectUnion (trectunion.h, step 10f of doc/nexttoonz_core_noqt.md), the
// union of rectangles that replaced QRegion in the fx cache. Here: the
// operations on small cases, in both builds and the iPad simulator. The
// build with Qt also compares it with QRegion on random sequences
// (test_trectunion_qt.cpp).

#include <gtest/gtest.h>

#include "trectunion.h"

namespace {

// rectangles are inclusive: TRect(0, 0, 9, 9) is 10 x 10
const TRect kA(0, 0, 9, 9);
const TRect kB(5, 5, 14, 14);

bool disjoint(const TRectUnion &u) {
  const std::vector<TRect> &r = u.rects();
  for (size_t i = 0; i < r.size(); ++i) {
    if (r[i].isEmpty()) return false;
    for (size_t j = i + 1; j < r.size(); ++j)
      if (!(r[i] * r[j]).isEmpty()) return false;
  }
  return true;
}

}  // namespace

TEST(RectUnion, EmptyHasNothing) {
  TRectUnion u;
  EXPECT_TRUE(u.isEmpty());
  EXPECT_EQ(u.area(), 0);
  EXPECT_TRUE(u.boundingRect().isEmpty());
  EXPECT_FALSE(u.intersects(kA));
  EXPECT_FALSE(u.contains(kA));
  EXPECT_TRUE(u.contains(TRect()));  // the empty rect is in anything
  EXPECT_TRUE(TRectUnion(TRect()).isEmpty());
}

TEST(RectUnion, OverlappingRectsCountOnce) {
  TRectUnion u;
  u += kA;
  u += kB;
  EXPECT_TRUE(disjoint(u));
  EXPECT_EQ(u.area(), 100 + 100 - 25);
  EXPECT_EQ(u.boundingRect(), TRect(0, 0, 14, 14));
  EXPECT_TRUE(u.contains(kA));
  EXPECT_TRUE(u.contains(kB));
  EXPECT_FALSE(u.contains(TRect(0, 0, 14, 14)));  // the corners are out
  EXPECT_FALSE(u.contains(TPoint(14, 0)));
  EXPECT_TRUE(u.contains(TPoint(14, 14)));

  u += kA;  // adding again changes nothing
  EXPECT_EQ(u.area(), 175);
}

TEST(RectUnion, SubtractingLeavesTheRest) {
  TRectUnion u(kA);
  u -= TRect(3, 3, 6, 6);  // a hole
  EXPECT_TRUE(disjoint(u));
  EXPECT_EQ(u.area(), 100 - 16);
  EXPECT_FALSE(u.contains(TPoint(4, 4)));
  EXPECT_TRUE(u.contains(TPoint(2, 4)));
  EXPECT_EQ(u.boundingRect(), kA);
  EXPECT_TRUE(u.intersects(TRect(3, 3, 6, 6)) == false);
  EXPECT_TRUE(u.intersects(TRect(2, 2, 6, 6)));

  u -= kA;
  EXPECT_TRUE(u.isEmpty());
}

TEST(RectUnion, IntersectedClips) {
  TRectUnion u;
  u += kA;
  u += TRect(20, 0, 29, 9);
  TRectUnion clipped = u.intersected(TRect(5, 0, 24, 4));
  EXPECT_EQ(clipped.area(), 5 * 5 + 5 * 5);
  EXPECT_EQ(clipped.boundingRect(), TRect(5, 0, 24, 4));
  EXPECT_FALSE(clipped.contains(TPoint(15, 2)));
  EXPECT_TRUE(u.intersected(TRect(12, 0, 17, 9)).isEmpty());
}

TEST(RectUnion, UnionsIntersectWhenAPointIsShared) {
  TRectUnion a(kA), b(TRect(10, 10, 12, 12)), c(TRect(9, 9, 9, 9));
  EXPECT_FALSE(a.intersects(b));
  EXPECT_TRUE(a.intersects(c));
  EXPECT_FALSE(a.intersects(TRectUnion()));
}

// The cache's use: lattice cells added and released one by one.
TEST(RectUnion, LatticeCells) {
  const int step = 64;
  TRectUnion u;
  for (int y = 0; y < 4; ++y)
    for (int x = 0; x < 4; ++x)
      u += TRect(TPoint(x * step, y * step), TDimension(step, step));
  EXPECT_TRUE(u.contains(TRect(0, 0, 4 * step - 1, 4 * step - 1)));
  u -= TRect(TPoint(step, step), TDimension(step, step));
  EXPECT_FALSE(u.contains(TRect(0, 0, 4 * step - 1, 4 * step - 1)));
  EXPECT_EQ(u.area(), 15LL * step * step);
  EXPECT_TRUE(disjoint(u));
}
