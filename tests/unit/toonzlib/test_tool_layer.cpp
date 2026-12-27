// What a tool draws, in tiles over the scene's (ViewerPicture::ToolLayer): the
// pixels are those of drawing each from scratch, and only what changes is
// drawn.

#include <gtest/gtest.h>

#include "canvas/tcanvas.h"
#include "toonz/viewer/toollayer.h"
#include "toonz/viewer/toolpainter.h"
#include "tvectorrasterizer.h"

#include <map>
#include <random>

using ViewerPicture::ToolLayer;

namespace {

const int kTile = ViewerPicture::Tiles::c_size;
const TDimension kView(1300, 900);

class Store final : public ViewerPicture::TileStore {
public:
  std::map<int, TRaster32P> tiles;
  int made = 0, changed = 0;
  void make(int id, const TRaster32P &pixels) override {
    EXPECT_LT(id, 0);
    EXPECT_EQ(tiles.count(id), 0u);
    ++made;
    tiles[id] = pixels->clone();
  }
  void change(int id, const TRect &r, const TRaster32P &pixels) override {
    ++changed;
    TRaster32P(tiles.at(id)->extract(r.x0, r.y0, r.x1, r.y1))
        ->copy(pixels->extract(r.x0, r.y0, r.x1, r.y1));
  }
  void drop(int id) override { EXPECT_EQ(tiles.erase(id), 1u); }
};

struct Shape {
  int kind;
  TPointD at;
  double size;
  bool isContrast;
  TPixel32 color;
};

// Tools draw on whole and half pixels, smooth or not
void drawShapes(TCanvas &canvas, const std::vector<Shape> &shapes) {
  TToolPainter painter(canvas);
  painter.save();
  painter.concat(TRotation(12) * TScale(1.7));
  for (const Shape &s : shapes) {
    painter.setContrast(s.isContrast);
    painter.setColor(s.color);
    painter.setSmooth(s.kind % 2 == 0);
    if (s.kind < 2)
      painter.drawCircle(s.at, s.size);
    else
      painter.drawSegment(s.at, s.at + TPointD(3 * s.size, s.size));
  }
  painter.restore();
}

}  // namespace

TEST(ToolLayerTest, HasWhatIsDrawnAndNoMore) {
  if (!TVectorRasterizer::isAvailable()) GTEST_SKIP();
  std::mt19937 random(3);
  const auto upTo = [&](int n) { return int(random() % n); };
  Store store;
  ToolLayer layer(store);
  std::vector<Shape> shapes;
  for (int step = 0; step < 60; ++step) {
    if (step % 20 == 19)
      shapes.clear();
    else if (upTo(3) || shapes.empty())
      shapes.push_back({upTo(4), TPointD(upTo(700) - 350, upTo(500) - 250),
                        5. + upTo(60), upTo(2) == 0,
                        TPixel32(upTo(256), upTo(256), upTo(256))});
    else
      shapes[upTo((int)shapes.size())].at += TPointD(upTo(9), upTo(9));
    layer.draw(kView, [&](TCanvas &canvas) { drawShapes(canvas, shapes); });
    ASSERT_EQ(2 * layer.places().size(), store.tiles.size());

    // on any colour at all it is what drawing on that colour gives
    const TPixel32 below(upTo(256), upTo(256), upTo(256));
    for (int y = 0; y < kView.ly; y += kTile)
      for (int x = 0; x < kView.lx; x += kTile) {
        const auto drawnOn = [&](const TPixel32 &colour) {
          TRaster32P ras(kTile, kTile);
          ras->fill(colour);
          TVectorRasterizer::drawOnCanvas(ras, [&](TCanvas &canvas) {
            canvas.save();
            canvas.concat(TCanvasAffine::translation(0.5 * kView.lx - x,
                                                     0.5 * kView.ly - y));
            drawShapes(canvas, shapes);
            canvas.restore();
          });
          return ras;
        };
        TRaster32P black(kTile, kTile), white(kTile, kTile);
        black->fill(TPixel32::Black), white->fill(TPixel32::White);
        for (const ToolLayer::Place &place : layer.places())
          if (place.corner == TPoint(x, y))
            black = store.tiles.at(place.black),
            white = store.tiles.at(place.white);
        const TRaster32P onBlack = drawnOn(TPixel32::Black),
                         onWhite = drawnOn(TPixel32::White),
                         on      = drawnOn(below);
        int differing            = 0;
        double farthest          = 0;
        for (int i = 0; i < std::min(kTile, kView.ly - y); ++i)
          for (int j = 0; j < std::min(kTile, kView.lx - x); ++j) {
            const TPixel32 &b = black->pixels(i)[j], &w = white->pixels(i)[j],
                           &p = on->pixels(i)[j];
            differing += b != onBlack->pixels(i)[j];
            differing += w != onWhite->pixels(i)[j];
            const auto look = [&](int black, int white, int below, int is) {
              farthest = std::max(
                  farthest,
                  std::abs((black * (255 - below) + white * below) / 255. -
                           is));
            };
            look(b.r, w.r, below.r, p.r);
            look(b.g, w.g, below.g, p.g);
            look(b.b, w.b, below.b, p.b);
          }
        ASSERT_EQ(differing, 0) << "step " << step << " at " << x << ", " << y;
        // each shape that lies over another rounds once more
        ASSERT_LE(farthest, 3) << "step " << step << " at " << x << ", " << y;
      }
    if (shapes.empty()) EXPECT_TRUE(store.tiles.empty());
  }
}

TEST(ToolLayerTest, AHandleThatMovesIsAllThatIsDrawn) {
  if (!TVectorRasterizer::isAvailable()) GTEST_SKIP();
  Store store;
  ToolLayer layer(store);
  std::vector<Shape> shapes = {
      {0, TPointD(-200, -100), 20, false, TPixel32::Red},
      {0, TPointD(200, 100), 20, false, TPixel32::Red},
      {2, TPointD(200, 100), 20, true, TPixel32::White}};
  const auto draw = [&] {
    layer.draw(kView, [&](TCanvas &canvas) { drawShapes(canvas, shapes); });
  };
  draw();
  const int made = store.made;
  draw();
  EXPECT_EQ(store.changed, 0);
  shapes[0].at.x += 1;
  draw();
  EXPECT_EQ(store.made, made);
  EXPECT_EQ(store.changed, 2);  // on black and on white
  layer.clear();
  EXPECT_TRUE(store.tiles.empty());
  EXPECT_EQ(layer.bytes(), 0u);
}
