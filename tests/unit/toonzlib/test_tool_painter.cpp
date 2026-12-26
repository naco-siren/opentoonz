// What the tools draw with (toonz/viewer/toolpainter.h): which calls reach
// the canvas, seen through the recorder. What it looks like is pinned with
// the tools themselves (../tnztools_gl).

#include <gtest/gtest.h>

#include "canvas/tcanvashittester.h"
#include "canvas/tcanvasrecorder.h"
#include "toonz/strokegenerator.h"
#include "toonz/viewer/strokegeneratorpainter.h"
#include "toonz/viewer/toolpainter.h"

#include <cmath>
#include <functional>
#include <string>

namespace {

const TCanvasIRect kBounds(0, 0, 320, 180);

std::string drawn(const std::function<void(TToolPainter &)> &draw) {
  TCanvasRecorder recorder(kBounds);
  {
    TToolPainter painter(recorder);
    draw(painter);
  }
  return recorder.displayList().dump();
}

int count(const std::string &text, const std::string &what) {
  int n = 0;
  for (std::size_t i = text.find(what); i != std::string::npos;
       i             = text.find(what, i + 1))
    ++n;
  return n;
}

}  // namespace

TEST(ToolPainter, LinesOfOneStyleGoTogether) {
  const std::string text = drawn([](TToolPainter &painter) {
    painter.setColor(TPixel32::Red);
    painter.drawSegment({0, 0}, {10, 0});
    painter.setColor(TPixel32::Red);  // changes nothing
    painter.drawRect(0, 0, 5, 5);
    painter.setColor(TPixel32::Blue);
    painter.drawSegment({0, 0}, {0, 10});
  });
  EXPECT_EQ(count(text, "strokePath"), 2) << text;
  EXPECT_LT(text.find("color=(1 0 0 1)"), text.find("color=(0 0 1 1)"));
}

TEST(ToolPainter, NothingIsDrawnWithAStyleSetAfterIt) {
  const std::string text = drawn([](TToolPainter &painter) {
    painter.drawSegment({0, 0}, {10, 0});
    painter.setStipple(0xF0F0);
    painter.drawSegment({0, 5}, {10, 5});
    painter.setSolid();
    painter.setContrast(true);
    painter.drawSegment({0, 9}, {10, 9});
    painter.setContrast(false);
  });
  EXPECT_EQ(count(text, "strokePath"), 3) << text;
  EXPECT_EQ(count(text, "dash"), 1) << text;
  EXPECT_EQ(count(text, "contrast"), 1) << text;
}

TEST(ToolPainter, TheTransformAndTheStyleAreSavedEachOnItsOwn) {
  TCanvasRecorder recorder(kBounds);
  TToolPainter painter(recorder);
  painter.setLineWidth(3);
  painter.saveStyle();
  painter.save();
  painter.scale(4);
  painter.setLineWidth(5);
  EXPECT_DOUBLE_EQ(painter.pixelSize(), 0.25);
  painter.restore();
  EXPECT_DOUBLE_EQ(painter.pixelSize(), 1);
  EXPECT_DOUBLE_EQ(painter.lineWidth(), 5);
  painter.restoreStyle();
  EXPECT_DOUBLE_EQ(painter.lineWidth(), 3);
}

TEST(ToolPainter, WhatWasSavedIsRestoredAtTheEnd) {
  TCanvasRecorder recorder(kBounds);
  {
    TToolPainter painter(recorder);
    painter.save();
    painter.save();
    painter.translate(3, 4);
  }
  EXPECT_EQ(recorder.saveCount(), 0);
  EXPECT_TRUE(recorder.transform().isIdentity());
}

TEST(ToolPainter, NamesGoAroundWhatIsDrawnUnderThem) {
  const std::string text = drawn([](TToolPainter &painter) {
    painter.drawSegment({0, 0}, {10, 0});
    painter.pushId(5);
    painter.drawSegment({0, 5}, {10, 5});
    painter.popId();
    painter.drawSegment({0, 9}, {10, 9});
  });
  EXPECT_EQ(count(text, "strokePath"), 3) << text;
  const std::size_t name = text.find("id 5"), end = text.find("endid");
  const std::size_t second =
      text.find("strokePath", text.find("strokePath") + 1);
  EXPECT_LT(name, second);
  EXPECT_LT(second, end);
  EXPECT_LT(end, text.rfind("strokePath"));
}

// A colour between two vertices: a gradient along the line.
TEST(ToolPainter, TheColourMayChangeAlongALine) {
  const std::string text = drawn([](TToolPainter &painter) {
    painter.begin(TToolPainter::LineStrip);
    painter.setColor(1, 0, 0);
    painter.vertex(0, 0);
    painter.setColor(0, 0, 1);
    painter.vertex(10, 0);
    painter.vertex(20, 0);
    painter.end();
  });
  EXPECT_EQ(count(text, "strokePath"), 2) << text;
  EXPECT_EQ(count(text, "linear"), 1) << text;
}

TEST(ToolPainter, KnowsTheVisibleAreaAndTheDepth) {
  TCanvasRecorder recorder(kBounds);
  TToolPainter::View view;
  view.zAxis = TPointD(0, 6);
  TToolPainter painter(recorder, view);
  painter.translate(160, 90);
  painter.scale(2);
  const TPointD corner = painter.toVisibleArea() * TPointD(80, 45);
  EXPECT_NEAR(corner.x, 1, 1e-9);
  EXPECT_NEAR(corner.y, 1, 1e-9);
  EXPECT_NEAR(painter.depth().x, 0, 1e-9);
  EXPECT_NEAR(painter.depth().y, 3, 1e-9);
  painter.resetTransform();
  EXPECT_NEAR(painter.pixelSize(), 1, 1e-9);
}

TEST(ToolPainter, WithoutAShellThereIsNoText) {
  EXPECT_EQ(drawn([](TToolPainter &painter) {
              painter.drawText(TPointD(3, 4), std::string("Rotate"));
              EXPECT_EQ(painter.textWidth("Rotate"), 0);
            }),
            "");
}

// A picture stays its own size, on whole pixels, whatever the transform.
TEST(ToolPainter, PixelsAreTheDevicesOwn) {
  const std::vector<unsigned char> pixels(6 * 4 * 4, 255);
  TCanvasImage image;
  image.pixels   = pixels.data();
  image.width    = 6;
  image.height   = 4;
  image.rowBytes = 24;
  const auto hit = [&](double x, double y) {
    TCanvasHitTester canvas(kBounds, TCanvasAffine(), TCanvasPoint(x, y), 0.1);
    TToolPainter painter(canvas);
    painter.scale(10);
    painter.pushId(1);
    painter.drawPixels(TPointD(5, 5), TPointD(2, 0), image);
    painter.popId();
    painter.canvas();
    return canvas.hit() == 1;
  };
  EXPECT_TRUE(hit(52.5, 50.5));
  EXPECT_TRUE(hit(57.5, 53.5));
  EXPECT_FALSE(hit(51.5, 50.5));
  EXPECT_FALSE(hit(58.5, 50.5));
  EXPECT_FALSE(hit(57.5, 54.5));
}

TEST(ToolPainter, AStrokeBeingDrawnHasItsThicknessAndRoundEnds) {
  StrokeGenerator track;
  EXPECT_EQ(drawn([&](TToolPainter &painter) {
              drawAllFragments(painter, track);
              fillInside(painter, track);
            }),
            "");
  track.add(TThickPoint(0, 0, 4), 0);
  track.add(TThickPoint(20, 0, 4), 0);
  EXPECT_EQ(drawn([&](TToolPainter &painter) { fillInside(painter, track); }),
            "")
      << "two points go around nothing";
  track.add(TThickPoint(20, 20, 4), 0);

  const auto covers = [&](double x, double y, bool inside) {
    TCanvasHitTester canvas(kBounds, TCanvasAffine(), TCanvasPoint(x, y), 0.1);
    TToolPainter painter(canvas);
    painter.pushId(1);
    if (inside)
      fillInside(painter, track);
    else
      drawAllFragments(painter, track);
    painter.popId();
    painter.canvas();
    return canvas.hit() == 1;
  };
  EXPECT_TRUE(covers(10, 2, false));
  EXPECT_TRUE(covers(-3, 0, false)) << "the disk at the start";
  EXPECT_TRUE(covers(20, 23, false)) << "and at the end";
  EXPECT_FALSE(covers(10, 7, false));
  EXPECT_TRUE(covers(17, 10, true));
  EXPECT_FALSE(covers(10, 15, true));
}
