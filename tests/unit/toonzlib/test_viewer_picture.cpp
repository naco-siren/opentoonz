// The read-only viewer on the CPU (toonz/viewer/viewerpicture.h, step 3 of
// doc/nexttoonz_phase3_canvas.md): two scenes at three views each, as the
// iPad demo shell's viewer draws them. With NEXTTOONZ_VIEWER_DUMP=<folder>
// the pictures are written there as the shell's --dump-viewer writes them
// (<scene>_<view>.bgra: B G R A, premultiplied, the top row first), for the
// comparison of the iPad with the desktop (tools/ios/compare_camstand.sh).

#include <gtest/gtest.h>

#include "toonzlib_test_env.h"

#include "traster.h"
#include "tvectorrasterizer.h"
#include "toonz/tcamera.h"
#include "toonz/toonzscene.h"
#include "toonz/viewer/viewerpicture.h"

#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>

namespace {

class ViewerPictures : public ::testing::TestWithParam<const char *> {
protected:
  bool m_wasSelected = false;  // put back afterwards
  std::unique_ptr<ToonzScene> m_scene;

  void SetUp() override {
    if (!TVectorRasterizer::isAvailable())
      GTEST_SKIP() << "this build has no rasteriser but OpenGL";
    m_wasSelected = TVectorRasterizer::isSelected();
    TVectorRasterizer::select(true);
    m_scene.reset(new ToonzScene());
    m_scene->load(nexttoonz_test::fixturePath(std::string("scenes/") +
                                              GetParam() + ".tnz"));
  }
  void TearDown() override { TVectorRasterizer::select(m_wasSelected); }

  // As demo_core.cpp's nt_demo_viewer_render().
  TRaster32P draw(double zoom, const TPointD &pan,
                  ViewerPicture::Options options) {
    TRaster32P ras(640, 360);
    options.view = TTranslation(pan) * TScale(zoom) *
                   ViewerPicture::fitCamera(m_scene.get(), 0, ras->getSize(),
                                            0.9);
    EXPECT_TRUE(ViewerPicture::draw(ras, m_scene.get(), 0, options));
    return ras;
  }
};

ViewerPicture::Options everything() {
  ViewerPicture::Options options;
  options.colorCard = options.safeAreas = options.fieldGuide = true;
  options.safeAreaList = {{80, 80, TPixel32::Red}, {90, 90, TPixel32::Red}};
  return options;
}

void dump(const std::string &name, const TRaster32P &ras) {
  const char *folder = std::getenv("NEXTTOONZ_VIEWER_DUMP");
  if (!folder) return;
  const std::string path = std::string(folder) + "/" + name + ".bgra";
  FILE *f                = std::fopen(path.c_str(), "wb");
  ASSERT_TRUE(f) << path;
  for (int y = ras->getLy() - 1; y >= 0; --y)
    for (int x = 0; x < ras->getLx(); ++x) {
      const TPixel32 &p        = ras->pixels(y)[x];
      const unsigned char c[4] = {p.b, p.g, p.r, p.m};
      std::fwrite(c, 1, 4, f);
    }
  std::fclose(f);
}

int count(const TRaster32P &ras, const TPixel32 &color) {
  int n = 0;
  for (int y = 0; y < ras->getLy(); ++y)
    for (int x = 0; x < ras->getLx(); ++x) n += ras->pixels(y)[x] == color;
  return n;
}

}  // namespace

TEST_P(ViewerPictures, AreDrawn) {
  const std::string name = GetParam();
  const TRaster32P fit   = draw(1, TPointD(), everything());
  dump(name + "_fit", fit);
  dump(name + "_in", draw(3.5, TPointD(120, -35.5), everything()));
  dump(name + "_out", draw(0.3, TPointD(-60, 20), ViewerPicture::Options()));

  // everything is opaque, and the camera's box is there
  for (int y = 0; y < fit->getLy(); ++y)
    for (int x = 0; x < fit->getLx(); ++x)
      ASSERT_EQ(fit->pixels(y)[x].m, 255) << x << ", " << y;
  EXPECT_GT(count(fit, TPixel32::Red), 500);
}

// The scene is the one ToonzScene::renderFrame() draws: with nothing around
// it and the camera filling the picture, the two are the same pixels.
TEST_P(ViewerPictures, TheSceneIsTheCameraStands) {
  ViewerPicture::Options bare;
  bare.table = bare.camera = false;
  bare.background          = TPixel32(255, 255, 255);

  const TDimension size = m_scene->getCurrentCamera()->getRes();
  TRaster32P expected(size), viewer(size);
  expected->fill(TPixel32(255, 255, 255));
  m_scene->renderFrame(expected, 0, 0, false);
  bare.view = ToonzScene::getFrameViewAff(size, 0, m_scene->getXsheet());
  ASSERT_TRUE(ViewerPicture::draw(viewer, m_scene.get(), 0, bare));
  int differing = 0;
  for (int y = 0; y < size.ly; ++y)
    for (int x = 0; x < size.lx; ++x)
      differing += expected->pixels(y)[x] != viewer->pixels(y)[x];
  EXPECT_EQ(differing, 0);
}

INSTANTIATE_TEST_SUITE_P(BasicScenes, ViewerPictures,
                         ::testing::Values("vector_basic", "raster_png_basic",
                                           "toonz_raster_basic"));
