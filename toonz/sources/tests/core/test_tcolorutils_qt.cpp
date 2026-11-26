// TColorUtils::buildColorChipPalette() against its code before step 10g of
// doc/nexttoonz_core_noqt.md (legacy/legacy_tcolorutils.cpp, with QPoint,
// QRect, QList and QMap): on charts of colour chips framed by grid lines,
// the same chips, in the same order, for every chip order.

#include <gtest/gtest.h>

#include "tcolorutils.h"
#include "legacy/legacy_tcolorutils.h"

#include <random>

namespace {

// A chart: grid lines of gridColor, lineWidth wide, around cells of random
// sizes filled with random colours (a few transparent or noisy, which must
// not become chips).
TRaster32P makeChart(std::mt19937 &rng, const TPixel32 &gridColor,
                     int lineWidth) {
  std::uniform_int_distribution<int> cell(18, 45), channel(0, 255),
      kind(0, 9);
  TRaster32P ras(320, 240);
  ras->fill(TPixel32::White);
  std::vector<int> xs(1, 4), ys(1, 4);
  while (xs.back() < ras->getLx() - 50) xs.push_back(xs.back() + cell(rng));
  while (ys.back() < ras->getLy() - 50) ys.push_back(ys.back() + cell(rng));
  for (size_t j = 0; j + 1 < ys.size(); ++j)
    for (size_t i = 0; i + 1 < xs.size(); ++i) {
      int k = kind(rng);
      TPixel32 c(channel(rng), channel(rng), channel(rng), 255);
      if (k == 0) c = TPixel32::Transparent;
      for (int y = ys[j]; y < ys[j + 1]; ++y)
        for (int x = xs[i]; x < xs[i + 1]; ++x) {
          TPixel32 p = c;
          if (k == 1 && (x + y) % 7 == 0) p = TPixel32::Black;  // noisy
          ras->pixels(y)[x] = p;
        }
    }
  // the grid on top
  for (int x : xs)
    for (int y = ys.front(); y < ys.back() + lineWidth; ++y)
      for (int w = 0; w < lineWidth; ++w) ras->pixels(y)[x + w] = gridColor;
  for (int y : ys)
    for (int x = xs.front(); x < xs.back() + lineWidth; ++x)
      for (int w = 0; w < lineWidth; ++w) ras->pixels(y + w)[x] = gridColor;
  return ras;
}

}  // namespace

TEST(ColorChipPaletteQt, SameChipsAsBefore) {
  std::mt19937 rng(20261125);
  const TPixel32 gridColor(20, 20, 20, 255);
  int found = 0;
  for (int chart = 0; chart < 24; ++chart) {
    int lineWidth  = 1 + chart % 3;
    TRaster32P ras = makeChart(rng, gridColor, lineWidth);
    for (int order = 0; order < 3; ++order)
      for (int maxCount : {3, 1000}) {
        SCOPED_TRACE("chart " + std::to_string(chart) + " order " +
                     std::to_string(order) + " max " +
                     std::to_string(maxCount));
        QList<QPair<TPixel32, TPoint>> before;
        legacyBuildColorChipPalette(before, ras, maxCount, gridColor,
                                    lineWidth, order);
        std::vector<std::pair<TPixel32, TPoint>> after;
        TColorUtils::buildColorChipPalette(after, ras, maxCount, gridColor,
                                           lineWidth, order);
        ASSERT_EQ(after.size(), size_t(before.size()));
        for (size_t i = 0; i < after.size(); ++i) {
          EXPECT_EQ(after[i].first, before[int(i)].first);
          EXPECT_EQ(after[i].second, before[int(i)].second);
        }
        found += int(after.size());
      }
  }
  EXPECT_GT(found, 100);  // the charts do have chips to find
}
