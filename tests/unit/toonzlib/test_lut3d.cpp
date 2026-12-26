// The monitor's table of colours (toonz/viewer/lut3d.h): the two file
// formats, what is said about files that are wrong, and the arithmetic
// against the one toonzqt/lutcalibrator.cpp had.

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "tconvert.h"

#include "toonz/viewer/lut3d.h"

#include <cmath>
#include <functional>
#include <sstream>

namespace {

// Red, green, blue at a point of the axes, 0-1, to what the monitor gets.
std::string triple(double r, double g, double b) {
  std::ostringstream s;
  s << std::sqrt(r) * 1.2 - 0.1 << " " << g * g << " " << 0.3 * r + 0.7 * b;
  return s.str();
}

std::string cubeText(int size, const std::string &header) {
  std::ostringstream s;
  s << "\xEF\xBB\xBF# made by a test\r\nTITLE \"a table\"\r\n\r\n"
    << "  lut_3d_size   " << size << "\r\n"
    << header;
  for (int b = 0; b < size; ++b)
    for (int g = 0; g < size; ++g)
      for (int r = 0; r < size; ++r)
        s << triple(r / (size - 1.0), g / (size - 1.0), b / (size - 1.0))
          << "\r\n";
  return s.str();
}

Lut3d cube(int size, const std::string &header = "") {
  Lut3d lut;
  std::istringstream file(cubeText(size, header));
  std::wstring error;
  EXPECT_TRUE(lut.readCube(file, error)) << ::to_string(error);
  return lut;
}

std::string cubeError(const std::string &text) {
  Lut3d lut;
  std::istringstream file(text);
  std::wstring error;
  EXPECT_FALSE(lut.readCube(file, error));
  EXPECT_TRUE(lut.isEmpty());
  return ::to_string(error);
}

std::string meshError(const std::string &text) {
  Lut3d lut;
  std::istringstream file(text);
  std::wstring error;
  EXPECT_FALSE(lut.read3dl(file, error));
  EXPECT_TRUE(lut.isEmpty());
  return ::to_string(error);
}

// LutManager::convert() as it was.
void oldConvert(const Lut3d &lut, float &r, float &g, float &b) {
  const auto clamp01 = [](float v) { return v < 0 ? 0 : v > 1 ? 1 : v; };
  const auto lerp    = [](float val1, float val2, float ratio) {
    return val1 * (1.0f - ratio) + val2 * ratio;
  };
  const int n = lut.meshSize();
  float ratio[3], raw[3] = {r, g, b}, corner[2][2][2][3], result[3];
  int index[3][2];
  for (int c = 0; c < 3; c++) {
    raw[c]          = clamp01((raw[c] - lut.domainMin()[c]) /
                              (lut.domainMax()[c] - lut.domainMin()[c]));
    const float val = raw[c] * (float)(n - 1);
    index[c][0]     = (int)val;
    index[c][1]     = raw[c] >= 1.0f ? index[c][0] : index[c][0] + 1;
    ratio[c]        = val - (float)index[c][0];
  }
  for (int i = 0; i < 2; ++i)
    for (int j = 0; j < 2; ++j)
      for (int k = 0; k < 2; ++k)
        for (int c = 0; c < 3; ++c)
          corner[i][j][k][c] =
              lut.data()[(index[2][k] * n * n + index[1][j] * n + index[0][i]) *
                             3 +
                         c];
  for (int c = 0; c < 3; ++c)
    result[c] = clamp01(lerp(
        lerp(lerp(corner[0][0][0][c], corner[0][0][1][c], ratio[2]),
             lerp(corner[0][1][0][c], corner[0][1][1][c], ratio[2]), ratio[1]),
        lerp(lerp(corner[1][0][0][c], corner[1][0][1][c], ratio[2]),
             lerp(corner[1][1][0][c], corner[1][1][1][c], ratio[2]), ratio[1]),
        ratio[0]));
  r = result[0], g = result[1], b = result[2];
}

}  // namespace

TEST(Lut3d, ConvertsAsBefore) {
  const std::string headers[] = {"",
                                 "DOMAIN_MIN -0.1 0 0.2\nDOMAIN_MAX 1 2 .9\n",
                                 "LUT_3D_INPUT_RANGE 0.25 0.75\n"};
  for (int size : {2, 3, 17})
    for (const std::string &header : headers) {
      const Lut3d lut = cube(size, header);
      ASSERT_EQ(size, lut.meshSize());
      for (int r = 0; r < 256; r += 5)
        for (int g = 0; g < 256; g += 17)
          for (int b = 0; b < 256; b += 15) {
            float was[3] = {r / 255.f, g / 255.f, b / 255.f};
            float is[3]  = {was[0], was[1], was[2]};
            oldConvert(lut, was[0], was[1], was[2]);
            lut.convert(is[0], is[1], is[2]);
            for (int c = 0; c < 3; ++c) ASSERT_EQ(was[c], is[c]);
          }
    }
}

TEST(Lut3d, Pictures) {
  const Lut3d lut = cube(9);
  TRaster32P ras(64, 5);
  for (int y = 0; y < 5; ++y)
    for (int x = 0; x < 64; ++x)
      ras->pixels(y)[x] = TPixel32(x / 4 * 16, y * 60, (x * y) % 256);
  const TRaster32P picture = ras->clone();
  lut.convert(picture);
  for (int y = 0; y < 5; ++y)
    for (int x = 0; x < 64; ++x) {
      TPixel32 one = ras->pixels(y)[x];
      lut.convert(one);
      ASSERT_EQ(one, picture->pixels(y)[x]) << x << " " << y;
    }

  const TRaster32P same = ras->clone();
  Lut3d().convert(same);
  EXPECT_EQ(ras->pixels(3)[40], same->pixels(3)[40]);
}

TEST(Lut3d, MeshFiles) {
  // two bits in: five points; ten bits out; the blue axis the fastest
  std::ostringstream s;
  s << "3DMESH\nMesh 2 10\n0 256 512 768 1023\n";
  for (int r = 0; r < 5; ++r)
    for (int g = 0; g < 5; ++g)
      for (int b = 0; b < 5; ++b)
        s << r * 200 << " " << g * 100 << " " << 1023 - b << "\n";
  s << "LUT8\ngamma 1.0\n";
  std::istringstream file(s.str());
  Lut3d lut;
  std::wstring error;
  ASSERT_TRUE(lut.read3dl(file, error)) << ::to_string(error);
  ASSERT_EQ(5, lut.meshSize());
  const float *at = lut.data() + (3 * 25 + 2 * 5 + 1) * 3;  // b 3, g 2, r 1
  EXPECT_FLOAT_EQ(200 / 1023.f, at[0]);
  EXPECT_FLOAT_EQ(200 / 1023.f, at[1]);
  EXPECT_FLOAT_EQ(1020 / 1023.f, at[2]);
}

TEST(Lut3d, WhatIsWrongWithACube) {
  EXPECT_EQ("The .cube file does not contain LUT_3D_SIZE.", cubeError("# no"));
  EXPECT_EQ("Line 1: LUT_3D_SIZE must precede LUT data.", cubeError("0 0 0"));
  EXPECT_EQ("Line 3: Expected three floating-point values.",
            cubeError("\nLUT_3D_SIZE 2\n0 0 zero"));
  EXPECT_EQ("Line 1: LUT_3D_SIZE must be a single value from 2 to 129.",
            cubeError("LUT_3D_SIZE 130"));
  EXPECT_EQ("Line 1: 1D and shaper .cube LUTs are not supported.",
            cubeError("LUT_1D_SIZE 4"));
  EXPECT_EQ("Line 1: 2D .cube LUTs are not supported.",
            cubeError("LUT_2D_SIZE 4"));
  EXPECT_EQ("Line 1: Unsupported .cube header: SOMETHING  else",
            cubeError("  SOMETHING  else "));
  EXPECT_EQ("Line 3: Only color triples may follow LUT data.",
            cubeError("LUT_3D_SIZE 2\n0 0 0\nTITLE \"late\""));
  EXPECT_EQ("The .cube file contains 1 entries; expected 8.",
            cubeError("LUT_3D_SIZE 2\n0 0 0\n"));
  EXPECT_EQ("The .cube file contains too many LUT entries.",
            cubeError(cubeText(2, "") + "0 0 0\n"));
  EXPECT_EQ("Each .cube input-domain minimum must be less than its maximum.",
            cubeError(cubeText(2, "DOMAIN_MIN 0 1 0\n")));
  EXPECT_EQ(
      "Line 2: DOMAIN_MIN must contain three floating-point values and may not "
      "be combined with LUT_3D_INPUT_RANGE.",
      cubeError("LUT_3D_INPUT_RANGE 0 1\nDomain_Min 0 0 0"));
  EXPECT_EQ(
      "Line 2: LUT_3D_INPUT_RANGE must contain two floating-point values and "
      "may not be combined with DOMAIN_MIN/MAX.",
      cubeError("DOMAIN_MAX 1 1 1\nLUT_3D_INPUT_RANGE 0 1"));
}

TEST(Lut3d, WhatIsWrongWithAMesh) {
  EXPECT_EQ("Line 1: Expected the 3DMESH keyword.", meshError("MESH"));
  EXPECT_EQ("The Mesh header is missing.", meshError("3DMESH\n"));
  EXPECT_EQ("Line 2: Expected Mesh [input bit depth] [output bit depth].",
            meshError("3DMESH\nMesh 8 12"));
  EXPECT_EQ("The input grid line is missing.", meshError("3DMESH\nMesh 0 8"));
  EXPECT_EQ("Line 3: The input grid has the wrong size.",
            meshError("3DMESH\nMesh 0 8\n0 1 2"));
  EXPECT_EQ("The LUT contains 1 entries; expected 8.",
            meshError("3DMESH\nMesh 0 8\n0 255\n1 2 3"));
  EXPECT_EQ("Line 4: Expected three integer color values.",
            meshError("3DMESH\nMesh 0 8\n0 255\n1 2 3.5"));
}

TEST(Lut3d, FilesThatCannotBeLoaded) {
  Lut3d lut;
  std::wstring error;
  EXPECT_FALSE(lut.load(TFilePath("/nowhere/at all.cube"), error));
  EXPECT_EQ("Failed to Open 3D LUT File.", ::to_string(error));
  EXPECT_FALSE(
      lut.load(nexttoonz_test::fixturePath("scenes/vector_basic.tnz"), error));
  EXPECT_EQ(
      "Failed to Load 3D LUT File.\nSupported file types are .3dl and .cube.",
      ::to_string(error));
}
