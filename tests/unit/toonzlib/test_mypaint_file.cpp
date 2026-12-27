// MyPaint brush files read without libmypaint (toonz/mypaintbrushfile.h)
// against libmypaint: every brush of the library, setting by setting and
// mapping point by mapping point, the same after taking pieces out of them,
// and what is not such a file.

#include <gtest/gtest.h>

#include "toonz/mypaint.h"
#include "toonz/mypaintbrushfile.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <string>
#include <vector>

std::string mybToVersion3(std::string origStr);  // mypaintbrushstyle.cpp

namespace {

// Everything a brush has been told
std::vector<float> valuesOf(const mypaint::Brush &brush) {
  std::vector<float> values;
  for (int i = 0; i < MYPAINT_BRUSH_SETTINGS_COUNT; ++i) {
    const MyPaintBrushSetting id = MyPaintBrushSetting(i);
    values.push_back(brush.getBaseValue(id));
    for (int j = 0; j < MYPAINT_BRUSH_INPUTS_COUNT; ++j) {
      const MyPaintBrushInput input = MyPaintBrushInput(j);
      const int n                   = brush.getMappingN(id, input);
      values.push_back(n);
      for (int k = 0; k < n; ++k) {
        float x = 0, y = 0;
        brush.getMappingPoint(id, input, k, x, y);
        values.push_back(x), values.push_back(y);
      }
    }
  }
  return values;
}

// How many mapping points the brush has, for the caller to count
int compare(const std::string &text, const std::string &name) {
  mypaint::Brush theirs, ours;
  const bool read = theirs.fromString(text);
  MyPaintBrushFile file;
  EXPECT_EQ(file.read(text), read) << name;
  ours.fromFile(file);
  EXPECT_EQ(valuesOf(ours), valuesOf(theirs)) << name;

  int points = 0;
  for (const MyPaintBrushFile::Setting &setting : file.settings)
    for (const MyPaintBrushFile::Input &input : setting.inputs)
      points += int(input.points.size());
  return points;
}

std::vector<std::pair<std::string, std::string>> brushes() {
  std::vector<std::pair<std::string, std::string>> all;
  for (const auto &entry : std::filesystem::recursive_directory_iterator(
           std::filesystem::path(NEXTTOONZ_STUFF_DIR) / "library" /
           "mypaint brushes")) {
    if (entry.path().extension() != ".myb") continue;
    std::ifstream in(entry.path(), std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(in)),
                     std::istreambuf_iterator<char>());
    if (text.find("version 2") != std::string::npos) text = mybToVersion3(text);
    all.push_back({entry.path().filename().string(), text});
  }
  std::sort(all.begin(), all.end());
  return all;
}

}  // namespace

TEST(MyPaintFile, EveryBrushIsReadAsLibmypaintReadsIt) {
  int points     = 0;
  const auto all = brushes();
  for (const auto &brush : all) points += compare(brush.second, brush.first);
  EXPECT_GE(all.size(), 271u);
  EXPECT_GE(points, 4000);
}

// With one line, or the rest of the file, gone: some are files still, with a
// comma too many, others are not files.
TEST(MyPaintFile, APieceLessIsTheSameToBoth) {
  std::mt19937 random(3);
  int read = 0, not_read = 0;
  for (const auto &brush : brushes())
    for (int i = 0; i < 6; ++i) {
      std::string text       = brush.second;
      const std::size_t from = text.rfind('\n', random() % text.size());
      if (from == std::string::npos) continue;
      const std::size_t to = i == 0 ? text.size() : text.find('\n', from + 1);
      if (to == std::string::npos) continue;
      const std::string gone = text.substr(from, to - from);
      // (libmypaint stops the program at a mapping of one point, or one whose
      // points are out of order: neither comes from taking out these)
      if (i && gone.find_first_of("{}") == std::string::npos &&
          gone.find("base_value") == std::string::npos)
        continue;
      text.erase(from, to - from);
      MyPaintBrushFile file;
      (file.read(text) ? read : not_read) += 1;
      compare(text, brush.first + " without " + gone.substr(0, 80));
    }
  EXPECT_GT(read, 50);
  EXPECT_GT(not_read, 50);
}

TEST(MyPaintFile, WhatIsWrittenInOtherWays) {
  const auto file = [](const std::string &settings) {
    return "{\"version\": 3, \"settings\": {" + settings + "}}";
  };
  const auto hardness = [&](const std::string &value) {
    return file("\"hardness\": {\"base_value\": " + value +
                ", \"inputs\": {}}");
  };
  for (const std::string &text :
       {hardness("0.25"),
        hardness("-1"),
        hardness("1e-1"),
        hardness("2.5E+0"),
        hardness("\"0.75\""),
        hardness("true"),
        hardness("null"),
        hardness("0.1234567890123456789"),
        hardness("16777217"),
        file("\"hard\\u006eess\": {\"base_value\": 0.5, \"inputs\": {}}"),
        file("\"hardness\": {\"base_value\": 0.5}"),
        file("\"hardness\": {\"inputs\": {}}"),
        file("\"hardness\": 1"),
        file("\"hardness\": {\"base_value\": 0.5, \"base_value\": 0.6, "
             "\"inputs\": {}}"),
        file("\"opaque\": {\"base_value\": 0.5, \"inputs\": {\"pressure\": "
             "[[0, 0], [0.5, 1.5], [1, 2],]},},"),
        hardness("0.5") + " and more",
        std::string("  \t\r\n") + hardness("1"),
        std::string("{\"version\": 2, \"settings\": {\"hardness\": "
                    "{\"base_value\": 0.5, \"inputs\": {}}}}"),
        std::string("{\"settings\": {}}"),
        std::string("{\"version\": 3}"),
        std::string("[]"),
        std::string("3"),
        std::string("{"),
        std::string("nothing of the kind"),
        std::string()})
    compare(text, text);

  // as deep as one likes: it is not a file, nor the end of the program
  MyPaintBrushFile deep;
  EXPECT_FALSE(deep.read(std::string(1000000, '[')));
}

// libmypaint stops the program at these; the settings' other mappings stay.
TEST(MyPaintFile, AMappingThatIsNoneIsLeftOut) {
  std::string many;
  for (int i = 0; i < 65; ++i)
    many += (i ? ", [" : "[") + std::to_string(i) + ", 0]";
  for (const std::string &bad : {std::string("[0.5, 1]"), many,
                                 std::string("[0, 0], [1, 1], [0.5, 2]")}) {
    MyPaintBrushFile file;
    ASSERT_TRUE(
        file.read("{\"version\": 3, \"settings\": {\"hardness\": "
                  "{\"base_value\": 0.25, \"inputs\": {\"random\": [" +
                  bad + "], \"speed1\": [[0, 0], [1, 2]]}}}}"));
    mypaint::Brush brush;
    brush.fromFile(file);
    const MyPaintBrushSetting hardness = MYPAINT_BRUSH_SETTING_HARDNESS;
    EXPECT_EQ(brush.getBaseValue(hardness), 0.25f);
    EXPECT_EQ(brush.getMappingN(hardness, MYPAINT_BRUSH_INPUT_RANDOM), 0);
    EXPECT_EQ(brush.getMappingN(hardness, MYPAINT_BRUSH_INPUT_SPEED1), 2);
  }
}
