// The pixels of 8 and of 16 bits per channel, built from their channels and
// at once, in the same function, copied, assigned and compared: where they
// were read through a pointer to an integer, the compilers at -O2 read them
// before the channels were written (known issue 145; clang 14, gcc 11 and 13
// on Linux). One of two pixels is taken each time, which keeps the compilers
// from doing it all with constants, and hiding it.

#include <gtest/gtest.h>

#include "tpixel.h"
#include "traster.h"

#include <vector>

namespace {

template <class Pixel>
std::vector<int> channels(const Pixel &pix) {
  return {pix.r, pix.g, pix.b, pix.m};
}

const std::vector<int> kRed{255, 0, 1, 200}, kBlue{0, 7, 255, 100};

template <class Pixel>
class Pixels : public ::testing::Test {
protected:
  // 40 x 40, red, the last three columns blue, channel by channel
  static TRasterPT<Pixel> byChannels() {
    TRasterPT<Pixel> ras(40, 40);
    for (int y = 0; y < 40; ++y)
      for (int x = 0; x < 40; ++x) {
        const std::vector<int> &c = x >= 37 ? kBlue : kRed;
        Pixel &pix                = ras->pixels(y)[x];
        pix.r                     = c[0];
        pix.g                     = c[1];
        pix.b                     = c[2];
        pix.m                     = c[3];
      }
    return ras;
  }
};

typedef ::testing::Types<TPixel32, TPixel64> PixelTypes;
TYPED_TEST_SUITE(Pixels, PixelTypes);

}  // namespace

TYPED_TEST(Pixels, AreAssignedWithTheirChannels) {
  TRasterPT<TypeParam> ras(40, 40);
  {
    const TypeParam red(255, 0, 1, 200), blue(0, 7, 255, 100);
    for (int y = 0; y < ras->getLy(); ++y)
      for (int x = 0; x < ras->getLx(); ++x)
        ras->pixels(y)[x] = x >= 37 ? blue : red;
  }
  for (int x = 0; x < 40; ++x)
    EXPECT_EQ(channels(ras->pixels(20)[x]), x >= 37 ? kBlue : kRed) << x;
}

TYPED_TEST(Pixels, AreCopiedWithTheirChannels) {
  std::vector<TypeParam> row;
  row.reserve(40);
  {
    const TypeParam red(255, 0, 1, 200), blue(0, 7, 255, 100);
    for (int x = 0; x < 40; ++x) row.push_back(x >= 37 ? blue : red);
  }
  for (int x = 0; x < 40; ++x)
    EXPECT_EQ(channels(row[x]), x >= 37 ? kBlue : kRed) << x;
}

TYPED_TEST(Pixels, AreComparedWithTheirChannels) {
  const TRasterPT<TypeParam> ras = this->byChannels();
  int equal = 0, different = 0, notLess = 0, notGreater = 0;
  {
    const TypeParam red(255, 0, 1, 200), blue(0, 7, 255, 100);
    for (int y = 0; y < ras->getLy(); ++y)
      for (int x = 0; x < ras->getLx(); ++x) {
        const TypeParam &pix = ras->pixels(y)[x];
        equal += pix == (x >= 37 ? blue : red);
        different += pix != (x >= 37 ? blue : red);
        notLess += pix >= (x >= 37 ? blue : red);
        notGreater += pix <= (x >= 37 ? blue : red);
      }
  }
  EXPECT_EQ(equal, 1600);
  EXPECT_EQ(different, 0);
  EXPECT_EQ(notLess, 1600);
  EXPECT_EQ(notGreater, 1600);
}
