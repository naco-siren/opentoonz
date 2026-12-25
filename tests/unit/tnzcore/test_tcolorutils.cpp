// TColorUtils::buildPalette(): the colours of the pixels whose eight
// neighbours are of the same colour (known issue 91); buildPrecisePalette():
// those of all the pixels inside the border.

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

// TColorUtils::buildPrecisePalette(), "every colour a style" of "pick
// colours from an image": the colours of the pixels inside the border. The
// scan looked at the pixel left of the one it meant, so it took the first
// column, which is border, and never the last column but one: here red and
// green, where it is red and blue. 40 x 40 red, the first column green, the
// last column but one blue.
TEST(TColorUtils, ThePrecisePaletteHasTheColoursInsideTheBorder) {
  TRaster32P ras(40, 40);
  const TPixel32 red(255, 0, 0, 255), green(0, 255, 0, 255),
      blue(0, 0, 255, 255);
  for (int y = 0; y < ras->getLy(); ++y)
    for (int x = 0; x < ras->getLx(); ++x)
      ras->pixels(y)[x] = x == 0 ? green : x == 38 ? blue : red;
  std::set<TPixel32> palette;
  TColorUtils::buildPrecisePalette(palette, ras, 10);
  EXPECT_EQ(palette, (std::set<TPixel32>{red, blue}));
}
