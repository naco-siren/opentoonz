// Whether TImageCache is on is per thread (step 8d-0 of
// doc/nexttoonz_core_noqt.md: a thread_local where a QThreadStorage was): a
// thread that never said is on; turning it off in one thread leaves the
// others as they were.

#include <gtest/gtest.h>

#include "timagecache.h"
#include "traster.h"
#include "trasterimage.h"

#include <atomic>
#include <string>
#include <thread>
#include <vector>

TEST(TImageCacheEnabled, IsPerThread) {
  TImageCache *cache = TImageCache::instance();
  EXPECT_TRUE(cache->isEnabled());
  cache->setEnabled(false);
  EXPECT_FALSE(cache->isEnabled());

  std::atomic<int> enabledElsewhere{0};
  std::vector<std::thread> threads;
  for (int i = 0; i < 8; ++i)
    threads.emplace_back([&, i] {
      if (cache->isEnabled()) ++enabledElsewhere;
      cache->setEnabled(i % 2 == 0);
      cache->setEnabled(i % 2 == 0);  // the same again: nothing changes
      EXPECT_EQ(cache->isEnabled(), i % 2 == 0);
    });
  for (std::thread &t : threads) t.join();
  EXPECT_EQ(enabledElsewhere.load(), 8);

  EXPECT_FALSE(cache->isEnabled());
  cache->setEnabled(true);
  EXPECT_TRUE(cache->isEnabled());
}

// The cache knows a raster image by its raster's address. Compressing an
// image drops its raster, so the address has to be forgotten: a raster made
// later at the same address is another picture. On macOS and Linux it was
// not forgotten (known issue 99): the new picture was taken for the old one
// under a second id, and the cache gave back the old one for it, or nothing
// once the old one was removed.
TEST(TImageCache, ACompressedImagesAddressIsForgotten) {
  TImageCache *cache = TImageCache::instance();
  const TDimension size(64, 48);
  int reused = 0;
  for (int round = 0; round < 200 && reused < 5; ++round) {
    const std::string oldId = "nt_old_" + std::to_string(round);
    const std::string newId = "nt_new_" + std::to_string(round);
    const void *address;
    {
      TRaster32P ras(size);
      ras->fill(TPixel32::Red);
      address = ras.getPointer();
      cache->add(oldId, TRasterImageP(ras));
    }
    cache->compress(oldId);  // frees the raster

    TRaster32P ras(size);
    ras->fill(TPixel32::Blue);
    reused += ras.getPointer() == address;
    cache->add(newId, TRasterImageP(ras));
    TRasterImageP got = cache->get(newId, false);
    ASSERT_TRUE(got);
    EXPECT_EQ(TRaster32P(got->getRaster())->pixels(0)[0], TPixel32::Blue);
    // and the old picture is still the old one
    TRasterImageP old = cache->get(oldId, false);
    ASSERT_TRUE(old);
    EXPECT_EQ(TRaster32P(old->getRaster())->pixels(0)[0], TPixel32::Red);
    old = TRasterImageP();
    got = TRasterImageP();
    cache->remove(oldId);
    EXPECT_TRUE(cache->isCached(newId));
    cache->remove(newId);
  }
  if (!reused) GTEST_SKIP() << "no raster came back at a freed address";
}
