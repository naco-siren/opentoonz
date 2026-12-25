// How FullColorPalette writes the raster drawing palette (step 17a of
// doc/nexttoonz_core_noqt.md, for 17c/17e, which drop QSaveFile and
// QTemporaryDir): the bytes written, a second save replacing the first, and
// no temporary file left beside it.
// Compared with data/fullcolorpalette/*.txt.

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "tcolorstyles.h"
#include "tconvert.h"
#include "tpalette.h"
#include "tsystem.h"
#include "toonz/fullcolorpalette.h"

#include <fstream>
#include <iterator>
#include <string>

using nexttoonz_test::expectPinnedText;

namespace {

std::string bytesOf(const TFilePath &fp) {
  std::ifstream in(::to_string(fp.getWideString()), std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(in),
                     std::istreambuf_iterator<char>());
}

std::string entries(const TFilePath &dir) {
  TFilePathSet set;
  TSystem::readDirectory(set, dir, false, true, true);
  std::string s;
  for (const TFilePath &fp : set)
    s += " " + ::to_string(fp.withoutParentDir().getWideString());
  return s;
}

}  // namespace

TEST(FullColorPaletteSave, AsDefault) {
  FullColorPalette *fcp = FullColorPalette::instance();
  const TFilePath path  = fcp->getDefaultPalettePath();
  if (TFileStatus(path).doesExist()) TSystem::deleteFile(path);

  TPaletteP p = new TPalette();
  p->setPaletteName(L"raster 名");
  p->getPage(0)->addStyle(TPixel32(10, 20, 30, 255));
  fcp->saveAsDefault(p.getPointer());
  std::string text = "> saved\n" + bytesOf(path);
  text += "> folder:" + entries(path.getParentDir()) + "\n";

  p->getPage(0)->addStyle(TPixel32(40, 50, 60, 128));
  fcp->saveAsDefault(p.getPointer());
  text += "> saved again\n" + bytesOf(path);
  text += "> folder:" + entries(path.getParentDir()) + "\n";
  expectPinnedText("fullcolorpalette", "default", text);
}
