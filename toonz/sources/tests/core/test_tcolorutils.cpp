// TColorUtils::buildPalette(): the colours of the pixels whose eight
// neighbours are of the same colour (known issue 91).

#include <gtest/gtest.h>

#include "tcolorutils.h"

#include <set>

namespace {

// 40 x 40, red, the last three columns blue: a blue pixel with blue all
// around is in the last column but one only.
TRaster32P redWithBlueOnTheRight() {
  TRaster32P ras(40, 40);
  const TPixel32 red(255, 0, 0, 255), blue(0, 0, 255, 255);
  for (int y = 0; y < ras->getLy(); ++y)
    for (int x = 0; x < ras->getLx(); ++x)
      ras->pixels(y)[x] = x >= 37 ? blue : red;
  return ras;
}

}  // namespace

// The scan looked at the pixel left of the one it meant (and, for the
// first, at 4 bytes before the raster): the last column but one was never
// looked at, and the blue was left out.
TEST(TColorUtils, ThePaletteHasTheColoursOfTheSolidPixels) {
  std::set<TPixel32> palette;
  TColorUtils::buildPalette(palette, redWithBlueOnTheRight(), 10);
  EXPECT_EQ(palette, (std::set<TPixel32>{TPixel32(255, 0, 0, 255),
                                         TPixel32(0, 0, 255, 255)}));
}
