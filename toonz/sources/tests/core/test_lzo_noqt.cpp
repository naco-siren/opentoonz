// LZO in the process (step 13a of doc/nexttoonz_core_noqt.md), in both
// builds and in the iPad simulator: TRasterCodecLZO compresses with the
// built-in service, the bytes are pinned, and they decompress back.
//
// The platforms link different LZO builds: 2.10 from the system on macOS and
// Linux, the prebuilt 2.03 of thirdparty with MSVC, minilzo 2.03 from
// thirdparty on iPad. lzo1x_1 must give the same bytes on all of them, or a
// tlv saved on one is not the file saved on another
// (tests/toonzlib/test_lzo_bytes.cpp pins whole files, in the build with Qt).

#include <gtest/gtest.h>

#include "tcodec.h"
#include "texception.h"
#include "traster.h"
#include "trastercm.h"

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

// colour-mapped content with long runs and some noise, as a tlv frame has
TRasterCM32P someFrame() {
  TRasterCM32P ras(256, 160);
  uint32_t seed = 7u;
  for (int y = 0; y < ras->getLy(); ++y) {
    TPixelCM32 *pix = ras->pixels(y);
    for (int x = 0; x < ras->getLx(); ++x) {
      seed = seed * 1664525u + 1013904223u;
      if (x > 40 && x < 200 && y > 30 && y < 130)
        pix[x] = TPixelCM32(0, 2, 255);  // paint
      else if (y % 37 == 0)
        pix[x] = TPixelCM32(1 + (seed >> 28) % 3, 0, (seed >> 8) & 0xff);
      else
        pix[x] = TPixelCM32(0, 0, 255);  // empty
    }
  }
  return ras;
}

std::string fnv1a(const UCHAR *p, size_t n) {
  uint64_t h = 1469598103934665603ull;
  for (size_t i = 0; i < n; ++i) {
    h ^= p[i];
    h *= 1099511628211ull;
  }
  char hex[17];
  snprintf(hex, sizeof hex, "%016llx", (unsigned long long)h);
  return hex;
}

}  // namespace

TEST(LzoNoQt, CompressesInTheProcessToThePinnedBytes) {
  TRasterCM32P in = someFrame();
  TRasterCodecLZO codec("LZO", false);
  TINT32 size         = 0;
  TRasterP compressed = codec.compress(in, 1, size);
  ASSERT_TRUE(compressed);
  ASSERT_GT(size, 0);
  // much smaller than the 160 KB raster
  EXPECT_LT(size, in->getLx() * in->getLy() * 4 / 10);
  compressed->lock();
  std::string hash = fnv1a(compressed->getRawData(), size_t(size));
  compressed->unlock();
  // as macOS's LZO 2.10 compressed it (step 13a)
  EXPECT_EQ(size, 4802);
  EXPECT_EQ(hash, "5b5c387f5255e1a4");

  TRasterP out;
  codec.decompress(compressed, out);
  TRasterCM32P back = out;
  ASSERT_TRUE(back);
  ASSERT_EQ(back->getSize(), in->getSize());
  for (int y = 0; y < in->getLy(); ++y)
    ASSERT_EQ(std::memcmp(back->pixels(y), in->pixels(y),
                          in->getLx() * sizeof(TPixelCM32)),
              0)
        << "row " << y;
}

TEST(LzoNoQt, RejectsDamagedData) {
  TRasterCM32P in = someFrame();
  TRasterCodecLZO codec("LZO", false);
  TINT32 size         = 0;
  TRasterP compressed = codec.compress(in, 1, size);
  ASSERT_TRUE(compressed);
  // cut short: the safe decompressor refuses (the codec throws) instead of
  // reading past the end
  compressed->lock();
  TRasterP out;
  EXPECT_THROW(codec.decompress(compressed->getRawData(), size / 2, out, true),
               TException);
  compressed->unlock();
}
