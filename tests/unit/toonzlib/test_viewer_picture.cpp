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
#include "toonz/txshcell.h"
#include "toonz/txsheet.h"
#include "toonz/txshsimplelevel.h"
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

// Other frames shine through, under the one that is there: only where they
// are drawn is anything different, and it is without them once they are off.
TEST_P(ViewerPictures, OtherFramesShineThrough) {
  ASSERT_GT(m_scene->getFrameCount(), 0);
  // a column with one drawing is followed by another
  TXsheet *xsh = m_scene->getXsheet();
  int column   = 0;
  while (column < xsh->getColumnCount() &&
         !xsh->getCell(0, column).getSimpleLevel())
    ++column;
  TXshSimpleLevel *sl = xsh->getCell(0, column).getSimpleLevel();
  ASSERT_TRUE(sl);
  xsh->insertCells(0, column, 1);  // the first row is empty now

  ViewerPicture::Options options;
  options.table = options.camera = false;
  options.column                 = column;
  const TRaster32P bare          = draw(1, TPointD(), options);
  options.onionSkin.setMos(1, true);
  const TRaster32P off = draw(1, TPointD(), options);
  options.onionSkin.enable(true);
  const TRaster32P on = draw(1, TPointD(), options);
  options.onionSkin.setMosOpacity(1, 1);
  const TRaster32P whole = draw(1, TPointD(), options);
  options.onionSkin.setMosOpacity(1, 0);
  const TRaster32P none = draw(1, TPointD(), options);
  options.onionSkin.setMosOpacity(1, -1);
  options.column         = column + 1;
  const TRaster32P other = draw(1, TPointD(), options);
  options.onionSkin.setIsWholeScene(true);
  const TRaster32P all = draw(1, TPointD(), options);
  const auto differing = [](const TRaster32P &a, const TRaster32P &b) {
    int n = 0;
    for (int y = 0; y < a->getLy(); ++y)
      for (int x = 0; x < a->getLx(); ++x)
        n += a->pixels(y)[x] != b->pixels(y)[x];
    return n;
  };
  EXPECT_EQ(differing(bare, off), 0);
  EXPECT_GT(differing(bare, on), 100);
  EXPECT_GT(differing(on, whole), 100);
  EXPECT_EQ(differing(bare, none), 0);
  EXPECT_EQ(differing(bare, other), 0);
  EXPECT_GT(differing(bare, all), 100);

  // and in 3D
  options.column        = column;
  options.in3d          = true;
  const TRaster32P on3d = draw(1, TPointD(), options);
  options.onionSkin.enable(false);
  EXPECT_GT(differing(draw(1, TPointD(), options), on3d), 100);
}

INSTANTIATE_TEST_SUITE_P(BasicScenes, ViewerPictures,
                         ::testing::Values("vector_basic", "raster_png_basic",
                                           "toonz_raster_basic"));

//-----------------------------------------------------------------------------
// Step 5: Plastic deformations, meshes and the 3D view without OpenGL.

namespace {

class ViewerStage : public ::testing::Test {
protected:
  bool m_wasSelected = false;

  void SetUp() override {
    if (!TVectorRasterizer::isAvailable())
      GTEST_SKIP() << "this build has no rasteriser but OpenGL";
    m_wasSelected = TVectorRasterizer::isSelected();
    TVectorRasterizer::select(true);
  }
  void TearDown() override { TVectorRasterizer::select(m_wasSelected); }

  std::unique_ptr<ToonzScene> load(const std::string &name) {
    std::unique_ptr<ToonzScene> scene(new ToonzScene());
    scene->load(nexttoonz_test::fixturePath("scenes/" + name + ".tnz"));
    return scene;
  }
  TRaster32P draw(ToonzScene *scene, int row, ViewerPicture::Options options) {
    TRaster32P ras(640, 360);
    options.view =
        ViewerPicture::fitCamera(scene, row, ras->getSize(), 0.9);
    options.look.zoom = 0.4 * options.view.a11;
    EXPECT_TRUE(ViewerPicture::draw(ras, scene, row, options));
    return ras;
  }
};

int differing(const TRaster32P &a, const TRaster32P &b) {
  int n = 0;
  for (int y = 0; y < a->getLy(); ++y)
    for (int x = 0; x < a->getLx(); ++x)
      n += a->pixels(y)[x] != b->pixels(y)[x];
  return n;
}

}  // namespace

// The arm of plastic_basic: straight in the drawing, bent by its skeleton.
TEST_F(ViewerStage, PlasticDeformationsAreSeen) {
  std::unique_ptr<ToonzScene> scene = load("plastic_basic");
  ViewerPicture::Options options;
  options.table = options.camera = options.meshes = false;
  options.background                              = TPixel32(255, 255, 255);

  const TRaster32P first = draw(scene.get(), 0, options);
  const TRaster32P later = draw(scene.get(), 5, options);
  dump("plastic_basic_0", first);
  dump("plastic_basic_5", later);

  const TPixel32 fill(90, 170, 240);  // the colour of the arm
  EXPECT_GT(count(first, fill), 5000);
  EXPECT_NEAR(count(first, fill), count(later, fill), 1500);
  EXPECT_GT(differing(first, later), 2000);

  // the wires are the green of the desktop's
  options.meshes          = true;
  const TRaster32P meshes = draw(scene.get(), 5, options);
  dump("plastic_basic_5_mesh", meshes);
  EXPECT_GT(differing(later, meshes), 3000);
}

// Every plane where Look::plane() puts it, the box and the camera around.
TEST_F(ViewerStage, TheSceneIn3d) {
  for (const char *name : {"stage_showcase", "vector_basic", "toonz_raster_basic",
                           "plastic_basic"}) {
    std::unique_ptr<ToonzScene> scene = load(name);
    ViewerPicture::Options options;
    options.in3d      = true;
    options.colorCard = std::string(name) == "plastic_basic";
    for (double phi : {-30.0, 30.0, 90.0}) {
      options.look.phi   = phi;
      options.look.theta = phi == 90 ? 0 : 20;
      options.camera     = true;
      const TRaster32P with = draw(scene.get(), 0, options);
      dump(std::string(name) + "_3d_" + std::to_string((int)phi), with);
      options.camera           = false;
      const TRaster32P without = draw(scene.get(), 0, options);
      EXPECT_GT(differing(with, without), phi == 90 ? 50 : 300) << phi;
    }
    // from the front there is no depth: the drawings are the flat view's,
    // on the same pixels
    options.look.phi = options.look.theta = 0;
    options.camera                        = false;
    EXPECT_GT(differing(draw(scene.get(), 0, options),
                        TRaster32P(TDimension(640, 360))),
              1000);
  }
}
