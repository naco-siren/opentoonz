// Round-trip tests for .tpl palettes (TPalette persisted through
// TIStream/TOStream).
//
// tz_rect.tpl is the palette of the tlv level built by the generator: the
// two default styles of a new Toonz raster palette plus the paint and ink
// styles the generator added.

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "tpalette.h"
#include "tcolorstyles.h"
#include "tvectorbrushstyle.h"
#include "tstream.h"
#include "tpersist.h"
#include "tfilepath.h"
#include "tsystem.h"
#include "tconvert.h"

#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using nexttoonz_test::fixturePath;
using nexttoonz_test::makeScratchDir;

namespace {

// Reads a palette the way TLevelReaderTzl::readPalette() does: match the
// <palette> tag and call loadData().
TPaletteP loadPaletteByTag(const TFilePath &path) {
  TIStream is(path);
  if (!is) return TPaletteP();
  std::string tagName;
  if (!is.matchTag(tagName) || tagName != "palette") return TPaletteP();
  TPaletteP palette(new TPalette());
  palette->loadData(is);
  is.matchEndTag();
  return palette;
}

// Reads a palette through the persist registry (operator>>(TPersist *&)),
// the way scene files load their objects.
TPaletteP loadPaletteByPersist(const TFilePath &path) {
  TIStream is(path);
  if (!is) return TPaletteP();
  TPersist *p = nullptr;
  is >> p;
  TPalette *palette = dynamic_cast<TPalette *>(p);
  if (!palette) delete p;
  return TPaletteP(palette);
}

void savePalette(TPalette *palette, const TFilePath &path) {
  TOStream os(path);
  os << palette;  // writes <palette id='1'> ... </palette>
}

void expectSamePalette(const TPaletteP &a, const TPaletteP &b) {
  ASSERT_EQ(a->getStyleCount(), b->getStyleCount());
  for (int i = 0; i < a->getStyleCount(); ++i) {
    SCOPED_TRACE("style " + std::to_string(i));
    const TColorStyle *sa = a->getStyle(i);
    const TColorStyle *sb = b->getStyle(i);
    ASSERT_NE(sa, nullptr);
    ASSERT_NE(sb, nullptr);
    EXPECT_EQ(sa->getMainColor(), sb->getMainColor());
    EXPECT_EQ(sa->getTagId(), sb->getTagId());
    EXPECT_EQ(sa->getName(), sb->getName());
  }
  ASSERT_EQ(a->getPageCount(), b->getPageCount());
  for (int p = 0; p < a->getPageCount(); ++p) {
    SCOPED_TRACE("page " + std::to_string(p));
    const TPalette::Page *pa = a->getPage(p);
    const TPalette::Page *pb = b->getPage(p);
    EXPECT_EQ(pa->getName(), pb->getName());
    ASSERT_EQ(pa->getStyleCount(), pb->getStyleCount());
    for (int i = 0; i < pa->getStyleCount(); ++i)
      EXPECT_EQ(pa->getStyleId(i), pb->getStyleId(i));
  }
}

}  // namespace

TEST(TplPalette, FixtureContents) {
  TPaletteP palette = loadPaletteByTag(fixturePath("drawings/tz_rect.tpl"));
  ASSERT_TRUE(palette);

  ASSERT_EQ(palette->getStyleCount(), 4);
  EXPECT_EQ(palette->getStyle(0)->getMainColor(), TPixel32(255, 255, 255, 0));
  EXPECT_EQ(palette->getStyle(1)->getMainColor(), TPixel32(0, 0, 0, 255));
  EXPECT_EQ(palette->getStyle(2)->getMainColor(), TPixel32(60, 160, 220, 255));
  EXPECT_EQ(palette->getStyle(3)->getMainColor(), TPixel32(10, 10, 10, 255));

  ASSERT_EQ(palette->getPageCount(), 1);
  EXPECT_EQ(palette->getPage(0)->getName(), L"colors");
  EXPECT_EQ(palette->getPage(0)->getStyleCount(), 4);
}

// Known issue 16: a vector brush style without a brush (as made by its
// default constructor) crashed when its palette was saved.
TEST(TplPalette, AVectorBrushStyleWithoutABrushIsSavedAndRead) {
  const TFilePath scratch = makeScratchDir("tpl_brushless");
  TPaletteP palette       = new TPalette();
  const int id = palette->getPage(0)->addStyle(new TVectorBrushStyle());
  const TFilePath path = scratch + TFilePath("brushless.tpl");
  savePalette(palette.getPointer(), path);
  ASSERT_TRUE(TFileStatus(path).doesExist());

  TPaletteP back = loadPaletteByTag(path);
  ASSERT_TRUE(back);
  expectSamePalette(palette, back);
  auto *style = dynamic_cast<TVectorBrushStyle *>(back->getStyle(id));
  ASSERT_NE(style, nullptr);
  EXPECT_EQ(style->getBrushIdName(), "VectorBrushStyle:");
  EXPECT_FALSE(style->getImage());
}

// Known issue 32: reference frames "specified" but none of them made the
// palette write a number read from past the end of the list. Lists read
// from "", "-" or a range backwards are such lists.
TEST(TplPalette, AnEmptyListOfReferenceFramesIsWrittenEmpty) {
  const TFilePath scratch = makeScratchDir("tpl_reffids");
  TPaletteP palette       = new TPalette();
  palette->setRefImgPath(TFilePath("ref.png"));
  palette->setRefLevelFids({}, true);
  const TFilePath path = scratch + TFilePath("empty.tpl");
  savePalette(palette.getPointer(), path);

  std::ifstream f(::to_string(path.getWideString()));
  const std::string text((std::istreambuf_iterator<char>(f)), {});
  EXPECT_NE(text.find("fids=\"\""), std::string::npos) << text;

  TPaletteP back = loadPaletteByTag(path);
  ASSERT_TRUE(back);
  EXPECT_TRUE(back->getRefLevelFids().empty());

  // what lists come from what text, written and read again
  const std::vector<std::pair<std::string, std::vector<int>>> lists = {
      {"-", {}}, {"3-2", {}}, {"1-2-3", {}}, {"2,5-7", {2, 5, 6, 7}}};
  for (const auto &l : lists) {
    SCOPED_TRACE(l.first);
    const TFilePath p = scratch + TFilePath("list.tpl");
    {
      std::ofstream out(::to_string(p.getWideString()));
      out << "<palette name=\"x\"><version>71 0 </version>"
             "<refImgPath fids=\""
          << l.first
          << "\">\"ref.png\" </refImgPath><styles></styles><stylepages>"
             "</stylepages></palette>\n";
    }
    TPaletteP read = loadPaletteByTag(p);
    ASSERT_TRUE(read);
    std::vector<int> numbers;
    for (const TFrameId &fid : read->getRefLevelFids())
      numbers.push_back(fid.getNumber());
    EXPECT_EQ(numbers, l.second);
  }
}

TEST(TplPalette, RoundTripPreservesStylesAndPages) {
  const TFilePath scratch                 = makeScratchDir("tpl_roundtrip");
  const std::vector<std::string> palettes = {
      "drawings/tz_rect.tpl",
      "palettes/Toonz_Raster_Palette.tpl",
      "palettes/Toonz_Vector_Palette.tpl",
  };
  for (const std::string &rel : palettes) {
    SCOPED_TRACE(rel);
    TPaletteP original = loadPaletteByTag(fixturePath(rel));
    ASSERT_TRUE(original);

    const TFilePath copyPath = scratch + TFilePath(rel).withoutParentDir();
    savePalette(original.getPointer(), copyPath);
    ASSERT_TRUE(TFileStatus(copyPath).doesExist());

    // Reload both ways: by tag and through the persist registry.
    TPaletteP byTag = loadPaletteByTag(copyPath);
    ASSERT_TRUE(byTag);
    expectSamePalette(original, byTag);

    TPaletteP byPersist = loadPaletteByPersist(copyPath);
    ASSERT_TRUE(byPersist);
    expectSamePalette(original, byPersist);
  }
}
