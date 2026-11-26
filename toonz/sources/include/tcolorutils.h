#pragma once

#ifndef COLORCLUSTERIZE_INCLUDED
#define COLORCLUSTERIZE_INCLUDED

//------------------------------------------------------------------------------
#include <set>
// #include "tpixel.h"
#include "traster.h"

#include <utility>
#include <vector>

// QList and QPair in the overload that keeps the old interface, defined in
// tcolorutils_qt.cpp with Qt only (step 10g of doc/nexttoonz_core_noqt.md).
template <typename T>
class QList;
template <class T1, class T2>
struct QPair;

#undef DVAPI
#undef DVVAR
#ifdef TAPPTOOLS_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

namespace TColorUtils {

/*-- Combine similar colors into one style --*/
DVAPI void buildPalette(std::set<TPixel32> &palette, const TRaster32P &raster,
                        int maxColorCount);
/*-- Make each different pixel color a separate style --*/
DVAPI void buildPrecisePalette(std::set<TPixel32> &palette,
                               const TRaster32P &raster, int maxColorCount);
//  pick up color chip surrounded by frames with specified color
DVAPI void buildColorChipPalette(
    std::vector<std::pair<TPixel32, TPoint>> &palette,
    const TRaster32P &raster, int maxColorCount, const TPixel32 &gridColor,
    const int gridLineWidth, const int colorChipOrder);
// with Qt only (tcolorutils_qt.cpp)
DVAPI void buildColorChipPalette(QList<QPair<TPixel32, TPoint>> &palette,
                                 const TRaster32P &raster, int maxColorCount,
                                 const TPixel32 &gridColor,
                                 const int gridLineWidth,
                                 const int colorChipOrder);
}  // namespace TColorUtils

//------------------------------------------------------------------------------

#endif
