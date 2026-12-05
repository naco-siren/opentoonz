// toonzlib without its OpenGL (step 17.1d of doc/nexttoonz_core_noqt.md,
// decisions Q17.1-B, C): this test program does not install toonzglview,
// as the iPad and the build without Qt will not. A RasterPainter with no
// raster and no OpenGL draws nothing and says so (no null OpenGL backend is
// called); with setDrawWhatItCan() it leaves out what the CPU cannot draw
// and notes it; renderFrame() with neither the CPU nor OpenGL leaves the
// raster as it was and warns once; the warnings come once per reason.
//
// Without Qt these run once toonzlib links into that build (the end of step
// 18, decision Q17.1-G); here they run with Qt, toonzglview left out.

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "tmessage.h"
#include "traster.h"
#include "tvectorrasterizer.h"

#include "toonz/stage.h"
#include "toonz/stagevisitor.h"
#include "toonz/toonzscene.h"
#include "toonz/tcamera.h"
#include "toonz/tstageobjecttree.h"
#include "toonz/txsheet.h"
#include "toonz/withoutopengl.h"

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using nexttoonz_test::fixturePath;

namespace {

std::vector<std::string> g_warnings;
void keep(const TMessage &m) {
  if (m.level == TMessage::Warning) g_warnings.push_back(messagePlainText(m));
}

// The messages of a block, the sink put back afterwards.
struct Warnings {
  TMessageSink previous;
  Warnings() {
    g_warnings.clear();
    previous = setMessageSink(&keep);
  }
  ~Warnings() { setMessageSink(previous); }
};

std::unique_ptr<ToonzScene> loadScene(const std::string &name) {
  std::unique_ptr<ToonzScene> scene(new ToonzScene());
  scene->load(fixturePath("scenes/" + name + ".tnz"));
  return scene;
}

TAffine viewAffOf(ToonzScene &scene, const TDimension &size, int row) {
  TXsheet *xsh             = scene.getXsheet();
  TStageObjectTree *tree   = xsh->getStageObjectTree();
  const TDimensionD &cam   = tree->getCurrentCamera()->getSize();
  const double sc          = std::min(size.lx / cam.lx, size.ly / cam.ly);
  const TAffine &cameraAff = xsh->getPlacement(tree->getCurrentCameraId(), row);
  return TScale(sc / Stage::inch) * cameraAff.inv();
}

long drawnPixels(const TRaster32P &ras) {
  long n = 0;
  for (int y = 0; y < ras->getLy(); ++y)
    for (int x = 0; x < ras->getLx(); ++x) n += ras->pixels(y)[x].m != 0;
  return n;
}

// The CPU rasteriser as the test says, put back afterwards.
class WithoutOpenGl : public ::testing::Test {
protected:
  bool m_wasSelected = false;
  void SetUp() override {
    ASSERT_EQ(Stage::rasterPainterGl(), nullptr)
        << "this test program must not install toonzglview";
    m_wasSelected = TVectorRasterizer::isSelected();
  }
  void TearDown() override { TVectorRasterizer::select(m_wasSelected); }
};

}  // namespace

// No raster, no OpenGL: nothing drawn, nothing crashes, the painter says so.
TEST_F(WithoutOpenGl, APainterWithNowhereToDrawDrawsNothing) {
  std::unique_ptr<ToonzScene> scene = loadScene("vector_basic");
  ImagePainter::VisualSettings vs;
  const TDimension size(160, 90);
  for (bool goOn : {false, true}) {
    Stage::RasterPainter painter(size, viewAffOf(*scene, size, 0),
                                 TRect(size), vs, false);
    painter.setDrawWhatItCan(goOn);
    Stage::visit(painter, scene.get(), scene->getXsheet(), 0);
    painter.beginMask();
    painter.enableMask();
    painter.disableMask();
    painter.endMask();
    painter.flushRasterImages();
    EXPECT_EQ(painter.hasTargetFailed(), !goOn);
    EXPECT_TRUE(painter.missing() & ::WithoutOpenGl::NoContext);
  }
}

// What the CPU cannot draw (here the colour channels' mask): the painter
// gives up, as before (the caller then uses OpenGL), or with
// setDrawWhatItCan() draws the rest and notes it.
TEST_F(WithoutOpenGl, WhatTheCpuCannotDrawIsLeftOutOnlyWhenAsked) {
  if (!TVectorRasterizer::isAvailable()) GTEST_SKIP() << "no CPU rasteriser";
  TVectorRasterizer::select(true);
  std::unique_ptr<ToonzScene> scene = loadScene("vector_basic");
  ImagePainter::VisualSettings vs;
  vs.m_colorMask = 1;  // a channel
  const TDimension size(160, 90);
  for (bool goOn : {false, true}) {
    TRaster32P frame(size);
    frame->clear();
    Stage::RasterPainter painter(size, viewAffOf(*scene, size, 0),
                                 TRect(size), vs, false);
    painter.setTarget(frame);
    painter.setDrawWhatItCan(goOn);
    Stage::visit(painter, scene.get(), scene->getXsheet(), 0);
    painter.flushRasterImages();
    EXPECT_EQ(painter.hasTargetFailed(), !goOn);
    EXPECT_TRUE(painter.missing() & ::WithoutOpenGl::ColorMask);
    if (goOn) EXPECT_GT(drawnPixels(frame), 100);
  }
}

// renderFrame() with neither the CPU rasteriser nor OpenGL: the raster as it
// was, and one warning; with the CPU, a frame it draws whole, no warning.
TEST_F(WithoutOpenGl, RenderFrameSaysWhatItLeftOut) {
  std::unique_ptr<ToonzScene> scene = loadScene("vector_basic");
  {
    TVectorRasterizer::select(false);
    Warnings w;
    TRaster32P ras(160, 90);
    ras->fill(TPixel32(255, 255, 255, 255));
    scene->renderFrame(ras, 0, 0, false);
    long white = 0;
    for (int y = 0; y < ras->getLy(); ++y)
      for (int x = 0; x < ras->getLx(); ++x)
        white += ras->pixels(y)[x] == TPixel32(255, 255, 255, 255);
    EXPECT_EQ(white, 160L * 90L);
    ASSERT_EQ(g_warnings.size(), 1u);
    EXPECT_NE(g_warnings[0].find("Everything was left out"), std::string::npos)
        << g_warnings[0];
  }
  if (TVectorRasterizer::isAvailable()) {
    TVectorRasterizer::select(true);
    Warnings w;
    TRaster32P ras(160, 90);
    ras->clear();
    scene->renderFrame(ras, 0, 0, false);
    EXPECT_GT(drawnPixels(ras), 100);
    EXPECT_TRUE(g_warnings.empty());
  }
}

// One warning per reason: report() each time it is called with it,
// reportInRender() once in a render.
TEST_F(WithoutOpenGl, WarningsComeOncePerReason) {
  {
    Warnings w;
    ::WithoutOpenGl::report(::WithoutOpenGl::Mask | ::WithoutOpenGl::Plastic);
    ASSERT_EQ(g_warnings.size(), 2u);
    EXPECT_EQ(g_warnings[0],
              "A Plastic deformation was left out: without OpenGL it cannot "
              "be drawn.");
    EXPECT_EQ(g_warnings[1],
              "A mask was left out: without OpenGL it cannot be drawn.");
  }
  {
    Warnings w;
    ::WithoutOpenGl::reportInRender(::WithoutOpenGl::PlasticFx);
    ::WithoutOpenGl::reportInRender(::WithoutOpenGl::PlasticFx);
    ::WithoutOpenGl::reportInRender(::WithoutOpenGl::PlasticFx |
                                    ::WithoutOpenGl::ToolStroke);
    EXPECT_EQ(g_warnings.size(), 2u);
  }
}
