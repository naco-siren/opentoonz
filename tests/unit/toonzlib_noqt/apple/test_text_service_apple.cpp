// The text service of the native shells (tnzapple/ttextservice_apple.h):
// where it puts text, not which pixels its fonts have, as those change with
// the system. And the viewer's text by it (ViewerOverlay::textBy()).

#include "ttextservice_apple.h"

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "tconvert.h"
#include "tfilepath.h"
#include "traster.h"
#include "ttextservice.h"
#include "tvectorrasterizer.h"

#include "toonz/viewer/vieweroverlay.h"

using namespace TTextService;

namespace {

Service &apple() { return *textServiceOfApple(); }

Font pixels(int size) {
  Font font;
  font.pixelSize = size;
  return font;
}

TRaster32P empty(int lx, int ly) {
  TRaster32P ras(lx, ly);
  ras->fill(TPixel32(0, 0, 0, 0));
  return ras;
}

// The rectangle of what is not transparent, by rows in memory.
TRect inked(const TRaster32P &ras) {
  TRect box(ras->getLx(), ras->getLy(), -1, -1);
  for (int y = 0; y < ras->getLy(); ++y)
    for (int x = 0; x < ras->getLx(); ++x)
      if (ras->pixels(y)[x].m > 60) {
        box.x0 = std::min(box.x0, x), box.x1 = std::max(box.x1, x);
        box.y0 = std::min(box.y0, y), box.y1 = std::max(box.y1, y);
      }
  return box;
}

// How much ink there is in the rows from y0 to y1.
int ink(const TRaster32P &ras, int y0, int y1) {
  int sum = 0;
  for (int y = y0; y <= y1; ++y)
    for (int x = 0; x < ras->getLx(); ++x) sum += ras->pixels(y)[x].m;
  return sum;
}

}  // namespace

// The first row in memory is the top one, unless flipped.
TEST(AppleTextService, TextStandsOnItsBaseLine) {
  TRaster32P ras = empty(80, 60), flipped = empty(80, 60);
  for (const TRaster32P &r : {ras, flipped}) {
    const std::unique_ptr<Painter> p = apple().paintOn(r, true);
    if (r == flipped) p->flipVertically(60);
    p->setFont(pixels(40));
    p->setPen(TPixel32(200, 100, 50));
    p->drawText(10, 45, L"L");
  }
  const TRect box = inked(ras);
  EXPECT_NEAR(box.y1, 44, 1);
  EXPECT_NEAR(box.y0, 45 - 28, 4);
  EXPECT_NEAR(box.x0, 13, 3);
  EXPECT_GT(ink(ras, 40, 44), 1.5 * ink(ras, 20, 24)) << "the foot of the L";
  const TRect other = inked(flipped);
  EXPECT_EQ(other.y0, 59 - box.y1);
  EXPECT_EQ(other.y1, 59 - box.y0);
  // in the pen's colour
  const TPixel32 p = ras->pixels(box.y1 - 1)[box.x0 + 6];
  EXPECT_NEAR(p.r, 200, 2);
  EXPECT_NEAR(p.g, 100, 2);
  EXPECT_NEAR(p.b, 50, 2);
  EXPECT_EQ(p.m, 255);
}

TEST(AppleTextService, TextIsPlacedInItsRectangle) {
  const Rect rect{20, 10, 160, 80};
  const auto box = [&](int alignment, const wchar_t *text) {
    TRaster32P ras = empty(200, 100);
    {
      const std::unique_ptr<Painter> p = apple().paintOn(ras, true);
      p->setFont(pixels(20));
      p->drawText(rect, alignment, text);
    }
    return inked(ras);
  };
  const TRect topLeft = box(AlignLeft | AlignTop, L"HH");
  EXPECT_NEAR(topLeft.x0, 21, 2);
  EXPECT_LT(topLeft.y0, 20);
  const TRect bottomRight = box(AlignRight | AlignBottom, L"HH");
  EXPECT_NEAR(bottomRight.x1, 178, 2);
  EXPECT_GT(bottomRight.y1, 80);
  const TRect centre = box(AlignCenter, L"HH");
  EXPECT_NEAR(centre.x0 + centre.x1, 200, 3);
  EXPECT_NEAR(centre.y0 + centre.y1, 100, 6);
  // two lines, and one that is wrapped
  EXPECT_GT(box(AlignLeft | AlignTop, L"H\nH").y1, topLeft.y1 + 18);
  EXPECT_GT(
      box(AlignLeft | AlignTop | TextWordWrap, L"HHHH HHHH HHHH HHHH HHHH").y1,
      topLeft.y1 + 18);
  EXPECT_LE(box(AlignLeft | AlignTop, L"HHHHHHHHHHHHHHHHHHHHHHHHH").x1, 179)
      << "clipped";
}

TEST(AppleTextService, MeasuresAndDescriptions) {
  Font font       = pixels(30);
  const Metrics m = apple().metrics(font, L"mm");
  EXPECT_GT(m.ascent, 20);
  EXPECT_GT(m.height, m.ascent);
  EXPECT_GT(m.horizontalAdvance,
            apple().metrics(font, L"ii").horizontalAdvance);
  EXPECT_EQ(apple().metrics(font, L"").horizontalAdvance, 0);
  EXPECT_EQ(apple().fontPixelSize(font), 30);

  // QFont::toString()'s format, as scenes from the desktop have it
  Font arial;
  arial.description = L"Arial,12,-1,5,75,1,0,0,0,0";
  EXPECT_EQ(apple().fontDescription(arial), L"Arial,12,-1,5,75,1,0,0,0,0");
  EXPECT_EQ(apple().fontPixelSize(arial), -1);
  arial.pixelSize = 40;
  EXPECT_EQ(apple().fontDescription(arial), L"Arial,-1,40,5,75,1,0,0,0,0");
  Font plain        = arial;
  plain.description = L"Arial,12,-1,5,50,0,0,0,0,0";
  EXPECT_NE(apple().metrics(arial, L"mmmmii").horizontalAdvance,
            apple().metrics(plain, L"mmmmii").horizontalAdvance)
      << "bold";
}

// Drawing on pixels that are not premultiplied leaves the others alone, and
// shapes cover the pixels a QPainter's cover.
TEST(AppleTextService, ShapesAndStraightPixels) {
  TRaster32P ras(40, 30);
  for (int y = 0; y < 30; ++y)
    for (int x = 0; x < 40; ++x) ras->pixels(y)[x] = TPixel32(x, y, 77, 3);
  const TRaster32P before = ras->clone();
  {
    const std::unique_ptr<Painter> p = apple().paintOn(ras, false);
    p->fillRect(5, 6, 10, 4, TPixel32(10, 200, 30, 255));
    p->setPen(TPixel32(255, 0, 0));
    p->drawRect(20, 10, 8, 5);
  }
  for (int y = 0; y < 30; ++y)
    for (int x = 0; x < 40; ++x) {
      const bool filled   = x >= 5 && x < 15 && y >= 6 && y < 10;
      const bool frame    = x >= 20 && x <= 28 && y >= 10 && y <= 15 &&
                            (x == 20 || x == 28 || y == 10 || y == 15);
      const TPixel32 want = filled  ? TPixel32(10, 200, 30)
                            : frame ? TPixel32(255, 0, 0)
                                    : before->pixels(y)[x];
      ASSERT_EQ(ras->pixels(y)[x], want) << x << ", " << y;
    }
}

// What the tools' bubbles and hooks need.
TEST(AppleTextService, BoundsOfATextAndEllipses) {
  const Font font = pixels(13);
  const Rect r    = apple().textBounds(font, L"Linking");
  EXPECT_EQ(r.x, 0);
  EXPECT_LT(r.y, -8) << "from the base line up";
  EXPECT_GT(r.y + r.height, 0) << "and down";
  EXPECT_GT(r.width, 30);
  EXPECT_EQ(apple().textBounds(font, L"").width, 0);

  // text higher than its rectangle: cut, or not
  const auto rows = [&](int flags) {
    TRaster32P ras = empty(100, 60);
    {
      const std::unique_ptr<Painter> p = apple().paintOn(ras, true);
      p->setFont(pixels(30));
      p->drawText({10, 28, 80, 4}, AlignCenter | flags, L"H");
    }
    return inked(ras).getLy();
  };
  EXPECT_LE(rows(0), 4);
  EXPECT_GT(rows(TextDontClip), 15);

  TRaster32P ras = empty(20, 20);
  {
    const std::unique_ptr<Painter> p = apple().paintOn(ras, true);
    p->setPen(TPixel32(255, 0, 0));
    p->setBrush(TPixel32(0, 0, 255));
    p->drawEllipse({5, 5, 10, 10});
  }
  EXPECT_EQ(ras->pixels(10)[10], TPixel32(0, 0, 255));
  EXPECT_EQ(ras->pixels(5)[5].m, 0) << "a corner";
  EXPECT_EQ(ras->pixels(10)[5].r, 255);
  EXPECT_NEAR(inked(ras).getLx(), 11, 1);
}

TEST(AppleTextService, ReadsPicturesTheRightWayUp) {
  const std::unique_ptr<Image> none = apple().readImage(TFilePath("/no/such"));
  ASSERT_TRUE(none);
  EXPECT_EQ(none->width(), 0);

  const std::unique_ptr<Image> gradient = apple().readImage(
      nexttoonz_test::fixturePath("drawings/bg_gradient.0001.png"));
  ASSERT_GT(gradient->width(), 0);
  // drawn whole, and its lower half alone: the same rows
  TRaster32P whole = empty(32, 32), shifted = empty(32, 32);
  apple().paintOn(whole, true)->drawImage({0, 0, 32, 32}, *gradient);
  apple().paintOn(shifted, true)->drawImage({0, -16, 32, 32}, *gradient);
  EXPECT_EQ(whole->pixels(24)[16], shifted->pixels(8)[16]);
}

TEST(AppleTextService, Dates) {
  const std::wstring day = apple().formatDate(1767225600000LL + 43200000LL,
                                              false, "en_US");  // 2026-01-01
  EXPECT_NE(day.find(L"January 1, 2026"), std::wstring::npos)
      << ::to_string(day);
  EXPECT_NE(apple().formatDate(1767268800000LL, true, "en_US").find(L":"),
            std::wstring::npos);
}

// The camera's name where the old viewer writes it, as large, in letters the
// old one had none of.
TEST(AppleTextService, TheViewersText) {
  if (!TVectorRasterizer::isAvailable())
    GTEST_SKIP() << "this build has no rasteriser but OpenGL";
  const ViewerOverlay::TextPainter text = ViewerOverlay::textBy(apple());
  const auto draw = [&](const std::string &name, const TCanvasAffine &view) {
    TRaster32P ras = empty(300, 100);
    EXPECT_TRUE(TVectorRasterizer::drawOnCanvas(ras, [&](TCanvas &canvas) {
      canvas.concat(view);
      text(canvas, TPointD(10, 20), 2, name, TCanvasColor(1, 0, 0));
    }));
    return ras;
  };
  const TRect box = inked(draw("LH", TCanvasAffine()));
  EXPECT_NEAR(box.y0, 20, 1) << "rows go up: the base line";
  EXPECT_NEAR(box.getLy(), 14, 2) << "as high as the old capitals";
  EXPECT_NEAR(box.x0, 12, 2);
  const TRect large = inked(draw("LH", TCanvasAffine::scale(2, 2)));
  EXPECT_NEAR(large.y0, 40, 1);
  EXPECT_NEAR(large.getLy(), 28, 3);

  const TRaster32P chinese = draw("\xe7\x9b\xb8\xe6\x9c\xba", TCanvasAffine());
  EXPECT_NEAR(inked(chinese).getLx(), 38, 6) << "two full width characters";
  const TRaster32P l = draw("L", TCanvasAffine());
  EXPECT_GT(ink(l, 20, 21), 1.5 * ink(l, 28, 29)) << "not upside down";
  EXPECT_LT(inked(draw("LH", TCanvasAffine::scale(0.1, 0.1))).x1, 0)
      << "too small to read";
}
