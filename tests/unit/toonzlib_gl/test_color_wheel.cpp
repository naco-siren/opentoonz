// The style editor's colour wheel (toonz/viewer/colorwheel.h): the same
// colours picked and the same picture on OpenGL as before step 8 of
// doc/nexttoonz_phase3_canvas.md (old_colorwheel.h), and nearly the same
// picture on a raster.

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "old_colorwheel.h"

#include "tofflinegl.h"

#include "toonz/imagepaintergl.h"

#include <QColor>

#include <algorithm>
#include <cmath>
#include <cstdlib>

using ColorWheel::Color;
using ColorWheel::Layout;
using ColorWheel::Part;

namespace {

const TDimension kSizes[] = {{300, 200}, {431, 150}, {120, 333}, {57, 23}};

int differing(const TRaster32P &a, const TRaster32P &b, int most) {
  int n = 0;
  for (int y = 0; y < a->getLy(); ++y)
    for (int x = 0; x < a->getLx(); ++x) {
      const TPixel32 p = a->pixels(y)[x], q = b->pixels(y)[x];
      n += std::abs(p.r - q.r) > most || std::abs(p.g - q.g) > most ||
           std::abs(p.b - q.b) > most;
    }
  return n;
}

}  // namespace

// All there are, against the style editor's (ColorModel)
TEST(ColorWheelGl, CountsTheColorsAsQtDoes) {
  for (int h = 0; h < 360; ++h)
    for (int s = 0; s <= 100; ++s)
      for (int v = 0; v <= 100; ++v) {
        const QColor old = QColor::fromHsvF(h / 360., s / 100., v / 100.);
        const TPixel32 p = ColorWheel::toPixel({h, s, v}, 7);
        ASSERT_EQ(p, TPixel32(old.red(), old.green(), old.blue(), 7))
            << h << " " << s << " " << v;
      }
  for (int r = 0; r < 256; ++r)
    for (int g = 0; g < 256; ++g)
      for (int b = 0; b < 256; ++b) {
        const QColor old(r, g, b);
        const Color c = ColorWheel::fromPixel(TPixel32(r, g, b));
        if (c.hue == std::max(old.hue(), 0) &&
            c.saturation == (int)std::round(old.saturationF() * 100.) &&
            c.value == (int)std::round(old.valueF() * 100.))
          continue;
        FAIL() << r << " " << g << " " << b << ": " << c.hue << " "
               << c.saturation << " " << c.value << ", not " << old.hue() << " "
               << old.saturationF() << " " << old.valueF();
      }
}

TEST(ColorWheelGl, PicksTheSameColors) {
  for (const TDimension &size : kSizes) {
    Old::ColorWheelWindow old;
    old.resize(size.lx, size.ly);
    const Layout layout(size);
    int wheel = 0, triangle = 0;
    for (int y = -20; y < size.ly + 20; ++y)
      for (int x = -20; x < size.lx + 20; ++x) {
        const Part part = old.partAt(QPoint(x, y));
        ASSERT_EQ((int)part, (int)layout.partAt(TPoint(x, y))) << x << " " << y;
        wheel += part == Part::Wheel, triangle += part == Part::Triangle;

        const Color from = {17, 34, 51};
        Color c          = layout.pick(Part::Wheel, TPoint(x, y), from);
        old.m_color      = from;
        old.clickLeftWheel(QPoint(x, y));
        ASSERT_EQ(old.m_color.hue, c.hue) << x << " " << y;
        ASSERT_EQ(old.m_color.saturation, c.saturation) << x << " " << y;
        ASSERT_EQ(51, c.value);

        c           = layout.pick(Part::Triangle, TPoint(x, y), from);
        old.m_color = from;
        old.clickRightTriangle(QPoint(x, y));
        ASSERT_EQ(17, c.hue);
        ASSERT_EQ(old.m_color.saturation, c.saturation) << x << " " << y;
        ASSERT_EQ(old.m_color.value, c.value) << x << " " << y;
      }
    EXPECT_GT(wheel, 0);
    EXPECT_GT(triangle, 0);
  }
}

TEST(ColorWheelGl, LooksTheSame) {
  for (const TDimension &size : kSizes) {
    TOfflineGL gl(size);
    gl.makeCurrent();
    glDisable(GL_DITHER);
    glViewport(0, 0, size.lx, size.ly);
    Old::ColorWheelWindow old;
    old.resize(size.lx, size.ly);
    const Layout layout(size);

    for (int hue = 0; hue < 360; hue += 13)
      for (const Color &color :
           {Color{hue, 100, 100}, Color{hue, 63, 41}, Color{hue, 20, 40}}) {
        glClearColor(0.5f, 0.5f, 0.5f, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        glOrtho(0, size.lx, size.ly, 0, 1, -1);
        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();
        old.m_color = color;
        old.paint();
        const TRaster32P before = gl.getRaster()->clone();

        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        glOrtho(0, size.lx, 0, size.ly, 1, -1);
        glMatrixMode(GL_MODELVIEW);
        const auto paint = [&](ImagePicture::Surface &surface) {
          surface.clear(TCanvasColor(0.5f, 0.5f, 0.5f));
          surface.drawOnCanvas(
              [&](TCanvas &canvas) { layout.draw(canvas, color); });
        };
        TGlImageSurface window(size);
        paint(window);
        const TRaster32P after = gl.getRaster()->clone();
        // A mark exactly between two rows of pixels goes to the one or the
        // other: two sides of the square, twice six pixels off.
        EXPECT_LE(differing(before, after, 1), 24)
            << size.lx << " wide, " << hue << " " << color.value;

        TRaster32P ras(size);
        ImagePicture::RasterSurface raster(ras);
        paint(raster);
        ASSERT_FALSE(raster.hasFailed());
        EXPECT_LE(differing(after, ras, 4), 0.02 * size.lx * size.ly)
            << size.lx << " wide, " << hue << " " << color.value;
      }
    EXPECT_EQ(glGetError(), (GLenum)GL_NO_ERROR);
    gl.doneCurrent();
  }
}
