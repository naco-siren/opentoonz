// buildColorChipPalette() before step 10g of doc/nexttoonz_core_noqt.md,
// for the differential test (test_tcolorutils_qt.cpp).
#pragma once

#include "traster.h"

#include <QList>
#include <QPair>

void legacyBuildColorChipPalette(QList<QPair<TPixel32, TPoint>> &palette,
                                 const TRaster32P &raster, int maxColorCount,
                                 const TPixel32 &gridColor,
                                 const int gridLineWidth,
                                 const int colorChipOrder);
