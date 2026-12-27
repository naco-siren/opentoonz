// The frames of .tlv files (TRasterCodecLZO, tcodec.h) with the streams of
// tlzo.h, in every build and in the iPad simulator: the bytes are pinned, the
// same on every platform, and they decompress back; so do those the LZO
// library wrote, as the files users have hold them (data/lzo/: versions 2.10,
// which macOS and Linux linked, and 2.03, which Windows and the iPad did;
// until 2026-12-27, known issues 73 and 186).

#include <gtest/gtest.h>

#include "tcodec.h"
#include "texception.h"
#include "traster.h"
#include "trastercm.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>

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

// An absolute path from CMake (tests/CMakeLists.txt). Not __FILE__: with
// ccache's base_dir (the CI's CCACHE_BASEDIR) the compiler is given relative
// paths, and ctest runs the tests from another folder. The iPad script passes
// only the reference project's folder, which is absolute.
#ifndef NEXTTOONZ_CORE_DATA_DIR
#define NEXTTOONZ_CORE_DATA_DIR NEXTTOONZ_FIXTURE_DIR "/../../unit/tnzcore/data"
#endif

std::string dataDir() { return std::string(NEXTTOONZ_CORE_DATA_DIR) + "/lzo"; }

std::string readFile(const std::string &path) {
  std::ifstream in(path, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(in), {});
}

void expectSameFrame(const TRasterP &out, const TRasterCM32P &in) {
  TRasterCM32P back = out;
  ASSERT_TRUE(back);
  ASSERT_EQ(back->getSize(), in->getSize());
  for (int y = 0; y < in->getLy(); ++y)
    ASSERT_EQ(std::memcmp(back->pixels(y), in->pixels(y),
                          in->getLx() * sizeof(TPixelCM32)),
              0)
        << "row " << y;
}

}  // namespace

TEST(LzoNoQt, CompressesToThePinnedBytes) {
  TRasterCM32P in = someFrame();
  TRasterCodecLZO codec("LZO", false);
  TINT32 size         = 0;
  TRasterP compressed = codec.compress(in, 1, size);
  ASSERT_TRUE(compressed);
  compressed->lock();
  std::string hash = fnv1a(compressed->getRawData(), size);
  compressed->unlock();
  // (the library: 4802 bytes with 2.10, 3166 with 2.03)
  EXPECT_EQ(size, 3581);
  EXPECT_EQ(hash, "3011df2f3da6219f");

  TRasterP out;
  codec.decompress(compressed, out);
  expectSameFrame(out, in);
}

// What either version of the library wrote reads back, pixel for pixel.
TEST(LzoNoQt, ReadsWhatTheLibraryWrote) {
  TRasterCM32P in = someFrame();
  for (const char *version : {"2.03", "2.10"}) {
    SCOPED_TRACE(version);
    std::string bytes =
        readFile(dataDir() + "/frame_" + std::string(version) + ".bin");
    ASSERT_FALSE(bytes.empty()) << dataDir();
    TRasterCodecLZO codec("LZO", false);
    TRasterP out;
    ASSERT_TRUE(codec.decompress((const UCHAR *)bytes.data(),
                                 TINT32(bytes.size()), out, true));
    expectSameFrame(out, in);
  }
}

TEST(LzoNoQt, RejectsDamagedData) {
  TRasterCM32P in = someFrame();
  TRasterCodecLZO codec("LZO", false);
  TINT32 size         = 0;
  TRasterP compressed = codec.compress(in, 1, size);
  ASSERT_TRUE(compressed);
  // cut short, shorter than the header, and for a raster that is too small
  compressed->lock();
  TRasterP out;
  EXPECT_THROW(codec.decompress(compressed->getRawData(), size / 2, out, true),
               TException);
  out = TRasterP();
  EXPECT_THROW(codec.decompress(compressed->getRawData(), 5, out, true),
               TException);
  out = TRasterCM32P(in->getLx(), in->getLy() - 1);
  EXPECT_THROW(codec.decompress(compressed->getRawData(), size, out, true),
               TException);
  compressed->unlock();
}
