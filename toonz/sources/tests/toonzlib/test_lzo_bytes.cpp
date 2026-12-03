// The bytes of .tlv and .tzl files, pinned before LZO moved into the process
// (step 13a of doc/nexttoonz_core_noqt.md, decision Q13-A of 2026-12-01).
//
// Until 13a the frames were compressed by the lzocompress and lzodecompress
// helpers (lzo1x_1, through QProcess); 13a linked LZO and dropped them.
// data/lzo_before/level.tlv was written by this test through the helpers,
// at 86241f7b6 on x86_64 macOS (LZO 2.10's library, 2.03's headers); the
// .tzl writer gives the same bytes, so the one file pins both. Two checks:
//   - writing the same frames again gives the same bytes, whatever does the
//     compression;
//   - reading those files gives the frames back, pixel for pixel: the files
//     users have were written by the helpers.
//
// The file is the helpers' work and stays as it is. To see what a build
// writes:
//   NEXTTOONZ_LZO_BEFORE_WRITE=<dir> nexttoonz_toonzlib_tests \
//       --gtest_filter=LzoBytes.*
// writes the level to <dir> instead of comparing.
//
// The frames are made in code: three kinds of content (filled regions with
// an antialiased ink border, noise that LZO cannot shrink, a mostly empty
// frame) and save boxes smaller than the raster.

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "tcodec.h"
#include "tconvert.h"
#include "tfilepath.h"
#include "timage_io.h"
#include "tlevel.h"
#include "tlevel_io.h"
#include "tpalette.h"
#include "tpixelcm.h"
#include "trastercm.h"
#include "tsystem.h"
#include "ttoonzimage.h"

#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using nexttoonz_test::makeScratchDir;

namespace {

const char *const kDataDir = NEXTTOONZ_TOONZLIB_DATA_DIR "/lzo_before";

std::string readBytes(const TFilePath &p) {
  std::ifstream in(::to_string(p.getWideString()), std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(in), {});
}

// regions: paint 2 in a rectangle, an ink-3 border two pixels wide whose
// tone ramps across it, the rest transparent (paint 0, tone 255)
TRasterCM32P regions(int lx, int ly) {
  TRasterCM32P ras(lx, ly);
  ras->lock();
  for (int y = 0; y < ly; ++y) {
    TPixelCM32 *pix = ras->pixels(y);
    for (int x = 0; x < lx; ++x) {
      bool inside = x >= lx / 4 && x < 3 * lx / 4 && y >= ly / 4 &&
                    y < 3 * ly / 4;
      int edge = std::min(std::min(std::abs(x - lx / 4), std::abs(x - 3 * lx / 4)),
                          std::min(std::abs(y - ly / 4), std::abs(y - 3 * ly / 4)));
      if (edge < 2)
        pix[x] = TPixelCM32(3, inside ? 2 : 0, 100 * edge + (x + y) % 50);
      else
        pix[x] = TPixelCM32(0, inside ? 2 : 0, 255);
    }
  }
  ras->unlock();
  return ras;
}

// noise from a fixed linear congruential generator: ink 1 to 4, paint 0 to
// 4, any tone
TRasterCM32P noise(int lx, int ly, uint32_t seed) {
  TRasterCM32P ras(lx, ly);
  ras->lock();
  for (int y = 0; y < ly; ++y) {
    TPixelCM32 *pix = ras->pixels(y);
    for (int x = 0; x < lx; ++x) {
      seed  = seed * 1664525u + 1013904223u;
      pix[x] = TPixelCM32(1 + (seed >> 8) % 4, (seed >> 16) % 5, seed >> 24);
    }
  }
  ras->unlock();
  return ras;
}

// mostly empty: two ink diagonals
TRasterCM32P sparse(int lx, int ly) {
  TRasterCM32P ras(lx, ly);
  ras->lock();
  for (int y = 0; y < ly; ++y) {
    TPixelCM32 *pix = ras->pixels(y);
    for (int x = 0; x < lx; ++x) pix[x] = TPixelCM32(0, 0, 255);
    int a = y * lx / ly, b = lx - 1 - a;
    pix[a] = TPixelCM32(1, 0, 0);
    pix[b] = TPixelCM32(4, 0, 30);
  }
  ras->unlock();
  return ras;
}

struct Frame {
  TFrameId fid;
  TRasterCM32P ras;
  TRect savebox;
};

// A level has one resolution, so every frame is 640x360.
std::vector<Frame> frames() {
  const int lx = 640, ly = 360;
  std::vector<Frame> out;
  TRasterCM32P r = regions(lx, ly);
  out.push_back({TFrameId(1), r, r->getBounds()});
  // noise in a save box of 200x120: only that part is written
  TRasterCM32P n = noise(lx, ly, 12345u);
  out.push_back({TFrameId(2), n, TRect(100, 60, 299, 179)});
  TRasterCM32P s = sparse(lx, ly);
  out.push_back({TFrameId(3), s, s->getBounds()});
  TRasterCM32P r2 = regions(lx, ly);
  out.push_back({TFrameId(4), r2, TRect(140, 70, 499, 289)});
  return out;
}

TPaletteP palette() {
  TPaletteP plt(new TPalette);  // styles 0 and 1
  plt->getPage(0)->addStyle(TPixel32(255, 0, 0));
  plt->getPage(0)->addStyle(TPixel32(0, 128, 255));
  plt->getPage(0)->addStyle(TPixel32(20, 200, 40));
  return plt;
}

void write(const TFilePath &path) {
  TPaletteP plt = palette();
  TLevelWriterP writer(path);
  ASSERT_TRUE(writer);
  writer->setCreatorW(L"nexttoonz LzoBytes");
  writer->setPalette(plt.getPointer());
  for (const Frame &f : frames()) {
    TToonzImageP img(new TToonzImage(f.ras, f.savebox));
    img->setDpi(120, 120);
    writer->getFrameWriter(f.fid)->save(img);
  }
}

// Reads the level and compares every frame inside its save box (outside it
// a reader gives transparent pixels, whatever was there when written).
void expectFrames(const TFilePath &path) {
  TLevelReaderP reader(path);
  ASSERT_TRUE(reader);
  TLevelP level = reader->loadInfo();
  ASSERT_TRUE(level);
  std::vector<Frame> want = frames();
  ASSERT_EQ(level->getFrameCount(), (int)want.size());
  for (const Frame &f : want) {
    SCOPED_TRACE("frame " + std::to_string(f.fid.getNumber()));
    TToonzImageP img = reader->getFrameReader(f.fid)->load();
    ASSERT_TRUE(img);
    TRasterCM32P got = img->getRaster();
    ASSERT_TRUE(got);
    ASSERT_EQ(got->getSize(), f.ras->getSize());
    EXPECT_EQ(img->getSavebox(), f.savebox);
    int diffs = 0;
    got->lock();
    f.ras->lock();
    for (int y = f.savebox.y0; y <= f.savebox.y1; ++y)
      for (int x = f.savebox.x0; x <= f.savebox.x1; ++x)
        if (got->pixels(y)[x].getValue() != f.ras->pixels(y)[x].getValue())
          ++diffs;
    f.ras->unlock();
    got->unlock();
    EXPECT_EQ(diffs, 0);
  }
}

const char *const kExtensions[] = {"tlv", "tzl"};

}  // namespace

TEST(LzoBytes, WritingGivesThePinnedBytes) {
  // The file is LZO 2.10's; 2.03 (MSVC's, thirdparty) compresses
  // differently, and its bytes are pinned by the core test LzoNoQt (known
  // issue 73). The pinned file reads back in every build (below).
  if (std::string(lzoLibraryVersion()) != "2.10")
    GTEST_SKIP() << "LZO " << lzoLibraryVersion() << ", the file is 2.10's";
  // The tlv version in the header follows this setting: 14 with the
  // standard file paths (the default), 15 without.
  ASSERT_TRUE(TFilePath::useStandard());
  const char *writeTo = getenv("NEXTTOONZ_LZO_BEFORE_WRITE");
  TFilePath dir = writeTo ? TFilePath(::to_wstring(std::string(writeTo)))
                          : makeScratchDir("lzo_bytes");
  if (writeTo) TSystem::mkDir(dir);
  for (const char *ext : kExtensions) {
    SCOPED_TRACE(ext);
    TFilePath path = dir + (std::string("level.") + ext);
    write(path);
    if (writeTo) continue;
    TFilePath pinned = TFilePath(::to_wstring(std::string(kDataDir))) +
                       std::string("level.tlv");
    std::string a = readBytes(path), b = readBytes(pinned);
    ASSERT_FALSE(b.empty()) << "missing " << ::to_string(pinned.getWideString());
    size_t first = 0;
    while (first < a.size() && first < b.size() && a[first] == b[first]) ++first;
    EXPECT_TRUE(a == b) << "written " << a.size() << " bytes, pinned "
                        << b.size() << ", first difference at byte " << first;
  }
}

TEST(LzoBytes, ThePinnedFileReadsBack) {
  expectFrames(TFilePath(::to_wstring(std::string(kDataDir))) +
               std::string("level.tlv"));
}

TEST(LzoBytes, AWrittenLevelReadsBack) {
  for (const char *ext : kExtensions) {
    SCOPED_TRACE(ext);
    TFilePath path = makeScratchDir("lzo_bytes_read") + (std::string("level.") + ext);
    write(path);
    expectFrames(path);
  }
}
