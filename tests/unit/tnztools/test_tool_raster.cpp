// What the tools put into a drawing without a library to draw with
// (tools/toolraster.h). test_tool_raster_qt.cpp compares it with QPainter.

#include "tools_test_env.h"

#include "tools/toolraster.h"
#include "tools/toolutils.h"
#include "tstroke.h"
#include "ttoonzimage.h"

#include <cmath>

using namespace nexttoonz_test;

namespace {

TRaster32P empty(int lx, int ly) {
  TRaster32P ras(lx, ly);
  ras->clear();
  return ras;
}

double sumOfMatte(const TRaster32P &ras) {
  double sum = 0;
  for (int y = 0; y < ras->getLy(); ++y)
    for (int x = 0; x < ras->getLx(); ++x) sum += ras->pixels(y)[x].m / 255.0;
  return sum;
}

BrushPad hard() {
  BrushPad pad;
  pad.m_size  = 20;
  pad.m_stops = {{0.0, 255}, {1.0, 255}};
  return pad;
}

const TToolRaster raster;

}  // namespace

TEST(ToolRaster, ADiskCoversItsArea) {
  for (const TThickPoint &p :
       {TThickPoint(20, 20, 20), TThickPoint(20.3, 19.6, 7.5),
        TThickPoint(20.5, 20.5, 1)}) {
    const TRaster32P tips = empty(40, 40);
    raster.addTip(tips, hard(), p, 1);
    EXPECT_NEAR(sumOfMatte(tips), M_PI * p.thick * p.thick / 4,
                0.004 * p.thick * p.thick + 0.02);
  }
}

TEST(ToolRaster, WhatIsOutsideIsCut) {
  const TRaster32P tips = empty(40, 40);
  raster.addTip(tips, hard(), TThickPoint(0, 0, 20), 1);
  EXPECT_NEAR(sumOfMatte(tips), M_PI * 100 / 4, 0.5);
  raster.addTip(tips, hard(), TThickPoint(-100, 500, 20), 1);
  EXPECT_NEAR(sumOfMatte(tips), M_PI * 100 / 4, 0.5);
}

TEST(ToolRaster, ASoftTipFadesOut) {
  const TRaster32P tips = empty(41, 41);
  raster.addTip(tips, ToolUtils::getBrushPad(40, 0.2),
                TThickPoint(20.5, 20.5, 40), 1);
  EXPECT_EQ(tips->pixels(20)[20].m, 255);
  for (int x = 20; x < 40; ++x) {
    EXPECT_GE(tips->pixels(20)[x].m, tips->pixels(20)[x + 1].m) << x;
    EXPECT_EQ(tips->pixels(20)[x].m, tips->pixels(20)[40 - x].m) << x;
  }
  EXPECT_LT(tips->pixels(20)[39].m, 10);
}

TEST(ToolRaster, ADiskTakesThePlaceOfTheOpacity) {
  const TRaster32P tips = empty(40, 40);
  raster.stampDisk(tips, TThickPoint(20, 20, 20), 0.8);
  EXPECT_EQ(tips->pixels(20)[20].m, 204);
  raster.stampDisk(tips, TThickPoint(20, 20, 20), 0.4);
  EXPECT_EQ(tips->pixels(20)[20].m, 102);
}

TEST(ToolRaster, PaintsAndErases) {
  const TRaster32P tips = empty(40, 40);
  raster.addTip(tips, hard(), TThickPoint(20, 20, 20), 1);
  TRaster32P backup(40, 40), ras(40, 40);
  backup->fill(TPixel32::White);
  ras->copy(backup);
  const TRect rect(5, 5, 35, 35);

  raster.paint(ras, backup, tips, TPixel32(200, 10, 0), rect, 1);
  EXPECT_EQ(ras->pixels(20)[20], TPixel32(200, 10, 0));
  EXPECT_EQ(ras->pixels(20)[33], TPixel32::White);
  raster.paint(ras, backup, tips, TPixel32(200, 10, 0), rect, 0.5);
  EXPECT_NEAR(ras->pixels(20)[20].r, 228, 1);
  EXPECT_EQ(ras->pixels(20)[20].m, 255);

  raster.erase(ras, backup, tips, rect, 1);
  EXPECT_EQ(ras->pixels(20)[20], TPixel32(0, 0, 0, 0));
  EXPECT_EQ(ras->pixels(20)[33], TPixel32::White);

  TRasterGR8P grayBackup(40, 40), gray(40, 40);
  grayBackup->fill(TPixelGR8(90));
  gray->copy(grayBackup);
  raster.paint(gray, grayBackup, tips, TPixel32(30, 30, 30), rect, 1);
  EXPECT_EQ(gray->pixels(20)[20].value, 30);
  raster.erase(gray, grayBackup, tips, rect, 1);
  EXPECT_EQ(gray->pixels(20)[20].value, 255);
  EXPECT_EQ(gray->pixels(20)[33].value, 90);
}

TEST(ToolRaster, AShapeIsFilled) {
  std::vector<TThickPoint> points;
  for (const TPointD &p :
       {TPointD(105, 205), TPointD(120, 205), TPointD(135, 205),
        TPointD(135, 215), TPointD(135, 225), TPointD(120, 225),
        TPointD(105, 225), TPointD(105, 215), TPointD(105, 205)})
    points.push_back(TThickPoint(p, 0));
  const TStroke square(points);
  for (bool antialias : {false, true}) {
    const TRaster32P ras = raster.fillShape(square, TDimension(40, 30),
                                            TPoint(100, 200), antialias);
    EXPECT_EQ(ras->pixels(15)[20], TPixel32(0, 0, 0, 255));
    EXPECT_EQ(ras->pixels(15)[2].m, 0);
    EXPECT_EQ(ras->pixels(28)[20].m, 0);
    EXPECT_NEAR(sumOfMatte(ras), 31 * 21, 60);
  }
}

//-----------------------------------------------------------------------------

namespace {

class DrawnByTools : public ToolsTest {
public:
  TRasterP pixels() const {
    if (TToonzImageP ti = image()) return ti->getRaster();
    return TRasterImageP(image())->getRaster();
  }
  static int differing(const TRasterP &a, const TRasterP &b) {
    int n = 0;
    a->lock();
    b->lock();
    for (int y = 0; y < a->getLy(); ++y)
      for (int x = 0; x < a->getLx(); ++x)
        n += *(const TUINT32 *)a->getRawData(x, y) !=
             *(const TUINT32 *)b->getRawData(x, y);
    a->unlock();
    b->unlock();
    return n;
  }
  void stroke() {
    move(TPointD(-30, -20));
    down(TPointD(-30, -20));
    drag(TPointD(-5, 10));
    drag(TPointD(20, 15));
    up(TPointD(35, -10));
  }
  // The stroke changes the drawing, and is undone and made again.
  void checkStroke() {
    const TRasterP before = pixels()->clone();
    stroke();
    const TRasterP after = pixels()->clone();
    EXPECT_GT(differing(before, after), 100);
    TUndoManager::manager()->undo();
    EXPECT_EQ(differing(before, pixels()), 0);
    TUndoManager::manager()->redo();
    EXPECT_EQ(differing(after, pixels()), 0);
    m_tool->onDeactivate();
  }
};

}  // namespace

TEST_F(DrawnByTools, SoftBrushOnPaintedLevel) {
  open("toonz_raster_basic");
  use(T_Brush, TTool::ToonzImage);
  set("Hardness:", L"30");
  checkStroke();
}

TEST_F(DrawnByTools, SoftEraserOnPaintedLevel) {
  open("toonz_raster_basic");
  use(T_Brush, TTool::ToonzImage);
  stroke();
  m_tool->onDeactivate();
  use(T_Eraser, TTool::ToonzImage);
  set("Hardness:", L"30");
  checkStroke();
}

TEST_F(DrawnByTools, SoftEraserOnFullColour) {
  open("raster_png_basic");
  use(T_Eraser, TTool::RasterImage);
  set("Hardness:", L"30");
  checkStroke();
}
