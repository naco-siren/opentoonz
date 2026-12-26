// What is under the pointer (canvas/tcanvashittester.h): the rules of
// OpenGL's selection mode, which the tools' handles were written for.

#include <gtest/gtest.h>

#include "canvas/tcanvashittester.h"
#include "canvas/tcanvasrecorder.h"

#include <functional>
#include <vector>

namespace {

const TCanvasIRect kBounds(0, 0, 200, 200);
const TCanvasPaint kPaint(TCanvasColor(0, 0, 0));

// What is found at (x, y) of what draw draws, 5 pixels square.
int hitAt(double x, double y, const std::function<void(TCanvas &)> &draw,
          const TCanvasAffine &base = TCanvasAffine()) {
  TCanvasHitTester canvas(kBounds, base, TCanvasPoint(x, y), 5);
  draw(canvas);
  return canvas.hit();
}

TCanvasPath line(double x0, double y0, double x1, double y1) {
  return TCanvasPath().moveTo({x0, y0}).lineTo({x1, y1});
}

TCanvasPath rect(double x0, double y0, double x1, double y1) {
  const TCanvasPoint corners[4] = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}};
  return TCanvasPath().addPolygon(corners, 4);
}

void named(TCanvas &canvas, int id, const std::function<void()> &draw) {
  canvas.pushId(id);
  draw();
  canvas.popId();
}

}  // namespace

TEST(CanvasHitTester, FindsNothingWhereNothingHasAName) {
  const auto draw = [](TCanvas &canvas) {
    canvas.fillPath(rect(0, 0, 100, 100), TCanvasFillRule::NonZero, kPaint);
    named(canvas, 7, [&] {
      canvas.fillPath(rect(20, 20, 30, 30), TCanvasFillRule::NonZero, kPaint);
    });
  };
  EXPECT_EQ(hitAt(60, 60, draw), -1);
  EXPECT_EQ(hitAt(25, 25, draw), 7);
  EXPECT_EQ(hitAt(32.4, 25, draw), 7) << "two and a half pixels away";
  EXPECT_EQ(hitAt(32.6, 25, draw), -1);
}

TEST(CanvasHitTester, TheLastDrawnWinsByItsOutermostName) {
  const auto draw = [](TCanvas &canvas) {
    named(canvas, 1, [&] {
      canvas.fillPath(rect(0, 0, 50, 50), TCanvasFillRule::NonZero, kPaint);
    });
    named(canvas, 2, [&] {
      named(canvas, 3, [&] {
        canvas.fillPath(rect(20, 0, 50, 50), TCanvasFillRule::NonZero, kPaint);
      });
    });
    // no name: does not cover what is under it
    canvas.fillPath(rect(0, 0, 50, 50), TCanvasFillRule::NonZero, kPaint);
  };
  EXPECT_EQ(hitAt(10, 10, draw), 1);
  EXPECT_EQ(hitAt(40, 10, draw), 2);
}

TEST(CanvasHitTester, ALineCountsByItsMiddleAndIsWhole) {
  TCanvasPen pen;
  pen.width       = 20;
  pen.dash        = {1, 50};
  const auto draw = [&](TCanvas &canvas) {
    named(canvas, 4,
          [&] { canvas.strokePath(line(10, 10, 110, 60), pen, kPaint); });
  };
  EXPECT_EQ(hitAt(60, 35, draw), 4) << "between the dashes";
  EXPECT_EQ(hitAt(60, 38, draw), 4);
  EXPECT_EQ(hitAt(60, 41, draw), -1) << "within the width only";
  EXPECT_EQ(hitAt(114, 62, draw), -1) << "past the end";
  EXPECT_EQ(hitAt(112, 61, draw), 4);
}

TEST(CanvasHitTester, ACurveIsFollowedAndAContourClosed) {
  const auto curve = [](TCanvas &canvas) {
    named(canvas, 5, [&] {
      canvas.strokePath(
          TCanvasPath().moveTo({0, 0}).quadTo({50, 100}, {100, 0}),
          TCanvasPen(), kPaint);
    });
  };
  EXPECT_EQ(hitAt(50, 50, curve), 5);
  EXPECT_EQ(hitAt(50, 70, curve), -1) << "its control point is no part of it";
  EXPECT_EQ(hitAt(50, 0, curve), -1) << "open";

  const auto loop = [](TCanvas &canvas) {
    named(canvas, 6, [&] {
      canvas.strokePath(rect(10, 10, 90, 90), TCanvasPen(), kPaint);
    });
  };
  EXPECT_EQ(hitAt(10, 50, loop), 6) << "the side that closes it";
  EXPECT_EQ(hitAt(50, 50, loop), -1);
}

TEST(CanvasHitTester, ADotByItsCentreOrByWhatItCovers) {
  TCanvasPen pen;
  pen.cap         = TCanvasPen::Cap::Round;
  pen.width       = 20;
  const auto draw = [&](TCanvas &canvas) {
    named(canvas, 8, [&] {
      canvas.strokePath(TCanvasPath().moveTo({50, 50}), pen, kPaint);
    });
  };
  pen.unit = TCanvasPen::Unit::Device;
  EXPECT_EQ(hitAt(52, 50, draw), 8);
  EXPECT_EQ(hitAt(58, 50, draw), -1);
  pen.unit = TCanvasPen::Unit::Local;
  EXPECT_EQ(hitAt(58, 50, draw), 8);
  EXPECT_EQ(hitAt(50, 50, draw), 8) << "well inside";
  EXPECT_EQ(hitAt(63, 50, draw), -1);
  EXPECT_EQ(hitAt(60, 60, draw), -1) << "it is round";
}

TEST(CanvasHitTester, AFillHasItsHoles) {
  TCanvasPath ring           = rect(0, 0, 100, 100);
  const TCanvasPoint hole[4] = {{20, 20}, {80, 20}, {80, 80}, {20, 80}};
  ring.addPolygon(hole, 4);
  for (TCanvasFillRule rule :
       {TCanvasFillRule::EvenOdd, TCanvasFillRule::NonZero}) {
    const auto draw = [&](TCanvas &canvas) {
      named(canvas, 9, [&] { canvas.fillPath(ring, rule, kPaint); });
    };
    EXPECT_EQ(hitAt(10, 50, draw), 9);
    EXPECT_EQ(hitAt(50, 50, draw), rule == TCanvasFillRule::EvenOdd ? -1 : 9);
    EXPECT_EQ(hitAt(110, 50, draw), -1);
    EXPECT_EQ(hitAt(-10, 50, draw), -1);
  }
}

TEST(CanvasHitTester, MeshesAndImagesByWhatTheyCover) {
  TCanvasMesh mesh;
  mesh.positions = {{0, 0}, {40, 0}, {40, 40}, {0, 40}};
  using Mode     = TCanvasMesh::Mode;
  for (Mode mode : {Mode::Quads, Mode::Polygon, Mode::TriangleFan}) {
    mesh.mode       = mode;
    const auto draw = [&](TCanvas &canvas) {
      named(canvas, 10, [&] { canvas.drawMesh(mesh, kPaint); });
    };
    EXPECT_EQ(hitAt(10, 30, draw), 10);
    EXPECT_EQ(hitAt(30, 10, draw), 10);
    EXPECT_EQ(hitAt(50, 10, draw), -1);
  }
  // half of it only
  mesh.positions.pop_back();
  mesh.mode       = Mode::Triangles;
  const auto half = [&](TCanvas &canvas) {
    named(canvas, 10, [&] { canvas.drawMesh(mesh, kPaint); });
  };
  EXPECT_EQ(hitAt(30, 10, half), 10);
  EXPECT_EQ(hitAt(10, 30, half), -1);

  const std::vector<unsigned char> pixels(8 * 4 * 4);
  TCanvasImage image;
  image.pixels       = pixels.data();
  image.width        = 8;
  image.height       = 4;
  image.rowBytes     = 32;
  const auto picture = [&](TCanvas &canvas) {
    named(canvas, 11, [&] {
      canvas.drawImage(image, TCanvasAffine::translation(20, 20),
                       TCanvasImageOptions());
    });
  };
  EXPECT_EQ(hitAt(24, 22, picture), 11);
  EXPECT_EQ(hitAt(24, 28, picture), -1);
}

TEST(CanvasHitTester, LooksWhereTheTransformsPutThings) {
  const auto draw = [](TCanvas &canvas) {
    canvas.save();
    canvas.concat(TCanvasAffine::scale(10, 10));
    named(canvas, 12, [&] {
      canvas.fillPath(rect(1, 1, 2, 2), TCanvasFillRule::NonZero, kPaint);
    });
    canvas.restore();
    named(canvas, 13, [&] {
      canvas.fillPath(rect(1, 1, 2, 2), TCanvasFillRule::NonZero, kPaint);
    });
  };
  const TCanvasAffine base = TCanvasAffine::translation(100, 100);
  EXPECT_EQ(hitAt(115, 115, draw, base), 12);
  EXPECT_EQ(hitAt(101, 101, draw, base), 13);
  EXPECT_EQ(hitAt(15, 15, draw, base), -1);
}

// Selection mode knows no clips, and what is found must not depend on which
// part of the viewer is being refreshed.
TEST(CanvasHitTester, ClipsDoNotCount) {
  EXPECT_EQ(
      hitAt(50, 50,
            [](TCanvas &canvas) {
              canvas.clipPath(rect(0, 0, 10, 10), TCanvasFillRule::NonZero,
                              TCanvasClipOp::Intersect, true);
              named(canvas, 14, [&] {
                canvas.strokePath(line(0, 50, 100, 50), TCanvasPen(), kPaint);
              });
            }),
      14);
}

TEST(CanvasHitTester, FindsTheSameInARecording) {
  TCanvasRecorder recorder(kBounds);
  named(recorder, 15, [&] {
    recorder.fillPath(rect(20, 20, 30, 30), TCanvasFillRule::NonZero, kPaint);
  });
  EXPECT_EQ(
      hitAt(25, 25,
            [&](TCanvas &canvas) { recorder.displayList().replay(canvas); }),
      15);
}
