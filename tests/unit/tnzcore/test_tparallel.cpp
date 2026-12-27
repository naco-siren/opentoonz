// Work shared among threads (tparallel.h), and that what it is used for in
// TRop makes the same pixels with one thread and with many.

#include <gtest/gtest.h>

#include "tcolorstyles.h"
#include "tpalette.h"
#include "tparallel.h"
#include "trop.h"
#include "ttoonzimage.h"

#include <atomic>
#include <cmath>
#include <cstring>
#include <random>
#include <stdexcept>
#include <thread>
#include <vector>

namespace {
struct Threads {
  explicit Threads(int count) { TParallel::setThreadCount(count); }
  ~Threads() { TParallel::setThreadCount(0); }
};
}  // namespace

TEST(Parallel, EachNumberOnce) {
  const Threads threads(6);
  for (int count : {0, 1, 2, 5, 1000}) {
    std::vector<std::atomic<int>> done(count);
    TParallel::forEach(count, [&](int i) { ++done[i]; });
    for (int i = 0; i < count; ++i) ASSERT_EQ(done[i], 1) << i;
  }
}

TEST(Parallel, EachRowOnce) {
  const Threads threads(6);
  for (int rows : {1, 3, 24, 1001}) {
    std::vector<std::atomic<int>> done(rows + 7);
    TParallel::forRows(7, rows + 7, 1 << 20, [&](int from, int to) {
      for (int y = from; y < to; ++y) ++done[y];
    });
    for (int y = 0; y < rows + 7; ++y) ASSERT_EQ(done[y], y < 7 ? 0 : 1) << y;
  }
}

TEST(Parallel, FromInsideAndFromManyThreads) {
  const Threads threads(4);
  std::atomic<int> sum(0);
  std::vector<std::thread> callers;
  for (int k = 0; k < 6; ++k)
    callers.emplace_back([&] {
      for (int round = 0; round < 50; ++round)
        TParallel::forEach(
            8, [&](int) { TParallel::forEach(5, [&](int i) { sum += i; }); });
    });
  for (std::thread &caller : callers) caller.join();
  EXPECT_EQ(sum, 6 * 50 * 8 * 10);
}

TEST(Parallel, WhatIsThrownComesOut) {
  const Threads threads(4);
  std::atomic<int> done(0);
  EXPECT_THROW(TParallel::forEach(100,
                                  [&](int i) {
                                    ++done;
                                    if (i == 40) throw std::runtime_error("");
                                  }),
               std::runtime_error);
  EXPECT_EQ(done, 100);
  TParallel::forEach(100, [&](int) { ++done; });  // and it goes on
  EXPECT_EQ(done, 200);
}

//-----------------------------------------------------------------------------

namespace {

template <class Raster>
void noise(const Raster &ras, std::mt19937 &random) {
  for (int y = 0; y < ras->getLy(); ++y) {
    UCHAR *row = ras->getRawData(0, y);
    for (int x = 0; x < ras->getLx() * ras->getPixelSize(); ++x)
      row[x] = random();
  }
}

// Colours no brighter than their alpha, a third of them clear or full.
void noise32(const TRaster32P &ras, std::mt19937 &random) {
  for (int y = 0; y < ras->getLy(); ++y)
    for (int x = 0; x < ras->getLx(); ++x) {
      const int kind    = random() % 6;
      const int m       = kind == 0 ? 0 : kind == 1 ? 255 : random() % 256;
      ras->pixels(y)[x] = TPixel32(random() % (m + 1), random() % (m + 1),
                                   random() % (m + 1), m);
    }
}

bool same(const TRaster32P &a, const TRaster32P &b) {
  for (int y = 0; y < a->getLy(); ++y)
    if (std::memcmp(a->pixels(y), b->pixels(y), a->getLx() * sizeof(TPixel32)))
      return false;
  return true;
}

// put() on the same picture with one thread and with seven
void expectSame(const TRaster32P &under,
                const std::function<void(const TRaster32P &)> &put,
                const std::string &what) {
  const TRaster32P one = under->clone(), many = under->clone();
  {
    const Threads threads(1);
    put(one);
  }
  {
    const Threads threads(7);
    put(many);
  }
  EXPECT_FALSE(same(one, under)) << what;
  EXPECT_TRUE(same(one, many)) << what;
}

}  // namespace

TEST(Parallel, QuickPutAndOverMakeTheSamePixels) {
  std::mt19937 random(7);
  TRaster32P under(701, 523), up32(400, 300), large(701, 523);
  TRasterGR8P up8(400, 300);
  TRasterCM32P upCm(400, 300);
  noise32(under, random), noise32(up32, random), noise32(large, random);
  noise(up8, random);
  TPaletteP palette = new TPalette();
  for (int i = 0; i < 20; ++i)
    palette->addStyle(TPixel32(random() % 256, random() % 256, random() % 256,
                               i % 3 ? 255 : random() % 256));
  for (int y = 0; y < upCm->getLy(); ++y)
    for (int x = 0; x < upCm->getLx(); ++x)
      upCm->pixels(y)[x] =
          TPixelCM32(random() % 20, random() % 20, random() % 256);

  expectSame(
      under, [&](const TRaster32P &ras) { TRop::over(ras, large); }, "over");
  expectSame(
      under,
      [&](const TRaster32P &ras) { TRop::over(ras, large, TPoint(-31, 57)); },
      "over, moved");

  const TRect part(100, 37, 640, 501);
  for (double angle : {0.0, 33.0})
    for (double scale : {0.7, 1.9})
      for (const TRect *only : {(const TRect *)nullptr, &part}) {
        const TAffine aff = TTranslation(350.3, 260.8) * TRotation(angle) *
                            TScale(scale) * TTranslation(-200, -150);
        const std::string where = std::to_string(angle) + " degrees, x" +
                                  std::to_string(scale) +
                                  (only ? ", a part" : "");
        for (int how = 0; how < 4; ++how)
          expectSame(
              under,
              [&](const TRaster32P &ras) {
                TRop::quickPut(
                    ras, up32, aff,
                    how == 1 ? TPixel32(200, 30, 90, 128) : TPixel32::Black,
                    how == 2, how == 3, false, how == 1, only);
              },
              "colours, " + where);
        expectSame(
            under,
            [&](const TRaster32P &ras) {
              TRop::quickPut(ras, up8, aff, TPixel32::Black, false, false,
                             false, false, only);
            },
            "grey, " + where);
        expectSame(
            under,
            [&](const TRaster32P &ras) {
              TRop::quickPut(ras, upCm, palette, aff, TPixel32::Black, false,
                             only);
            },
            "inks and paints, " + where);
        expectSame(
            under,
            [&](const TRaster32P &ras) {
              TRop::CmappedQuickputSettings settings;
              settings.m_inkCheckEnabled = true;
              settings.m_inkIndex        = 3;
              TRop::quickPut(ras, upCm, palette, aff, settings, only);
            },
            "inks and paints with a check, " + where);
      }
}
