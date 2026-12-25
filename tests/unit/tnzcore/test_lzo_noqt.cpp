// LZO in the process (step 13a of doc/nexttoonz_core_noqt.md), in both
// builds and in the iPad simulator: TRasterCodecLZO compresses with the
// built-in service, the bytes are pinned, and they decompress back.
//
// The platforms link different LZO versions: 2.10 from the system on macOS
// and Linux, 2.03 from thirdparty with MSVC (prebuilt) and on iPad
// (minilzo). lzo1x_1 compresses differently in the two (known issue 73,
// decision of 2026-12-02), so the bytes are pinned per version, and the
// output of each version, kept in data/lzo/, must decompress to the same
// pixels in every build: a tlv written on one platform reads on another.
//
// NEXTTOONZ_LZO_WRITE=<dir> writes this build's output to
// <dir>/frame_<version>.bin (how data/lzo/ was made: 2.10 on x86_64 macOS,
// 2.03 in the iPad simulator).

#include <gtest/gtest.h>

#include "tcodec.h"
#include "texception.h"
#include "traster.h"
#include "trastercm.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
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
  std::string bytes((const char *)compressed->getRawData(), size_t(size));
  compressed->unlock();
  std::string hash = fnv1a((const UCHAR *)bytes.data(), bytes.size());

  const std::string version = lzoLibraryVersion();
  if (const char *dir = getenv("NEXTTOONZ_LZO_WRITE")) {
    std::ofstream(std::string(dir) + "/frame_" + version + ".bin",
                  std::ios::binary)
        << bytes;
  }
  if (version == "2.10") {  // the system's, on macOS and Linux
    EXPECT_EQ(size, 4802);
    EXPECT_EQ(hash, "5b5c387f5255e1a4");
  } else if (version == "2.03") {  // thirdparty's, MSVC and iPad
    EXPECT_EQ(size, 3166);
    EXPECT_EQ(hash, "e9808a30d247cdb2");
  } else {
    ADD_FAILURE() << "LZO " << version << ": no bytes pinned for it";
  }

  TRasterP out;
  codec.decompress(compressed, out);
  expectSameFrame(out, in);
}

// What either version wrote reads back in this build, pixel for pixel.
TEST(LzoNoQt, ReadsWhatEitherVersionWrote) {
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
  // cut short: the safe decompressor refuses (the codec throws) instead of
  // reading past the end
  compressed->lock();
  TRasterP out;
  EXPECT_THROW(codec.decompress(compressed->getRawData(), size / 2, out, true),
               TException);
  compressed->unlock();
}
