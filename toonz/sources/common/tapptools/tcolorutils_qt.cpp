// The overload of TColorUtils::buildColorChipPalette() that keeps QList and
// QPair in its interface (step 10g of doc/nexttoonz_core_noqt.md): built
// with Qt only, it appends what the std::vector one finds.

#include "tcolorutils.h"

#include <QList>
#include <QPair>

void TColorUtils::buildColorChipPalette(QList<QPair<TPixel32, TPoint>> &palette,
                                        const TRaster32P &raster,
                                        int maxColorCount,
                                        const TPixel32 &gridColor,
                                        const int gridLineWidth,
                                        const int colorChipOrder) {
  std::vector<std::pair<TPixel32, TPoint>> chips;
  buildColorChipPalette(chips, raster, maxColorCount, gridColor,
                        gridLineWidth, colorChipOrder);
  for (const auto &chip : chips)
    palette.append(qMakePair(chip.first, chip.second));
}
