// Frames of a .tlv that were written and could not be read back, and the
// thumbnails a level keeps of its frames: refused, or not where the drawing is
// (known issues 187 and 185).

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "tconvert.h"
#include "texception.h"
#include "tfilepath.h"
#include "timage_io.h"
#include "timageinfo.h"
#include "tlevel.h"
#include "tlevel_io.h"
#include "tpalette.h"
#include "tpixelcm.h"
#include "trastercm.h"
#include "trop.h"
#include "tropcm.h"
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

// What the thumbnail of \p img has to look like.
TRasterCM32P thumbnail(const TToonzImageP &img, int lx, int ly) {
  TRasterCM32P icon = blank(lx, ly);
  TRop::makeIcon(icon, img->getRaster());
  return icon;
}

const TPixelCM32 kInk(1, 0, 0), kPaint(0, 2, TPixelCM32::getMaxTone());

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

//-----------------------------------------------------------------------------
// The thumbnails

TEST(TlvThumbnails, AreWhereTheDrawingIs) {
  const TRect drawn(100, 60, 299, 179);
  // the box the file has of the frame: the drawing's, a wider one, all of it
  for (const TRect box :
       {drawn, TRect(20, 30, 400, 300), TRect(0, 0, 639, 359)})
    for (const TPixelCM32 with : {kInk, kPaint}) {
      SCOPED_TRACE(std::to_string(box.x0) +
                   (with.getInk() ? " ink" : " paint"));
      TRasterCM32P ras = blank(640, 360);
      fill(ras, drawn, with);
      TToonzImageP img(ras, box);
      const TFilePath path = write("place", {img});
      TToonzImageP icon    = read(path, 1, Icon);
      if (!icon) continue;
      EXPECT_TRUE(same(icon->getRaster(), thumbnail(img, 80, 60)));
    }
}

TEST(TlvThumbnails, OfADrawingThatGoesBeyondItsBox) {
  TRasterCM32P ras = blank(640, 360);
  fill(ras, TRect(0, 0, 639, 359), kInk);
  TToonzImageP img(ras, TRect(140, 70, 499, 289));
  const TFilePath path = write("beyond", {img});
  if (TToonzImageP icon = read(path, 1, Icon))
    EXPECT_TRUE(same(icon->getRaster(), thumbnail(img, 80, 60)));
}

TEST(TlvThumbnails, OfAnEmptyDrawing) {
  TRasterCM32P ras = blank(640, 360);
  const TFilePath path =
      write("empty", {TToonzImageP(ras, TRect()),
                      TToonzImageP(ras, TRect(100, 60, 299, 179))});
  for (int frame : {1, 2})
    if (TToonzImageP icon = read(path, frame, Icon))
      EXPECT_TRUE(same(icon->getRaster(), blank(80, 60)));
}

// Narrower or lower than a thumbnail: that side is not scaled
TEST(TlvThumbnails, OfANarrowPicture) {
  for (const TDimension size : {TDimension(40, 200), TDimension(200, 30)}) {
    SCOPED_TRACE(size.lx);
    TRasterCM32P ras = blank(size.lx, size.ly);
    const TRect drawn(10, 5, size.lx - 5, size.ly - 8);
    fill(ras, drawn, kInk);
    TToonzImageP img(ras, drawn);
    const TFilePath path = write("narrow", {img});
    if (TToonzImageP icon = read(path, 1, Icon))
      EXPECT_TRUE(same(icon->getRaster(), thumbnail(img, 80, 60)));
    if (TToonzImageP back = read(path, 1, Image))
      EXPECT_TRUE(same(back->getRaster(), ras));
  }
}

// Not larger than a thumbnail: the picture is its own
TEST(TlvThumbnails, OfASmallPicture) {
  const TRect drawn(20, 10, 39, 19);
  for (const TRect box : {drawn, TRect(5, 4, 70, 38)}) {
    TRasterCM32P ras = blank(80, 40);
    fill(ras, drawn, kInk);
    const TFilePath path = write("small", {TToonzImageP(ras, box)});
    if (TToonzImageP icon = read(path, 1, Icon))
      EXPECT_TRUE(same(icon->getRaster(), ras));
  }
}

// The versions before, which nothing writes any more: the same frames, with
// other tables (made here from a file of today's).
TEST(TlvFrames, OfTheVersionsBefore) {
  const TRect drawn(100, 60, 299, 179);
  TRasterCM32P ras = blank(640, 360), noise(640, 360);
  fill(ras, drawn, kInk);
  addNoise(noise);
  TToonzImageP loose(ras, TRect(0, 0, 639, 359)), tight(ras, drawn),
      noisy(noise, noise->getBounds());
  const TFilePath path = write("before", {loose, noisy, tight});
  const std::filesystem::path file(path.getWideString());
  std::string now;
  {
    std::ifstream in(file, std::ios::binary);
    now.assign(std::istreambuf_iterator<char>(in), {});
  }
  ASSERT_EQ(now.substr(0, 5), "TLV14");
  const int count   = 3;
  const auto number = [&](size_t at) {
    int32_t v;
    std::memcpy(&v, &now[at], 4);
    return v;
  };
  const auto bytes = [](int32_t v) { return std::string((const char *)&v, 4); };
  const size_t header = 8 + 40;  // the magic and the creator
  // the header's numbers: its size, width, height, frames, the two tables
  for (int version : {10, 11, 12, 13}) {
    SCOPED_TRACE(version);
    const std::string start =
        "TLV" + std::to_string(version) + "B1a" + now.substr(header, 4 * 4);
    const size_t dataAt = start.size() + (version > 10 ? 8 : 0) + 4;
    std::string data, tables[2];
    size_t tableAt[2];
    for (int icons = 0; icons < (version >= 13 ? 2 : 1); ++icons)
      for (int f = 0; f < count; ++f) {
        // a frame's number, its letter, where it is, how long it is
        const size_t entry = number(header + 16 + 4 * icons) + 13 * f;
        tables[icons] += now.substr(entry, 5) + bytes(dataAt + data.size());
        if (version >= 12) tables[icons] += now.substr(entry + 9, 4);
        data += now.substr(number(entry + 5), number(entry + 9));
      }
    tableAt[0]         = dataAt + data.size();
    tableAt[1]         = tableAt[0] + tables[0].size();
    std::string before = start;
    if (version > 10) before += bytes(tableAt[0]) + bytes(tableAt[1]);
    before += "LZO " + data;
    if (version > 10) before += tables[0] + tables[1];
    std::ofstream(file, std::ios::binary) << before;

    // the last first: version 1.0 has to pass the others by
    for (int f : {3, 1, 2})
      if (TToonzImageP back = read(path, f, Image))
        EXPECT_TRUE(same(back->getRaster(), f == 2 ? noise : ras)) << f;
    TLevelReaderP reader(path);
    reader->loadInfo();
    const TImageInfo *info =
        reader->getFrameReader(TFrameId(3))->getImageInfo();
    ASSERT_TRUE(info);
    EXPECT_EQ(info->m_x0, drawn.x0);
    EXPECT_EQ(info->m_y1, drawn.y1);
    if (version < 13) continue;
    for (int f : {1, 3})
      if (TToonzImageP icon = read(path, f, Icon))
        EXPECT_TRUE(same(icon->getRaster(), thumbnail(loose, 80, 60))) << f;
  }
}
