// The Qt program draws the soft brush and the shapes drawn by hand with
// QPainter (tnztoolsqt/toolrasterqt.cpp), as it always has; a program without
// Qt with the core's own code (tools/toolraster.h). How far apart they are,
// so that it is known when either changes.

#include <gtest/gtest.h>

#include "tools/toolraster.h"
#include "tools/toolutils.h"
#include "tstroke.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <typeinfo>

namespace {

const TToolRaster own;

struct Difference {
  int largest = 0;
  double mean = 0;  // over the pixels either has drawn on
};

void add(Difference &d, int &count, int a, int b) {
  if (!a && !b) return;
  d.largest = std::max(d.largest, std::abs(a - b));
  d.mean += std::abs(a - b);
  ++count;
}

Difference compare(const TRaster32P &a, const TRaster32P &b) {
  Difference d;
  int count = 0;
  for (int y = 0; y < a->getLy(); ++y)
    for (int x = 0; x < a->getLx(); ++x) {
      const TPixel32 p = a->pixels(y)[x], q = b->pixels(y)[x];
      add(d, count, p.r, q.r), add(d, count, p.g, q.g);
      add(d, count, p.b, q.b), add(d, count, p.m, q.m);
    }
  if (count) d.mean /= count;
  return d;
}

void expectNear(const char *what, const Difference &d, int largest,
                double mean) {
  std::printf("%s: at most %d of 255, %.3f on average\n", what, d.largest,
              d.mean);
  EXPECT_LE(d.largest, largest) << what;
  EXPECT_LE(d.mean, mean) << what;
}

TRaster32P empty() {
  TRaster32P ras(200, 160);
  ras->clear();
  return ras;
}

double areaOf(const TRaster32P &tips) {
  double sum = 0;
  for (int y = 0; y < tips->getLy(); ++y)
    for (int x = 0; x < tips->getLx(); ++x) sum += tips->pixels(y)[x].m / 255.0;
  return sum;
}

// The same tips with both.
void drawStroke(const TRaster32P &a, const TRaster32P &b, double hardness) {
  const BrushPad pad = ToolUtils::getBrushPad(30, hardness);
  for (int i = 0; i < 40; ++i) {
    const TThickPoint p(30 + 3.37 * i, 80 + 40 * std::sin(i * 0.1),
                        12 + 0.45 * i);
    TToolRaster::instance()->addTip(a, pad, p, 1);
    own.addTip(b, pad, p, 1);
  }
}

}  // namespace

TEST(ToolRasterQt, TheQtProgramDrawsWithQPainter) {
  EXPECT_NE(typeid(*TToolRaster::instance()), typeid(TToolRaster));
}

TEST(ToolRasterQt, Tips) {
  for (double hardness : {0.0, 0.5, 0.97}) {
    const TRaster32P a = empty(), b = empty();
    const BrushPad pad = ToolUtils::getBrushPad(30, hardness);
    const TThickPoint p(90.3, 71.8, 27.4);
    TToolRaster::instance()->addTip(a, pad, p, 1);
    own.addTip(b, pad, p, 1);
    expectNear("one tip", compare(a, b), hardness < 0.9 ? 2 : 24, 1.5);
    if (hardness > 0.9) {
      // the edge of a hard tip: Qt's circle is made of longer sides
      const double area = M_PI * p.thick * p.thick / 4;
      std::printf("its area: %.2f, QPainter's %.2f, the core's %.2f\n", area,
                  areaOf(a), areaOf(b));
      EXPECT_LE(std::abs(areaOf(b) - area), std::abs(areaOf(a) - area) + 0.1);
    }
  }
}

TEST(ToolRasterQt, Strokes) {
  for (double hardness : {0.0, 0.5, 0.97}) {
    const TRaster32P a = empty(), b = empty();
    drawStroke(a, b, hardness);
    expectNear("a stroke", compare(a, b), hardness < 0.9 ? 4 : 40, 1.5);
  }
}

TEST(ToolRasterQt, OpacityThatChanges) {
  const TRaster32P a = empty(), b = empty();
  for (int i = 0; i < 40; ++i) {
    const TThickPoint p(30 + 3.37 * i, 80, 24);
    TToolRaster::instance()->stampDisk(a, p, 0.2 + 0.01 * i);
    own.stampDisk(b, p, 0.2 + 0.01 * i);
  }
  expectNear("disks", compare(a, b), 12, 1.0);
}

TEST(ToolRasterQt, PaintAndErase) {
  // the same tips: only what is done with them differs
  const TRaster32P tips = empty(), unused = empty();
  drawStroke(tips, unused, 0.4);
  std::mt19937 random(7);
  TRaster32P backup(tips->getSize());
  TRasterGR8P grayBackup(tips->getSize());
  for (int y = 0; y < backup->getLy(); ++y)
    for (int x = 0; x < backup->getLx(); ++x) {
      const int m          = random() % 256;
      backup->pixels(y)[x] = TPixel32(random() % (m + 1), random() % (m + 1),
                                      random() % (m + 1), m);
      grayBackup->pixels(y)[x] = TPixelGR8(random() % 256);
    }
  const TRect rect(10, 10, 185, 150);
  for (double opacity : {1.0, 0.35}) {
    const TRaster32P a = backup->clone(), b = backup->clone();
    const TPixel32 color(200, 90, 20);
    TToolRaster::instance()->paint(a, backup, tips, color, rect, opacity);
    own.paint(b, backup, tips, color, rect, opacity);
    expectNear("painted", compare(a, b), 2, 0.5);
    TToolRaster::instance()->erase(a, backup, tips, rect, opacity);
    own.erase(b, backup, tips, rect, opacity);
    expectNear("erased", compare(a, b), 2, 0.5);

    const TRasterGR8P ga = grayBackup->clone(), gb = grayBackup->clone();
    for (bool erase : {false, true}) {
      if (erase) {
        TToolRaster::instance()->erase(ga, grayBackup, tips, rect, opacity);
        own.erase(gb, grayBackup, tips, rect, opacity);
      } else {
        TToolRaster::instance()->paint(ga, grayBackup, tips, color, rect,
                                       opacity);
        own.paint(gb, grayBackup, tips, color, rect, opacity);
      }
      Difference d;
      int count = 0;
      for (int y = 0; y < ga->getLy(); ++y)
        for (int x = 0; x < ga->getLx(); ++x)
          add(d, count, ga->pixels(y)[x].value, gb->pixels(y)[x].value);
      d.mean /= count;
      expectNear(erase ? "erased, gray" : "painted, gray", d, 3, 0.6);
    }
  }
}

TEST(ToolRasterQt, Shapes) {
  // a loop that crosses itself
  std::vector<TThickPoint> points;
  for (int i = 0; i <= 24; ++i) {
    const double t = M_2PI * i / 24;
    points.push_back(TThickPoint(500 + 80 * std::sin(t),
                                 300 + 60 * std::sin(2 * t + 0.4), 0));
  }
  const TStroke loop(points);
  for (bool antialias : {false, true}) {
    const TDimension size(200, 160);
    const TPoint origin(400, 220);
    const TRaster32P a = TToolRaster::instance()->fillShape(loop, size, origin,
                                                            antialias),
                     b = own.fillShape(loop, size, origin, antialias);
    int other = 0, inside = 0;
    for (int y = 0; y < a->getLy(); ++y)
      for (int x = 0; x < a->getLx(); ++x) {
        inside += a->pixels(y)[x].m > 127;
        other += std::abs(a->pixels(y)[x].m - b->pixels(y)[x].m) > 64;
      }
    std::printf("a shape%s: %d of %d pixels differ by more than a quarter\n",
                antialias ? ", smooth" : "", other, inside);
    EXPECT_GT(inside, 3000);
    EXPECT_LT(other, inside / 50);
  }
}
