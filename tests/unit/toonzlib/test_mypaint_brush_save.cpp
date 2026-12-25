// What "save as" of an edited MyPaint brush writes (step 17a of
// doc/nexttoonz_core_noqt.md, for Q17-G): today QJsonDocument writes the
// .myb, so its bytes (key order, indentation, numbers) are Qt's. Pinned for
// a version 3 brush of stuff/ with two base values changed, the same brush
// unchanged, and a version 2 brush (converted on reading). Compared with
// data/mypaint/*.txt.

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "tconvert.h"
#include "tfilepath.h"
#include "toonz/mypaintbrushstyle.h"

#include <QString>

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

TFilePath stuffBrush(const std::string &relative) {
  return TFilePath(QString::fromUtf8(NEXTTOONZ_STUFF_DIR).toStdWString()) +
         "library" + "mypaint brushes" + TFilePath(relative);
}

// The file names the source brush by its absolute path ("parent_brush_name"),
// which is written as <source> here.
std::string saved(TMyPaintBrushStyle &style, const TFilePath &source,
                  const TFilePath &to) {
  QString error;
  const bool ok = style.saveBrushAs(to, error);
  std::string text = bytesOf(to);
  const std::string path =
      QString::fromStdWString(source.withType("").getWideString())
          .toStdString();
  for (size_t at = text.find(path); at != std::string::npos;
       at        = text.find(path, at))
    text.replace(at, path.size(), "<source>");
  return std::string(ok ? "saved" : "failed: " + error.toStdString()) + "\n" +
         text;
}

}  // namespace

TEST(MyPaintBrushSave, VersionThreeEditedAndUnchanged) {
  const TFilePath dir = nexttoonz_test::makeScratchDir("mypaint_save");
  const TFilePath source = stuffBrush("aotz/006_ink_maru.myb");
  {
    TMyPaintBrushStyle style(source);
    style.setBaseValue(MYPAINT_BRUSH_SETTING_RADIUS_LOGARITHMIC, true, 2.5f);
    style.setBaseValue(MYPAINT_BRUSH_SETTING_OPAQUE, true, 0.3f);
    expectPinnedText("mypaint", "edited",
                     saved(style, source, dir + "edited.myb"));
  }
  {
    TMyPaintBrushStyle style(source);
    expectPinnedText("mypaint", "unchanged",
                     saved(style, source, dir + "unchanged.myb"));
  }
}

TEST(MyPaintBrushSave, VersionTwo) {
  const TFilePath dir = nexttoonz_test::makeScratchDir("mypaint_save_v2");
  const TFilePath src = dir + "old.myb";
  {
    std::ofstream out(::to_string(src.getWideString()), std::ios::binary);
    out << "# mypaint brush file\n"
           "# made by hand\n"
           "version 2\n"
           "opaque 0.85\n"
           "radius_logarithmic 1.2 | pressure (0.000000 0.000000), "
           "(1.000000 0.500000)\n"
           "hardness 0.9\n";
  }
  TMyPaintBrushStyle style(src);
  style.setBaseValue(MYPAINT_BRUSH_SETTING_HARDNESS, true, 0.5f);
  expectPinnedText("mypaint", "version2", saved(style, src, dir + "new.myb"));
}
