// Drawing a part of a picture again (canvas/tcanvaspart.h): with shapes of
// every kind at random, TCanvasPart gives the pixels of the rectangle that
// drawing everything gives, bit for bit, and TCanvasTrace never misses where
// two drawings differ. TCanvasSplitter (canvas/tcanvassplitter.h) gives those
// of the whole, whoever draws its pieces and in any order they allow.

#include "../tnzcanvas/canvas_pixel_test_util.h"

#include "canvas/tcanvaspart.h"
#include "canvas/tcanvassplitter.h"
#include "canvas/tskiacanvas.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <mutex>
#include <random>
#include <thread>
#include <vector>

namespace {

const int kWidth = 160, kHeight = 120;

class Shapes {
  std::mt19937 m_random;
  FourColours m_colours;

public:
  explicit Shapes(int seed) : m_random(seed) {}

  double real(double from, double to) {
    return std::uniform_real_distribution<double>(from, to)(m_random);
  }
  int whole(int below) { return int(m_random() % below); }
  TCanvasPoint point() { return {real(-60, 60), real(-45, 45)}; }

  TCanvasPaint paint() {
    TCanvasPaint p = paintOf(real(0, 1), real(0, 1), real(0, 1),
                             whole(2) ? 1.f : (float)real(0.1, 1));
    p.antialias    = whole(4) != 0;
    if (whole(3) == 0) p.growDevice = real(0.1, 3);
    if (whole(6) == 0) p.blend = TCanvasBlend::Contrast;
    switch (whole(5)) {
    case 0:
      p.shader.kind         = TCanvasShader::Kind::Image;
      p.shader.image        = m_colours.image();
      p.shader.imageToLocal = TCanvasAffine::scale(real(1, 9), real(1, 9));
      p.shader.tile = whole(2) ? TCanvasTile::Repeat : TCanvasTile::Clamp;
      break;
    case 1:
      p.shader.kind = whole(2) ? TCanvasShader::Kind::LinearGradient
                               : TCanvasShader::Kind::RadialGradient;
      p.shader.p0 = point(), p.shader.p1 = point();
      p.shader.radius = real(5, 60);
      p.shader.stops  = {{0, {1, 0, 0, 1}}, {1, {0, 0, 1, 0.5f}}};
      break;
    }
    return p;
  }

  TCanvasPath path() {
    TCanvasPath path;
    const TCanvasPoint at = point();
    const double size     = whole(4) ? 12 : 70;
    const auto near       = [&] {
      return TCanvasPoint(at.x + real(-size, size), at.y + real(-size, size));
    };
    for (int contour = whole(2); contour >= 0; --contour) {
      path.moveTo(near());
      for (int i = 2 + whole(4); i > 0; --i)
        if (whole(2))
          path.lineTo(near());
        else
          path.quadTo(near(), near());
      if (whole(3)) path.close();
    }
    return path;
  }

  TCanvasFillRule rule() {
    return whole(2) ? TCanvasFillRule::EvenOdd : TCanvasFillRule::NonZero;
  }

  TCanvasMesh mesh() {
    TCanvasMesh mesh;
    mesh.mode       = whole(2) ? TCanvasMesh::Mode::TriangleStrip
                               : TCanvasMesh::Mode::TriangleFan;
    TCanvasPoint at = point();
    for (int i = 3 + whole(6); i > 0; --i) {
      mesh.positions.push_back(at);
      at.x += real(-14, 14), at.y += real(-14, 14);
    }
    if (whole(2))
      for (std::size_t i = 0; i < mesh.positions.size(); ++i)
        mesh.colors.push_back({(float)real(0, 1), (float)real(0, 1),
                               (float)real(0, 1), (float)real(0, 1)});
    mesh.smoothEdges = whole(3) != 0;
    return mesh;
  }

  void draw(TCanvas &canvas, int count) {
    canvas.concat(TCanvasAffine::translation(kWidth / 2, kHeight / 2));
    for (; count > 0; --count) {
      canvas.save();
      if (whole(2))
        canvas.concat(TCanvasAffine::translation(real(-20, 20), real(-9, 9)) *
                      TCanvasAffine::rotation(real(0, 360)) *
                      TCanvasAffine::scale(real(0.5, 2), real(0.5, 2)));
      const int kind = whole(9);
      if (kind == 0)
        canvas.clipPath(
            path(), rule(),
            whole(2) ? TCanvasClipOp::Intersect : TCanvasClipOp::Difference,
            whole(2) != 0);
      if (kind == 1) canvas.clipMesh(mesh(), TCanvasClipOp::Intersect);
      if (kind == 2) canvas.fillPathAndClip(path(), rule(), paint());
      switch (whole(4)) {
      case 0:
        canvas.fillPath(path(), rule(), paint());
        break;
      case 1: {
        TCanvasPen pen;
        pen.width = real(0.5, 9);
        pen.unit =
            whole(2) ? TCanvasPen::Unit::Local : TCanvasPen::Unit::Device;
        pen.cap  = whole(2) ? TCanvasPen::Cap::Round : TCanvasPen::Cap::Butt;
        pen.join = whole(2) ? TCanvasPen::Join::Round : TCanvasPen::Join::Miter;
        if (whole(3) == 0) pen.dash = {real(1, 6), real(1, 6)};
        TCanvasPaint p = paint();
        p.growDevice   = 0;
        canvas.strokePath(path(), pen, p);
        break;
      }
      case 2: {
        TCanvasPaint p = paint();
        p.blend        = TCanvasBlend::SrcOver;
        canvas.drawMesh(mesh(), p);
        break;
      }
      default: {
        TCanvasImageOptions options;
        options.opacity = real(0.2, 1);
        options.filter =
            whole(2) ? TCanvasFilter::Nearest : TCanvasFilter::Linear;
        canvas.drawImage(
            m_colours.image(),
            TCanvasAffine::translation(real(-60, 50), real(-40, 30)) *
                TCanvasAffine::rotation(real(0, 90)) *
                TCanvasAffine::scale(real(1, 15), real(1, 15)),
            options);
        break;
      }
      }
      canvas.restore();
    }
  }
};

Target picture(const std::function<void(TCanvas &)> &draw) {
  Target target(kWidth, kHeight);
  target.fill(200, 210, 220, 255);
  TSkiaCanvas canvas(target.pixels(), kWidth, kHeight, target.rowBytes());
  draw(canvas);
  return target;
}

int differing(const Target &a, const Target &b, const TCanvasIRect &in) {
  int n = 0;
  for (int y = in.y0; y < in.y1; ++y)
    for (int x = in.x0; x < in.x1; ++x)
      n += std::memcmp(a.at(x, y), b.at(x, y), 4) != 0;
  return n;
}

}  // namespace

TEST(CanvasPart, ARectangleIsThatOfTheWhole) {
  int leftOut = 0;
  for (int seed = 0; seed < 400; ++seed) {
    const Target whole =
        picture([&](TCanvas &canvas) { Shapes(seed).draw(canvas, 25); });
    std::mt19937 random(seed);
    for (int i = 0; i < 4; ++i) {
      const int x = random() % (kWidth - 4), y = random() % (kHeight - 4);
      const TCanvasIRect only(x, y,
                              std::min<int>(x + 1 + random() % 60, kWidth),
                              std::min<int>(y + 1 + random() % 40, kHeight));
      TCanvasIRect touched;
      const Target part = picture([&](TCanvas &canvas) {
        TCanvasPart canvasPart(canvas, only);
        Shapes(seed).draw(canvasPart, 25);
        touched = canvasPart.touched();
      });
      ASSERT_EQ(differing(part, whole, only), 0)
          << "drawing " << seed << ", " << only.x0 << " " << only.y0 << " "
          << only.x1 << " " << only.y1;
      // nothing around what it says it has touched
      const Target empty = picture([](TCanvas &) {});
      const int all =
          differing(part, empty, TCanvasIRect(0, 0, kWidth, kHeight));
      ASSERT_EQ(differing(part, empty, touched), all) << "drawing " << seed;
      leftOut +=
          all < differing(whole, empty, TCanvasIRect(0, 0, kWidth, kHeight));
    }
  }
  EXPECT_GT(leftOut, 1200);  // of 1600: it does leave things out
}

// The pieces by several threads, on the same pixels, any that need not wait.
Target drawnByThreads(const std::vector<TCanvasSplitter::Piece> &pieces,
                      int count, unsigned seed) {
  Target target(kWidth, kHeight);
  target.fill(200, 210, 220, 255);
  std::mutex mutex;
  std::mt19937 random(seed);
  std::vector<int> waitsFor, ready;
  for (std::size_t i = 0; i < pieces.size(); ++i) {
    waitsFor.push_back(pieces[i].waitsFor());
    if (!waitsFor[i]) ready.push_back((int)i);
  }
  std::size_t left = pieces.size();
  const auto work  = [&] {
    TSkiaCanvas canvas(target.pixels(), kWidth, kHeight, target.rowBytes());
    for (;;) {
      int i = -1;
      {
        std::lock_guard<std::mutex> lock(mutex);
        if (!left) return;
        if (!ready.empty()) {
          std::swap(ready[random() % ready.size()], ready.back());
          i = ready.back();
          ready.pop_back();
        }
      }
      if (i < 0) {
        std::this_thread::yield();
        continue;
      }
      pieces[i].draw(canvas);
      std::lock_guard<std::mutex> lock(mutex);
      for (int next : pieces[i].next())
        if (--waitsFor[next] == 0) ready.push_back(next);
      --left;
    }
  };
  std::vector<std::thread> threads;
  for (int i = 0; i < count; ++i) threads.emplace_back(work);
  for (std::thread &thread : threads) thread.join();
  return target;
}

TEST(CanvasSplitter, ThePiecesInAnyOrderTheyMayBeDrawnIn) {
  const TCanvasIRect all(0, 0, kWidth, kHeight);
  std::size_t pieces = 0, waiting = 0;
  for (int seed = 0; seed < 400; ++seed) {
    const Target whole =
        picture([&](TCanvas &canvas) { Shapes(seed).draw(canvas, 25); });
    TCanvasSplitter splitter(all);
    Shapes(seed).draw(splitter, 25);  // its images are gone after this
    const auto drawing = splitter.takePieces();
    pieces += drawing.size();
    for (const auto &piece : drawing) waiting += piece.waitsFor() > 0;
    for (int threads : {1, 3})
      ASSERT_EQ(differing(drawnByThreads(drawing, threads, seed), whole, all),
                0)
          << "drawing " << seed << ", threads: " << threads;
  }
  EXPECT_LT(waiting, pieces * 9 / 10);  // some can be drawn at any time
}

TEST(CanvasSplitter, WhatTouchesWaits) {
  TCanvasSplitter splitter(TCanvasIRect(0, 0, 400, 400));
  const auto square = [&](double x, double y) {
    splitter.fillPath(rectPath(x, y, x + 50, y + 50), TCanvasFillRule::NonZero,
                      paintOf(1, 0, 0));
  };
  square(0, 0), square(200, 0), square(0, 200);  // 0 to 2: apart
  square(40, 40);                                // 3: on the first
  square(200, 200);                              // 4: apart from all
  square(500, 500);                              // out of sight
  square(20, 20);                                // 5: on 0 and 3
  const auto pieces = splitter.takePieces();
  ASSERT_EQ(pieces.size(), 6u);
  const int waitsFor[] = {0, 0, 0, 1, 0, 2};
  for (int i = 0; i < 6; ++i) EXPECT_EQ(pieces[i].waitsFor(), waitsFor[i]) << i;
  EXPECT_EQ(pieces[0].next(), (std::vector<int>{3, 5}));
  EXPECT_EQ(pieces[3].next(), std::vector<int>{5});
}

// What need not be drawn in a rectangle: a line that does not go through it,
// and what is below a polygon that fills it.
TEST(CanvasSplitter, WhatCanBeLeftOutOfARectangle) {
  int apart = 0, inside = 0, covering = 0;
  for (int seed = 0; seed < 1500; ++seed) {
    Shapes random(seed);
    TCanvasSplitter splitter(TCanvasIRect(0, 0, kWidth, kHeight));
    splitter.concat(TCanvasAffine::translation(kWidth / 2, kHeight / 2));
    splitter.concat(
        TCanvasAffine::rotation(random.real(0, 360)) *
        TCanvasAffine::scale(random.real(0.5, 2), random.real(0.5, 2)));
    TCanvasPaint paint = paintOf(1, 0, 0, random.whole(4) ? 1.f : 0.9f);
    paint.antialias    = random.whole(2) != 0;
    if (random.whole(2)) {
      TCanvasPath path;
      for (int contour = random.whole(2); contour >= 0; --contour) {
        path.moveTo(random.point());
        for (int i = random.whole(4); i > 0; --i) path.lineTo(random.point());
        if (random.whole(2)) path.close();
      }
      TCanvasPen pen;
      pen.width = random.real(0.5, 9);
      pen.unit =
          random.whole(2) ? TCanvasPen::Unit::Local : TCanvasPen::Unit::Device;
      pen.cap =
          random.whole(2) ? TCanvasPen::Cap::Round : TCanvasPen::Cap::Butt;
      pen.join =
          random.whole(2) ? TCanvasPen::Join::Round : TCanvasPen::Join::Miter;
      if (random.whole(2)) pen.dash = {random.real(1, 6), random.real(1, 6)};
      splitter.strokePath(path, pen, paint);
    } else {
      TCanvasMesh mesh;
      mesh.mode       = TCanvasMesh::Mode::Polygon;
      const int count = 3 + random.whole(9);
      const double x = random.real(20, 90), y = random.real(20, 90);
      const bool isClockwise = random.whole(2) != 0;
      for (int i = 0; i < count; ++i) {
        const double angle = 6.283185307 * (isClockwise ? -i : i) / count;
        mesh.positions.push_back({x * std::cos(angle), y * std::sin(angle)});
      }
      mesh.smoothEdges = random.whole(2) != 0;
      splitter.drawMesh(mesh, paint);
    }
    const auto pieces = splitter.takePieces();
    if (pieces.empty()) continue;
    ASSERT_EQ(pieces.size(), 1u);
    const auto on = [&](unsigned char grey) {
      Target target(kWidth, kHeight);
      target.fill(grey, grey, grey, 255);
      TSkiaCanvas canvas(target.pixels(), kWidth, kHeight, target.rowBytes());
      pieces[0].draw(canvas);
      return target;
    };
    const Target onDark = on(40), onLight = on(230);
    Target light(kWidth, kHeight);
    light.fill(230, 230, 230, 255);
    for (int y = 0; y < kHeight; y += 20)
      for (int x = 0; x < kWidth; x += 20) {
        const TCanvasIRect rect(x, y, x + 20, y + 20);
        if (!pieces[0].touches(rect)) {
          ASSERT_EQ(differing(onLight, light, rect), 0)
              << "drawing " << seed << ", " << x << " " << y;
          ++apart;
          inside += !intersectRects(pieces[0].where(), rect).isEmpty();
        }
        if (pieces[0].covers(rect)) {
          ASSERT_EQ(differing(onLight, onDark, rect), 0)
              << "drawing " << seed << ", " << x << " " << y;
          ++covering;
        }
      }
  }
  EXPECT_GT(apart, 10000);
  EXPECT_GT(inside, 2000);  // where() would have had them drawn
  EXPECT_GT(covering, 5000);
}

TEST(CanvasTrace, FindsEveryDifference) {
  const TCanvasIRect all(0, 0, kWidth, kHeight);
  const auto calls = [&](const std::function<void(TCanvas &)> &draw) {
    TCanvasTrace trace(all);
    draw(trace);
    return trace.takeCalls();
  };
  int smaller = 0;
  for (int seed = 0; seed < 400; ++seed) {
    // the same with one more, one less or one other in the middle
    const auto drawing = [&](int middle) {
      return [=](TCanvas &canvas) {
        canvas.save();
        Shapes(seed).draw(canvas, 6);
        canvas.restore();
        canvas.save();
        if (middle) Shapes(10000 * middle + seed).draw(canvas, 1);
        canvas.restore();
        Shapes(5000 + seed).draw(canvas, 6);
      };
    };
    for (int before = 0; before < 3; ++before)
      for (int after = 0; after < 3; ++after) {
        const TCanvasIRect where = TCanvasTrace::difference(
            calls(drawing(before)), calls(drawing(after)));
        if (before == after) {
          ASSERT_TRUE(where.isEmpty()) << seed;
          continue;
        }
        const Target a = picture(drawing(before)), b = picture(drawing(after));
        ASSERT_EQ(differing(a, b, all), differing(a, b, where))
            << "drawing " << seed << ", from " << before << " to " << after;
        smaller += where.width() * where.height() < kWidth * kHeight / 2;
      }
  }
  EXPECT_GT(smaller, 1000);  // of 2400
}

// What a call says is in its number, whatever part of it.
TEST(CanvasTrace, EveryPartOfACallCounts) {
  FourColours colours;
  TCanvasPaint paint = paintOf(0.5f, 0.5f, 0.5f);
  TCanvasPen pen;
  TCanvasPath path = rectPath(10, 10, 50, 50);
  const auto trace = [&](const std::function<void(TCanvas &)> &draw) {
    TCanvasTrace canvas(TCanvasIRect(0, 0, 99, 99));
    draw(canvas);
    return canvas.takeCalls();
  };
  const auto stroke = [&](TCanvas &c) { c.strokePath(path, pen, paint); };
  std::vector<TCanvasTrace::Calls> all;
  const auto now = [&] { all.push_back(trace(stroke)); };
  now();
  paint.color.a      = 0.75f, now();
  paint.antialias    = false, now();
  paint.blend        = TCanvasBlend::Contrast, now();
  pen.width          = 2, now();
  pen.unit           = TCanvasPen::Unit::Local, now();
  pen.cap            = TCanvasPen::Cap::Round, now();
  pen.join           = TCanvasPen::Join::Round, now();
  pen.dash           = {3, 2}, now();
  pen.dash           = {3, 1}, now();
  paint.shader.kind  = TCanvasShader::Kind::Image;
  paint.shader.image = colours.image(), now();
  colours.bytes[5] ^= 1, now();  // the pixels, in the same place
  paint.shader.filter = TCanvasFilter::Nearest, now();
  path                = rectPath(10, 10, 50, 50.001), now();
  all.push_back(trace([&](TCanvas &c) {
    c.concat(TCanvasAffine::translation(0.001, 0));
    stroke(c);
  }));
  all.push_back(trace([&](TCanvas &c) {
    c.clipPath(rectPath(0, 0, 40, 40), TCanvasFillRule::NonZero,
               TCanvasClipOp::Intersect, false);
    stroke(c);
  }));
  for (std::size_t i = 0; i < all.size(); ++i) {
    ASSERT_EQ(all[i].size(), 1u) << i;
    for (std::size_t j = 0; j < i; ++j)
      EXPECT_NE(all[i][0].what, all[j][0].what) << i << ", " << j;
  }
}
