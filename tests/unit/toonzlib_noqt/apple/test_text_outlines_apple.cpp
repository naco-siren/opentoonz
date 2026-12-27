// The letters of the native shells (tnzapple/ttextoutlines_apple.h) and the
// type tool's drawing with them. Not to the pixel, as fonts change with the
// system; Helvetica is on every Mac and iPad.

#include "ttextoutlines_apple.h"

#include <gtest/gtest.h>

#include "traster.h"
#include "ttextoutlines.h"

#include <algorithm>

using namespace TTextOutlines;

namespace {

Service &apple() { return *textOutlinesOfApple(); }

bool has(const std::vector<std::wstring> &names, const wchar_t *name) {
  return std::find(names.begin(), names.end(), name) != names.end();
}

// The part of \p box that is inside \p path.
double filled(const Path &path, const TRectD &box) {
  int n         = 0;
  const int all = 100;
  for (int y = 0; y < all; ++y)
    for (int x = 0; x < all; ++x)
      n += path.contains(TPointD(box.x0 + (x + 0.5) / all * box.getLx(),
                                 box.y0 + (y + 0.5) / all * box.getLy()));
  return double(n) / (all * all);
}

}  // namespace

TEST(AppleTextOutlines, FamiliesAndStyles) {
  const std::vector<std::wstring> families = apple().families();
  EXPECT_TRUE(has(families, L"Helvetica"));
  EXPECT_TRUE(std::is_sorted(families.begin(), families.end()));
  for (const std::wstring &f : families) EXPECT_NE(f[0], L'.');
  const std::vector<std::wstring> styles = apple().styles(L"Helvetica");
  EXPECT_TRUE(has(styles, L"Regular"));
  EXPECT_TRUE(has(styles, L"Bold"));
}

TEST(AppleTextOutlines, OutlinesStandOnTheBaseLine) {
  const std::unique_ptr<Font> font =
      apple().font(L"Helvetica", L"Regular", 100);
  ASSERT_TRUE(font);
  const Metrics m = font->metrics();
  EXPECT_NEAR(m.ascent, 77, 3);
  EXPECT_NEAR(m.descent, 23, 3);
  EXPECT_EQ(m.height, m.ascent + m.descent);
  EXPECT_GE(m.lineSpacing, m.height);
  EXPECT_NEAR(m.averageCharWidth, 44, 12);
  EXPECT_NEAR(font->advance(L'l'), 22, 2);
  EXPECT_NEAR(font->advance(L'H'), 72, 2);

  const Path h = font->outline(L'H');
  EXPECT_TRUE(h.contains(TPointD(12, 5))) << "its left stem";
  EXPECT_TRUE(h.contains(TPointD(12, 70)));
  EXPECT_TRUE(h.contains(TPointD(36, 38))) << "its bar";
  EXPECT_FALSE(h.contains(TPointD(36, 10)));
  EXPECT_FALSE(h.contains(TPointD(12, -2)));
  EXPECT_FALSE(h.contains(TPointD(12, 75)));
  // curves, and a hole
  const Path o = font->outline(L'O');
  EXPECT_FALSE(o.contains(TPointD(39, 36)));
  EXPECT_NEAR(filled(o, TRectD(0, -5, 78, 80)), 0.31, 0.06);
  EXPECT_TRUE(font->outline(L' ').isEmpty());

  const std::unique_ptr<Font> bold = apple().font(L"Helvetica", L"Bold", 100);
  EXPECT_GT(filled(bold->outline(L'l'), TRectD(0, 0, 28, 72)),
            1.3 * filled(font->outline(L'l'), TRectD(0, 0, 28, 72)));
}

TEST(AppleTextOutlines, AnotherFontHelpsOut) {
  const std::unique_ptr<Font> font = apple().font(L"Helvetica", L"Regular", 50);
  EXPECT_FALSE(font->outline(L'\u6f22').isEmpty());
  EXPECT_NEAR(font->advance(L'\u6f22'), 50, 3);
  EXPECT_FALSE(font->outline(L'\U00020000').isEmpty())
      << "outside the first 65,536";
}

TEST(AppleTextOutlines, PicturesShowTheOutlines) {
  const std::unique_ptr<Font> font = apple().font(L"Helvetica", L"Regular", 60);
  for (const wchar_t c : {L'g', L'B', L'\u6f22'}) {
    const Path path           = font->outline(c);
    const TRasterGR8P picture = font->picture(c);
    ASSERT_TRUE(picture);
    const Metrics m = font->metrics();
    EXPECT_EQ(picture->getLy(), m.height);
    // the picture begins where the letter does
    double left = 1e9;
    for (const Path::Element &e : path.elements) left = std::min(left, e.p.x);
    left    = std::floor(left);
    int off = 0, ink = 0;
    for (int y = 0; y < picture->getLy(); ++y)
      for (int x = 0; x < picture->getLx(); ++x) {
        const int v = picture->pixels(y)[x].value;
        ink += v < 128;
        const TPointD p(left + x + 0.5, y + 0.5 - m.descent);
        off += v < 40 && !path.contains(p);
        off += v > 215 && path.contains(p);
      }
    EXPECT_GT(ink, 200);
    EXPECT_LT(off, ink / 50) << int(c);
  }
}

TEST(AppleTextOutlines, TextsWithAFormatAreNotLaidOut) {
  Document document;
  document.source   = L"# title";
  document.markdown = true;
  Layout layout;
  EXPECT_FALSE(apple().layOut(document, layout));
}
