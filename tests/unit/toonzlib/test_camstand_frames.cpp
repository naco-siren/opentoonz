// The camera-stand frames the iPad demo shell draws (step 18f of
// doc/nexttoonz_core_noqt.md): the three basic scenes of the reference
// project, frames 0, count/2 and count - 1, at 640 x 360 over white, as
// ToonzScene::renderFrame() draws them on the CPU (scene icons, printed
// frames). With NEXTTOONZ_CAMSTAND_DUMP=<folder> they are written there as
// the shell's --dump-camstand writes them (<scene>_<frame>_640x360.bgra:
// B G R A, premultiplied, the top row first), for the comparison of the
// iPad with the desktop (tools/ios/compare_camstand.sh).

#include <gtest/gtest.h>

#include "toonzlib_test_env.h"

#include "traster.h"
#include "tvectorrasterizer.h"
#include "toonz/toonzscene.h"

#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

namespace {

class CamstandFrames : public ::testing::TestWithParam<const char *> {
protected:
  bool m_wasSelected = false;  // put back afterwards
  void SetUp() override {
    if (!TVectorRasterizer::isAvailable())
      GTEST_SKIP() << "this build has no rasteriser but OpenGL";
    m_wasSelected = TVectorRasterizer::isSelected();
    TVectorRasterizer::select(true);
  }
  void TearDown() override { TVectorRasterizer::select(m_wasSelected); }
};

// as demo_core.cpp's toImage(): B G R A (TPixel32 on Apple and on
// little-endian Linux), the top row first
void dump(const std::string &folder, const std::string &name,
          const TRaster32P &ras) {
  const std::string path = folder + "/" + name;
  FILE *f                = std::fopen(path.c_str(), "wb");
  ASSERT_TRUE(f) << path;
  for (int y = ras->getLy() - 1; y >= 0; --y)
    for (int x = 0; x < ras->getLx(); ++x) {
      const TPixel32 &p      = ras->pixels(y)[x];
      const unsigned char c[4] = {p.b, p.g, p.r, p.m};
      std::fwrite(c, 1, 4, f);
    }
  std::fclose(f);
}

}  // namespace

TEST_P(CamstandFrames, AreDrawn) {
  std::unique_ptr<ToonzScene> scene(new ToonzScene());
  scene->load(nexttoonz_test::fixturePath(std::string("scenes/") + GetParam() +
                                          ".tnz"));
  const int count = scene->getFrameCount();
  ASSERT_GT(count, 1);
  const char *folder = std::getenv("NEXTTOONZ_CAMSTAND_DUMP");
  for (int frame : {0, count / 2, count - 1}) {
    SCOPED_TRACE("frame " + std::to_string(frame));
    TRaster32P ras(640, 360);
    ras->fill(TPixel32(255, 255, 255, 255));
    scene->renderFrame(ras, frame, 0, false);
    long drawn = 0;
    for (int y = 0; y < ras->getLy(); ++y)
      for (int x = 0; x < ras->getLx(); ++x)
        drawn += ras->pixels(y)[x] != TPixel32(255, 255, 255, 255);
    EXPECT_GT(drawn, 300);
    if (folder)
      dump(folder,
           std::string(GetParam()) + "_" + std::to_string(frame) +
               "_640x360.bgra",
           ras);
  }
}

INSTANTIATE_TEST_SUITE_P(BasicScenes, CamstandFrames,
                         ::testing::Values("vector_basic", "raster_png_basic",
                                           "toonz_raster_basic"));
