// Frames of a .tlv that were written and could not be read back (known issue
// 187).

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "tconvert.h"
#include "texception.h"
#include "tfilepath.h"
#include "timage_io.h"
#include "tlevel.h"
#include "tlevel_io.h"
#include "tpalette.h"
#include "tpixelcm.h"
#include "trastercm.h"
#include "ttoonzimage.h"

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using nexttoonz_test::makeScratchDir;

namespace {

TRasterCM32P blank(int lx, int ly) {
  TRasterCM32P ras(lx, ly);
  ras->fill(TPixelCM32(0, 0, TPixelCM32::getMaxTone()));
  return ras;
}

void fill(const TRasterCM32P &ras, const TRect &where, const TPixelCM32 &with) {
  TRect part = where;
  ras->extractT(part)->fill(with);
}

// no two pixels alike, so nothing of it can be compressed
void addNoise(const TRasterCM32P &ras) {
  uint32_t v = 2463534242u;
  for (int y = 0; y < ras->getLy(); ++y)
    for (int x = 0; x < ras->getLx(); ++x) {
      v ^= v << 13, v ^= v >> 17, v ^= v << 5;
      ras->pixels(y)[x] = TPixelCM32(v);
    }
}

TFilePath write(const std::string &name, const std::vector<TToonzImageP> &all) {
  const TFilePath path = makeScratchDir("tlv_" + name) + "level.tlv";
  TLevelWriterP writer(path);
  TPaletteP palette = new TPalette();
  writer->setPalette(palette.getPointer());
  int i = 0;
  for (const TToonzImageP &img : all) {
    img->setPalette(palette.getPointer());
    writer->getFrameWriter(TFrameId(++i))->save(TImageP(img.getPointer()));
  }
  return path;
}

enum What { Image, Icon };

TToonzImageP read(const TFilePath &path, int frame, What what) {
  TLevelReaderP reader(path);
  reader->loadInfo();
  TImageReaderP r = reader->getFrameReader(TFrameId(frame));
  try {
    return what == Icon ? r->loadIcon() : r->load();
  } catch (const TException &e) {
    ADD_FAILURE() << ::to_string(e.getMessage());
    return TToonzImageP();
  }
}

::testing::AssertionResult same(const TRasterCM32P &a, const TRasterCM32P &b) {
  if (a->getSize() != b->getSize())
    return ::testing::AssertionFailure()
           << a->getLx() << "x" << a->getLy() << " and " << b->getLx() << "x"
           << b->getLy();
  for (int y = 0; y < a->getLy(); ++y)
    for (int x = 0; x < a->getLx(); ++x)
      if (a->pixels(y)[x].getValue() != b->pixels(y)[x].getValue())
        return ::testing::AssertionFailure() << "pixel " << x << "," << y;
  return ::testing::AssertionSuccess();
}

const TPixelCM32 kInk(1, 0, 0);

}  // namespace

//-----------------------------------------------------------------------------

TEST(TlvFrames, WhatCannotBeCompressedReadsBack) {
  // Also the smallest: a frame of a few pixels is always longer in the file
  for (const TDimension size : {TDimension(640, 360), TDimension(64, 48),
                                TDimension(3, 2), TDimension(1, 1)}) {
    SCOPED_TRACE(std::to_string(size.lx) + "x" + std::to_string(size.ly));
    TRasterCM32P ras(size);
    addNoise(ras);
    const TFilePath path =
        write("noise", {TToonzImageP(ras, ras->getBounds())});
    if (TToonzImageP img = read(path, 1, Image))
      EXPECT_TRUE(same(img->getRaster(), ras));
    EXPECT_TRUE(read(path, 1, Icon));
  }
}

// Saving again reads every frame: with one that was refused the level stayed
// half written.
TEST(TlvFrames, ALevelWithSuchAFrameCanBeSavedAgain) {
  TRasterCM32P noise(320, 180), drawing = blank(320, 180);
  addNoise(noise);
  fill(drawing, TRect(10, 10, 99, 59), kInk);
  const TFilePath path =
      write("again", {TToonzImageP(noise, noise->getBounds()),
                      TToonzImageP(drawing, TRect(10, 10, 99, 59))});
  {
    TLevelWriterP writer(path);
    writer->setIconSize(TDimension(60, 40));  // makes the thumbnails anew
    writer->getFrameWriter(TFrameId(2))
        ->save(TToonzImageP(drawing, TRect(10, 10, 99, 59)));
  }
  if (TToonzImageP img = read(path, 1, Image))
    EXPECT_TRUE(same(img->getRaster(), noise));
  if (TToonzImageP img = read(path, 2, Image))
    EXPECT_TRUE(same(img->getRaster(), drawing));
  if (TToonzImageP img = read(path, 1, Icon))
    EXPECT_EQ(img->getSize(), TDimension(60, 40));
}

TEST(TlvFrames, WhatIsNotAFrameIsStillRefused) {
  TRasterCM32P ras = blank(320, 180);
  fill(ras, TRect(10, 10, 99, 59), kInk);
  const TFilePath path =
      write("broken", {TToonzImageP(ras, TRect(10, 10, 99, 59))});
  const std::filesystem::path file(path.getWideString());
  std::string bytes;
  {
    std::ifstream in(file, std::ios::binary);
    bytes.assign(std::istreambuf_iterator<char>(in), {});
  }
  // The frame is the first thing after the header; its length the fifth number
  const size_t frame = 8 + 40 + 6 * 4 + 4;
  auto refused       = [&](size_t at, int32_t value) {
    std::string broken = bytes;
    std::memcpy(&broken[at], &value, 4);
    std::ofstream(file, std::ios::binary) << broken;
    TLevelReaderP reader(path);
    reader->loadInfo();
    EXPECT_THROW(reader->getFrameReader(TFrameId(1))->load(), TException)
        << at << " " << value;
  };
  refused(frame + 16, 0);
  refused(frame + 16, -5);
  refused(frame + 16, 5);              // less than its own header
  refused(frame + 16, 0x7fffffff);     // more than any frame
  refused(frame + 16, 320 * 180 * 4);  // more than the file has
  refused(frame + 36, 100000);         // a raster wider than the picture
  refused(frame + 40, 100000);
}
