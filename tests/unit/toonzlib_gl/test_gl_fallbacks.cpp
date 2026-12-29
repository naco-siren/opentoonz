// What toonzlib draws with OpenGL (step 17.1a of doc/nexttoonz_core_noqt.md):
// pinned before 17.1 moves it out of toonzlib, so that every sub-step can
// show it draws the same. The OpenGL fallbacks run with the CPU rasteriser
// deselected (TVectorRasterizer::select(false), what
// NEXTTOONZ_VECTOR_RASTERIZER=gl does in tcomposer): the whole-frame one of
// ToonzScene::renderFrame() (scene icons, thumbnails, printing), the
// OpenGL-only renderFrame() with a placed rectangle (meshify, Plastic
// textures), and the ink strokes and full-colour strokes the tools add.
//
// OpenGL draws differently on different machines (drivers, the software
// renderer of the Linux VM), so each platform has its own pinned files
// (<name>.macos.txt, <name>.linux.txt), and so has Intel's driver on the Mac
// (<name>.macos-intel.txt: the one that runs these tests, tools/brix); they
// hold a hash of each raster.

#include "gl_driver.h"
#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "toonz/tcamera.h"
#include "tgl.h"
#include "tpalette.h"
#include "traster.h"
#include "trasterimage.h"
#include "trop.h"
#include "tstroke.h"
#include "ttoonzimage.h"
#include "tvectorrasterizer.h"

#include "toonz/toonzglview.h"
#include "toonz/toonzimageutils.h"
#include "toonz/toonzscene.h"
#include "toonz/trasterimageutils.h"
#include "toonz/tstageobjecttree.h"
#include "toonz/txsheet.h"

#include <QImage>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QSurfaceFormat>

#include <cstdio>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using nexttoonz_test::expectPinnedText;
using nexttoonz_test::fixturePath;

namespace {

#if defined(__APPLE__)
const char *const kPlatform = "macos";
#elif defined(_WIN32)
const char *const kPlatform = "windows";
#else
const char *const kPlatform = "linux";
#endif

void pin(const std::string &name, const std::string &text) {
  expectPinnedText(
      "glfallbacks",
      name + "." + kPlatform + (nexttoonz_test::isIntelOnMac() ? "-intel" : ""),
      text);
}

// NEXTTOONZ_TOOL_PICTURES: a folder for what was drawn, to look at where a hash
// is another one. Of a Toonz raster ink, paint and tone are red, green, blue.
QRgb seen(const TPixel32 &p) { return qRgba(p.r, p.g, p.b, p.m); }
QRgb seen(const TPixelCM32 &p) {
  return qRgb(40 * p.getInk(), 40 * p.getPaint(), p.getTone());
}
template <class Pixel>
void keep(const std::string &name, const TRasterPT<Pixel> &ras) {
  if (!qEnvironmentVariableIsSet("NEXTTOONZ_TOOL_PICTURES")) return;
  QImage image(ras->getLx(), ras->getLy(), QImage::Format_ARGB32);
  for (int y = 0; y < ras->getLy(); ++y)
    for (int x = 0; x < ras->getLx(); ++x)
      image.setPixel(x, ras->getLy() - 1 - y, seen(ras->pixels(y)[x]));
  image.save(qEnvironmentVariable("NEXTTOONZ_TOOL_PICTURES") + "/gl_" +
             QString::fromStdString(name) + ".png");
}

// FNV-1a of the pixels, row by row (the wrap may hold more than lx).
template <class Pixel>
std::string hashOf(const TRasterPT<Pixel> &ras) {
  unsigned long long h = 1469598103934665603ull;
  ras->lock();
  for (int y = 0; y < ras->getLy(); ++y) {
    const unsigned char *p =
        reinterpret_cast<const unsigned char *>(ras->pixels(y));
    for (size_t i = 0; i < ras->getLx() * sizeof(Pixel); ++i)
      h = (h ^ p[i]) * 1099511628211ull;
  }
  ras->unlock();
  char text[64];
  std::snprintf(text, sizeof text, "%dx%d %016llx", ras->getLx(),
                ras->getLy(), h);
  return text;
}

std::unique_ptr<ToonzScene> loadScene(const std::string &name) {
  std::unique_ptr<ToonzScene> scene(new ToonzScene());
  scene->load(fixturePath("scenes/" + name + ".tnz"));
  return scene;
}

// The CPU rasteriser deselected for the test, put back afterwards.
class GlFallbacks : public ::testing::Test {
protected:
  bool m_wasSelected = false;
  void SetUp() override {
    m_wasSelected = TVectorRasterizer::isSelected();
    TVectorRasterizer::select(false);
  }
  void TearDown() override { TVectorRasterizer::select(m_wasSelected); }
};

TStroke *wave(double thickness, int style) {
  std::vector<TThickPoint> points;
  for (int i = 0; i < 9; ++i)
    points.push_back(
        TThickPoint(-60 + 15 * i, ((i % 2) ? 14 : -14), thickness));
  TStroke *s = new TStroke(points);
  s->setStyle(style);
  return s;
}

TStroke *loop(double r, int style) {
  std::vector<TThickPoint> points;
  const int n       = 8;
  const double step = 2.0 * std::acos(-1.0) / n;
  for (int i = 0; i < n; ++i) {
    const double a = i * step, am = a + step / 2;
    const double cr = r / std::cos(step / 2);
    points.push_back(TThickPoint(r * std::cos(a), r * std::sin(a), 2.0));
    points.push_back(TThickPoint(cr * std::cos(am), cr * std::sin(am), 2.0));
  }
  points.push_back(points[0]);
  TStroke *s = new TStroke(points);
  s->setSelfLoop(true);
  s->setStyle(style);
  return s;
}

}  // namespace

// The whole-frame fallback of renderFrame(): what scene icons, xsheet
// thumbnails and printing get when the CPU rasteriser is off.
TEST_F(GlFallbacks, WholeFrameRender) {
  std::ostringstream s;
  for (const char *name : {"vector_basic", "vector_styles", "toonz_raster_basic",
                           "raster_png_basic", "plastic_basic", "subxsheet",
                           "stage_showcase"}) {
    std::unique_ptr<ToonzScene> scene = loadScene(name);
    for (int row : {0, 5}) {
      TRaster32P frame(320, 180);
      frame->fill(TPixel32(255, 255, 255, 255));
      scene->renderFrame(frame, row, 0, false);
      s << name << " " << row << " " << hashOf(frame) << "\n";
      keep(std::string("whole_") + name + "_" + std::to_string(row), frame);
    }
  }
  pin("wholeframe", s.str());
}

// The renderFrame() with a placed rectangle, OpenGL only (meshify, Plastic
// textures): it draws on the context that is current.
TEST_F(GlFallbacks, PlacedRectRender) {
  QOffscreenSurface surface;
  QSurfaceFormat format;
  format.setProfile(QSurfaceFormat::CompatibilityProfile);
  surface.setFormat(format);
  surface.create();
  QOpenGLContext context;
  context.setFormat(format);
  ASSERT_TRUE(context.create());
  ASSERT_TRUE(context.makeCurrent(&surface));

  std::ostringstream s;
  // plastic_basic: its level's texture is made by the vector rasteriser's
  // fallback, which left the frame's framebuffer object unbound, so the
  // Plastic level was drawn where nothing read it (known issue 95)
  for (const char *name : {"plastic_basic", "vector_basic", "subxsheet"}) {
    std::unique_ptr<ToonzScene> scene = loadScene(name);
    TXsheet *xsh = scene->getXsheet();
    for (int row : {0, 5}) {
      TRaster32P frame(256, 192);
      frame->clear();
      // what the context's set-up left (Mesa reports one there): the code
      // under test asserts in debug builds that it finds none
      while (glGetError() != GL_NO_ERROR) {
      }
      // ToonzScene::renderFrame() until step 17.1d
      ToonzGlView::renderFrame(*scene, frame, row, xsh,
                               TRectD(-160, -120, 160, 120), TAffine());
      s << name << " " << row << " " << hashOf(frame) << "\n";
      keep(std::string("placed_") + name + "_" + std::to_string(row), frame);
    }
  }
  context.doneCurrent();
  pin("placedrect", s.str());
}

// Strokes the tools add to images with the CPU rasteriser off: ink strokes
// on a Toonz raster (plain, selective, filled), a stroke on a full-colour
// raster.
TEST_F(GlFallbacks, StrokesOnImages) {
  std::ostringstream s;
  for (int variant = 0; variant < 3; ++variant) {
    TRasterCM32P ras(200, 120);
    ras->fill(TPixelCM32());
    TToonzImageP ti(new TToonzImage(ras, ras->getBounds()));
    ti->setPalette(new TPalette());
    std::unique_ptr<TStroke> stroke(variant == 2 ? loop(40, 1) : wave(4, 1));
    // the clip is in the raster's coordinates (the tools pass one; an empty
    // one draws nothing)
    TRect r = ToonzImageUtils::addInkStroke(ti, stroke.get(), 1,
                                            variant == 1, variant == 2,
                                            TRectD(0, 0, 200, 120));
    s << "ink " << variant << " rect " << r.x0 << " " << r.y0 << " " << r.x1
      << " " << r.y1 << " " << hashOf(ti->getCMapped()) << "\n";
    keep("ink_" + std::to_string(variant), ti->getCMapped());
  }
  for (bool aa : {true, false}) {
    TRaster32P ras(200, 120);
    ras->fill(TPixel32(255, 255, 255, 255));
    TRasterImageP ri(new TRasterImage(ras));
    ri->setPalette(new TPalette());  // style 1 is its first colour
    std::unique_ptr<TStroke> stroke(wave(5, 1));
    TRect r = TRasterImageUtils::addStroke(ri, stroke.get(), TRectD(), 0.8, aa);
    s << "fullcolor " << aa << " rect " << r.x0 << " " << r.y0 << " " << r.x1
      << " " << r.y1 << " " << hashOf(TRaster32P(ri->getRaster())) << "\n";
    keep("fullcolor_" + std::to_string(aa), TRaster32P(ri->getRaster()));
  }
  pin("strokes", s.str());
}
