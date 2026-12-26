// The viewer's overlays (toonz/viewer/vieweroverlay.h) without a window system:
// what they ask of the canvas, call by call, pinned as text (the same on
// every platform), and that the CPU rasteriser draws them. That they are
// what the OpenGL viewer has always drawn is ../toonzlib_gl's to say.

#include <gtest/gtest.h>

#include "toonzlib_test_env.h"

#include "canvas/tcanvasrecorder.h"
#include "traster.h"
#include "tvectorrasterizer.h"

#include "toonz/stage.h"
#include "toonz/viewer/vieweroverlay.h"

#include <sstream>

using namespace ViewerOverlay;

namespace {

const TRectD kCamera(-480, -270, 480, 270);

// Says what it was asked to write.
struct TextLog {
  std::ostringstream lines;
  TextPainter painter() {
    return [this](TCanvas &, const TPointD &pos, double scale,
                  const std::string &text, const TCanvasColor &) {
      lines << "text " << pos.x << " " << pos.y << " x" << scale << " " << text
            << "\n";
    };
  }
};

void drawAll(TCanvas &canvas, const TextPainter &text) {
  Guides guides;
  guides.xs = {40}, guides.ys = {-60, 10};
  drawColorCard(canvas, kCamera, TPixel32(250, 250, 240));
  drawFieldGuide(canvas, 4, 1.5, text);
  drawGuides(canvas, TRectD(-601, -402, 603, 404), 0.4, guides);
  drawCameraBox(canvas, kCamera, 2, CameraLine::Dashed);
  drawCameraName(canvas, kCamera, "Camera1", CameraLine::Dashed, text);
  drawCameraBox(canvas, kCamera, 2, CameraLine::Reference);
  drawSubCamera(canvas, TRectD(-100, -40, 220, 180), 2);
  drawSafeAreas(canvas, kCamera, {{80, 80, TPixel32(255, 0, 0)},
                                  {90, 92.5, TPixel32(0, 90, 255)}});
  drawCameraGuide(canvas, TRectD(-360, -270, 360, 270));
  drawCameraGuide(canvas, TRectD());  // nothing
  drawCameraMask(canvas, TRectD(-600, -400, 600, 400), kCamera,
                 TPixel32(64, 65, 66));
}

}  // namespace

TEST(ViewerOverlayCanvas, WhatIsAskedOfTheCanvas) {
  TCanvasRecorder recorder(TCanvasIRect(0, 0, 400, 300));
  TextLog log;
  drawAll(recorder, log.painter());
  nexttoonz_test::expectPinnedText("vieweroverlay", "calls",
                                   recorder.displayList().dump() + log.lines.str());
}

TEST(ViewerOverlayCanvas, WhatIsAskedOfTheCanvasSinceStep4) {
  TCanvasRecorder recorder(TCanvasIRect(0, 0, 400, 300));
  TextLog log;
  drawLevelBox(recorder, TRectD(-310.5, -200, 299, 187.25),
               TPixel32(255, 255, 255));
  drawPreviewPending(recorder, kCamera);
  MotionPath path;
  path.line = {{-300, 0}, {0, 150}, {300, 20}}, path.points = {{0, 150}};
  drawMotionPath(recorder, path, log.painter());
  path.selected = path.hasCentre = true;
  path.centre                    = TTranslation(33, -21) * TScale(2);
  drawMotionPath(recorder, path, log.painter());
  drawLocatorCross(recorder);
  drawStatus(recorder, TPointD(-190, 130), 2, {"FROZEN", "Ink Check"},
             log.painter());
  nexttoonz_test::expectPinnedText("vieweroverlay", "calls_step4",
                                   recorder.displayList().dump() + log.lines.str());
}

TEST(ViewerOverlayCanvas, NoTextWithoutATextPainter) {
  TCanvasRecorder recorder(TCanvasIRect(0, 0, 400, 300));
  drawCameraName(recorder, kCamera, "Camera1", CameraLine::Dashed,
                 TextPainter());
  drawFieldGuide(recorder, 4, 1.5, TextPainter());
  EXPECT_FALSE(recorder.displayList().dump().empty());
}

// On the CPU, into a raster: a dashed red border on the camera's edge, its
// outside masked, its inside left alone.
TEST(ViewerOverlayCanvas, DrawnIntoARaster) {
  if (!TVectorRasterizer::isAvailable())
    GTEST_SKIP() << "this build has no rasteriser but OpenGL";
  TRaster32P raster(400, 300);
  raster->fill(TPixel32(255, 255, 255));
  ASSERT_TRUE(TVectorRasterizer::drawOnCanvas(raster, [](TCanvas &canvas) {
    canvas.concat(TCanvasAffine(0.25, 0, 200, 0, 0.25, 150));
    drawCameraMask(canvas, TRectD(0, 0, 400, 300), kCamera,
                   TPixel32(64, 65, 66));
    drawCameraBox(canvas, kCamera, 4, CameraLine::Dashed);
  }));
  // the camera is 80..320 by 82.5..217.5
  EXPECT_EQ(raster->pixels(150)[40], TPixel32(64, 65, 66));
  EXPECT_EQ(raster->pixels(250)[200], TPixel32(64, 65, 66));
  EXPECT_EQ(raster->pixels(120)[120], TPixel32(255, 255, 255));
  int red = 0, other = 0;
  for (int y = 90; y < 210; ++y) {
    const TPixel32 p = raster->pixels(y)[80];
    const TPixel32 q = raster->pixels(y)[79];
    if (p == TPixel32(255, 0, 0) || q == TPixel32(255, 0, 0))
      ++red;
    else
      ++other;
  }
  EXPECT_NEAR(red, 60, 2) << "two on, two off";
  EXPECT_NEAR(other, 60, 2);
}
