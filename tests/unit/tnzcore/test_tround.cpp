// The double-to-int helpers of tcommon.h, tutil.h and tgeometry.h (known
// issue 14): in the range of an int they give what they always gave; out of
// it, and for NaN, (int)x was undefined behaviour, INT_MIN on x86-64 and
// saturated (or the low 32 bits, vectorised) on arm64. They saturate now.

#include <gtest/gtest.h>

#include "tcommon.h"
#include "tgeometry.h"
#include "tutil.h"

#include <cmath>
#include <limits>
#include <random>

namespace {

const int kMax = std::numeric_limits<int>::max();
const int kMin = std::numeric_limits<int>::min();
const double kInf = std::numeric_limits<double>::infinity();
const double kNaN = std::numeric_limits<double>::quiet_NaN();

}  // namespace

TEST(Rounding, InTheRangeOfAnIntNothingChanges) {
  std::mt19937 rng(14);
  std::uniform_real_distribution<double> small(-1000.0, 1000.0),
      big(-2.0e9, 2.0e9);
  std::vector<double> xs = {0.0,  -0.0, 0.5,  -0.5, 1.5,  -1.5, 2.5,
                            -2.5, 0.49, -0.49, 7.0, -7.0, 1e-300, -1e-300};
  for (int i = 0; i < 20000; ++i) xs.push_back(small(rng));
  for (int i = 0; i < 20000; ++i) xs.push_back(big(rng));
  for (double x : xs) {
    EXPECT_EQ(tfloor(x), (int)std::floor(x)) << x;
    EXPECT_EQ(tceil(x), (int)std::ceil(x)) << x;
    // as the old expressions computed them
    EXPECT_EQ(tround(x), (int)(x < 0.0 ? x - 0.5 : x + 0.5)) << x;
    EXPECT_EQ(troundp(x), (int)(x + 0.5F)) << x;
    EXPECT_EQ(tsaturatedInt(x), (int)x) << x;
  }
  const TRect r = convert(TRectD(-10.4, -10.6, 20.5, 2.0e9));
  EXPECT_EQ(r, TRect(-9, -10, 21, 2000000000));
}

TEST(Rounding, OutOfTheRangeOfAnIntItSaturates) {
  for (double x : {3.0e9, 1e300, kInf, (double)kMax + 0.75}) {
    EXPECT_EQ(tsaturatedInt(x), kMax) << x;
    EXPECT_EQ(tfloor(x), kMax) << x;
    EXPECT_EQ(tceil(x), kMax) << x;
    EXPECT_EQ(tround(x), kMax) << x;
    EXPECT_EQ(troundp(x), kMax) << x;
  }
  for (double x : {-3.0e9, -1e300, -kInf, (double)kMin - 0.75}) {
    EXPECT_EQ(tsaturatedInt(x), kMin) << x;
    EXPECT_EQ(tfloor(x), kMin) << x;
    EXPECT_EQ(tceil(x), kMin) << x;
    EXPECT_EQ(tround(x), kMin) << x;
    EXPECT_EQ(troundp(x), kMin) << x;
  }
  EXPECT_EQ(tsaturatedInt(kNaN), 0);
  EXPECT_EQ(tfloor(kNaN), 0);
  EXPECT_EQ(tceil(kNaN), 0);
  EXPECT_EQ(tround(kNaN), 0);
  EXPECT_EQ(troundp(kNaN), 0);
  // the edges themselves
  EXPECT_EQ(tfloor((double)kMax), kMax);
  EXPECT_EQ(tceil((double)kMin), kMin);
  EXPECT_EQ(tceil((double)kMax - 0.5), kMax);
  EXPECT_EQ(tfloor((double)kMin + 0.5), kMin);
  // the infinite rectangle of zerary fxs, the same on every processor
  EXPECT_EQ(convert(TConsts::infiniteRectD), TRect(kMin, kMin, kMax, kMax));
}
