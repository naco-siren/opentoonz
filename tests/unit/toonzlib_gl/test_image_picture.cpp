// One image in a window (toonz/viewer/imagepicture.h) on the OpenGL surface,
// pixel for pixel what the flipbook, the viewer's preview and the popups'
// samples drew before step 8 of doc/nexttoonz_phase3_canvas.md
// (old_imagepainter.h); and on a raster, the same picture.

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "old_imagepainter.h"

#include "tofflinegl.h"
#include "tvectorrasterizer.h"

#include "toonz/imagepaintergl.h"
#include "toonz/toonzscene.h"
#include "toonz/txsheet.h"
#include "toonz/txshcell.h"
#include "toonz/txshsimplelevel.h"
#include "toonz/viewer/vieweroverlay.h"

#include <algorithm>
#include <cstdlib>
#include <functional>
#include <memory>
#include <numeric>
#include <sstream>
#include <string>
#include <vector>

using namespace ImagePicture;
using ImagePainter::CompareSettings;
using ImagePainter::VisualSettings;

namespace {

// Odd, so that the centre is not on a pixel's edge both ways.
const TDimension kWindow(431, 320);

// Draws as ImageViewer::resizeGL() sets the window up, or, with \p plane, as
// PlaneViewer::resizeGL().
TRaster32P draw(bool plane, const std::function<void()> &paint) {
  static TOfflineGL *gl = new TOfflineGL(kWindow);
  gl->makeCurrent();
  glViewport(0, 0, kWindow.lx, kWindow.ly);
  glMatrixMode(GL_PROJECTION);
  glLoadIdentity();
  if (plane)
    gluOrtho2D(0, kWindow.lx, 0, kWindow.ly);
  else
    glOrtho(0, kWindow.lx, 0, kWindow.ly, -4000, 4000);
  glMatrixMode(GL_MODELVIEW);
  glLoadIdentity();
  if (!plane) {
    glTranslatef(0.375, 0.375, 0.0);
    glTranslated(kWindow.lx * 0.5, kWindow.ly * 0.5, 0);
  }
  glDisable(GL_BLEND);
  glDisable(GL_DITHER);  // as the first image left it, for good
  glClearColor(0.2f, 0.4f, 0.6f, 1);
  glClear(GL_COLOR_BUFFER_BIT);
  paint();
  EXPECT_EQ(glGetError(), (GLenum)GL_NO_ERROR);
  const TRaster32P ras = gl->getRaster()->clone();
  gl->doneCurrent();
  return ras;
}

int channelsApart(const TPixel32 &a, const TPixel32 &b) {
  return std::max(
      {std::abs(a.r - b.r), std::abs(a.g - b.g), std::abs(a.b - b.b)});
}

// The pixels whose colours are more than \p most apart. (Not the alpha: no
// window shows it.)
int differing(const TRaster32P &a, const TRaster32P &b, int most = 0) {
  int n = 0;
  for (int y = 0; y < a->getLy(); ++y)
    for (int x = 0; x < a->getLx(); ++x)
      n += channelsApart(a->pixels(y)[x], b->pixels(y)[x]) > most;
  return n;
}

// Not counting the \p rows rows that differ the most.
int differingElsewhere(const TRaster32P &a, const TRaster32P &b, int most,
                       int rows) {
  std::vector<int> n;
  for (int y = 0; y < a->getLy(); ++y) {
    TRect row(0, y, a->getLx() - 1, y);
    n.push_back(differing(a->extract(row), b->extract(row), most));
  }
  std::sort(n.rbegin(), n.rend());
  return std::accumulate(n.begin() + rows, n.end(), 0);
}

// Where they are, for a test that fails.
std::string where(const TRaster32P &a, const TRaster32P &b, int most = 0) {
  std::ostringstream s;
  int left = 4;
  for (int y = 0; y < a->getLy(); ++y)
    for (int x = 0; x < a->getLx(); ++x) {
      const TPixel32 p = a->pixels(y)[x], q = b->pixels(y)[x];
      if (channelsApart(p, q) <= most || left-- <= 0) continue;
      s << x << ", " << y << ": " << (int)p.r << " " << (int)p.g << " "
        << (int)p.b << " and " << (int)q.r << " " << (int)q.g << " " << (int)q.b
        << "\n";
    }
  return s.str();
}

int drawn(const TRaster32P &a) {
  int n = 0;
  for (int y = 0; y < a->getLy(); ++y)
    for (int x = 0; x < a->getLx(); ++x)
      n += a->pixels(y)[x] != a->pixels(0)[0];
  return n;
}

TImageP firstImage(const std::string &sceneName) {
  // not deleted: the image cache is gone before the program's statics are
  static std::vector<ToonzScene *> &scenes = *new std::vector<ToonzScene *>;
  ToonzScene *scene                        = new ToonzScene();
  scenes.push_back(scene);
  scene->load(nexttoonz_test::fixturePath("scenes/" + sceneName + ".tnz"));
  const TXsheet *xsh = scene->getXsheet();
  for (int c = 0; c < xsh->getColumnCount(); ++c)
    if (TImageP image = xsh->getCell(0, c).getImage(false)) return image;
  return TImageP();
}

struct Sample {
  std::string name;
  TImageP image;
};

const std::vector<Sample> &samples() {
  static const std::vector<Sample> &all = *[] {
    std::vector<Sample> s = {
        {"vector", firstImage("vector_basic")},
        {"raster", firstImage("raster_png_basic")},
        {"toonz raster", firstImage("toonz_raster_basic")}};
    const TRasterP ras = TRasterImageP(s[1].image)->getRaster();
    const TRaster64P ras64(ras->getSize());
    const TRasterFP rasF(ras->getSize());
    TRop::convert(ras64, ras);
    TRop::convert(rasF, ras);
    s.push_back({"16 bits", TRasterImageP(new TRasterImage(ras64))});
    s.push_back({"float", TRasterImageP(new TRasterImage(rasF))});
    return new std::vector<Sample>(s);
  }();
  return all;
}

struct View {
  const char *name;
  TAffine aff;
};
const std::vector<View> kViews = {
    {"small", TScale(0.23)},
    {"one", TAffine()},
    {"large", TTranslation(-31.3, 60.7) * TScale(2.37)},
    {"part", TTranslation(170, -121.5) * TScale(0.4)},
    {"flipped", TScale(-0.31, 0.31)},
    {"away", TTranslation(9000, 0)}};

void compareImage(const Sample &sample, const View &view,
                  const VisualSettings &vs, const CompareSettings &cs,
                  const TDimension &imageSize = TDimension(0, 0),
                  const TRect &loadbox        = TRect()) {
  SCOPED_TRACE(sample.name + ", " + view.name);
  ASSERT_TRUE(sample.image);
  const auto old = [&] {
    Old::paintImage(sample.image, imageSize, kWindow, view.aff, vs, cs,
                    loadbox);
  };
  // Twice: the first picture of 16 bits that a program draws comes out one
  // step off here and there, whichever code draws it (macOS's driver).
  draw(false, old);
  const TRaster32P before = draw(false, old);
  const TRaster32P after  = draw(false, [&] {
    TGlImageSurface surface(kWindow, TPointD(0.375, 0.375));
    drawImage(surface, sample.image, imageSize, view.aff, vs, cs, loadbox);
  });
  EXPECT_EQ(differing(before, after), 0) << where(before, after);

  if (!TVectorRasterizer::isAvailable()) return;
  const TRaster32P ras(kWindow);
  ras->fill(TPixel32(51, 102, 153));
  RasterSurface surface(ras);
  drawImage(surface, sample.image, imageSize, view.aff, vs, cs, loadbox);
  EXPECT_FALSE(surface.hasFailed());
  if (TVectorImageP(sample.image)) {
    // other edges, and a line half a pixel off: next to nothing else
    EXPECT_LT(differing(after, ras, 60), 0.03 * kWindow.lx * kWindow.ly);
  } else {
    // 16 bits and floats become 8 in the driver there, here in TRop; and
    // OpenGL leaves out the last pixel of a line, of which there are six.
    // A line or an edge exactly between two rows of pixels goes to the one or
    // the other: Mesa and the CPU do not agree.
    const int rows = vs.m_doCompare                             ? 4
                     : vs.m_blankColor != TPixel32::Transparent ? 2
                                                                : 0;
    EXPECT_LE(differingElsewhere(after, ras, 1, rows), vs.m_doCompare ? 6 : 0)
        << where(after, ras, 1);
  }
}

VisualSettings settings(int bg) {
  VisualSettings vs;
  vs.m_bg             = bg;
  vs.m_drawExternalBG = true;
  return vs;
}
const int kBackgrounds[] = {0x40000, 0x80000, 0x100000};

}  // namespace

TEST(ImagePictureGl, Images) {
  for (const Sample &sample : samples())
    for (const View &view : kViews)
      for (int bg : kBackgrounds)
        for (bool external : {false, true}) {
          VisualSettings vs   = settings(bg);
          vs.m_drawExternalBG = external;
          compareImage(sample, view, vs, CompareSettings());
        }
}

TEST(ImagePictureGl, Channels) {
  for (const Sample &sample : samples())
    for (int channels : {(int)TRop::RChan, TRop::GChan | TRop::BChan,
                         (int)TRop::MChan, TRop::RChan | TRop::MChan})
      for (bool grey : {false, true})
        for (int bg : kBackgrounds) {
          // the windows show one channel in greys, never several
          if (grey && (channels & (channels - 1))) continue;
          VisualSettings vs = settings(bg);
          vs.m_colorMask    = channels;
          vs.m_greytones    = grey;
          SCOPED_TRACE(channels);
          compareImage(sample, kViews[2], vs, CompareSettings());
          vs.m_drawExternalBG = false;
          compareImage(sample, kViews[0], vs, CompareSettings());
        }
}

TEST(ImagePictureGl, Comparison) {
  const double none = ImagePainter::DefaultCompareValue;
  for (const char *other : {"", "raster", "toonz raster"}) {
    TImageP image;
    for (const Sample &sample : samples())
      if (sample.name == other) image = sample.image;
    if (image) TImageCache::instance()->add("TnzCompareImg", image);
    for (const Sample &sample : samples())
      for (const TPointD &at : {TPointD(0.37, none), TPointD(none, 0.61),
                                TPointD(0.5, 0.25), TPointD(none, none)})
        for (bool swap : {false, true}) {
          VisualSettings vs = settings(0x80000);
          vs.m_doCompare    = true;
          CompareSettings cs;
          cs.m_compareX = at.x, cs.m_compareY = at.y, cs.m_swapCompared = swap;
          compareImage(sample, kViews[0], vs, cs);
          compareImage(sample, kViews[2], vs, cs);
        }
    TImageCache::instance()->remove("TnzCompareImg");
  }
}

TEST(ImagePictureGl, PartsOfAFrame) {
  for (const Sample &sample : samples())
    for (const View &view : kViews)
      compareImage(sample, view, settings(0x100000), CompareSettings(),
                   TDimension(900, 700), TRect(120, 80, 480, 360));
}

TEST(ImagePictureGl, BlankFrames) {
  VisualSettings vs = settings(0x80000);
  vs.m_blankColor   = TPixel32(10, 200, 90);
  for (const Sample &sample : samples())
    for (const View &view : kViews)
      compareImage(sample, view, vs, CompareSettings());
}

TEST(ImagePictureGl, Checks) {
  for (int checks : {ToonzCheck::eBlackBg, ToonzCheck::eInk, ToonzCheck::ePaint,
                     ToonzCheck::eTransparency, ToonzCheck::eGap}) {
    ToonzCheck::instance()->setColorIndex(1);
    ToonzCheck::instance()->toggleCheck(checks);
    VisualSettings vs = settings(0x80000);
    vs.m_useChecks    = true;
    for (const Sample &sample : samples())
      compareImage(sample, kViews[1], vs, CompareSettings());
    ToonzCheck::instance()->toggleCheck(checks);
  }
}

//-----------------------------------------------------------------------------

namespace {

void compareLines(bool plane, const std::function<void()> &old,
                  const std::function<void(Surface &)> &now) {
  const TRaster32P before = draw(plane, old);
  const TRaster32P after  = draw(plane, [&] {
    TGlImageSurface surface(kWindow);
    now(surface);
  });
  EXPECT_EQ(differing(before, after), 0) << where(before, after);
  EXPECT_GT(drawn(after), 0);
}

}  // namespace

TEST(ImagePictureGl, FramesAndSelections) {
  compareLines(
      false, [] { Old::drawPending(kWindow.lx, kWindow.ly); },
      [](Surface &surface) {
        surface.drawOnCanvas([](TCanvas &c) { drawPendingFrames(c, kWindow); });
      });

  const TRectD box(20.25, 31.5, 380.75, 277);
  compareLines(
      false,
      [&] {
        Old::drawSafeArea(box, {{95, 90, 255, 0, 0}, {80, 81.5, 9, 99, 199}});
      },
      [&](Surface &surface) {
        surface.drawOnCanvas([&](TCanvas &c) {
          drawSafeAreas(c, box,
                        {{95, 90, TPixel32(255, 0, 0)},
                         {80, 81.5, TPixel32(9, 99, 199)}});
        });
      });

  for (Selection what : {Selection::Zoom, Selection::Loadbox, Selection::Pick})
    for (const TPoint &to : {TPoint(90, 70), TPoint(-160, 20),
                             TPoint(-111, -99), TPoint(60, -131)}) {
      const TPoint from(-30, 13);
      compareLines(
          false,
          [&] {
            Old::drawSelection(from, to, what == Selection::Pick,
                               what == Selection::Zoom);
          },
          [&](Surface &surface) {
            surface.drawOnCanvas(
                [&](TCanvas &c) { drawSelection(c, kWindow, from, to, what); });
          });
    }
}

//-----------------------------------------------------------------------------

namespace {

const std::vector<View> kPlaneViews = {
    {"reset", TTranslation(215.5, 160)},
    {"small", TTranslation(215.5, 160) * TScale(0.27)},
    {"large", TTranslation(77.7, 301.2) * TScale(3.3)}};

Old::PlaneViewer oldPlane(const TAffine &view, const TPixel32 &color1,
                          const TPixel32 &color2) {
  Old::PlaneViewer v;
  v.m_aff   = view;
  v.m_width = kWindow.lx, v.m_height = kWindow.ly;
  v.m_bgColorF[0] = color1.r / 255.0, v.m_bgColorF[1] = color1.g / 255.0,
  v.m_bgColorF[2] = color1.b / 255.0;
  v.m_bgColorF[3] = color2.r / 255.0, v.m_bgColorF[4] = color2.g / 255.0,
  v.m_bgColorF[5] = color2.b / 255.0;
  return v;
}

TMeshImageP triangles() {
  TTextureMeshP mesh(new TTextureMesh);
  const TPointD points[] = {TPointD(-90, -60), TPointD(100, -75),
                            TPointD(80, 77), TPointD(-70, 90), TPointD(5, 3)};
  for (const TPointD &p : points)
    mesh->addVertex(TTextureVertex(RigidPoint(p)));
  for (int i = 0; i < 4; ++i) mesh->addFace(i, (i + 1) % 4, 4);
  TMeshImageP image(new TMeshImage);
  image->meshes().push_back(mesh);
  image->setDpi(72, 72);
  return image;
}

}  // namespace

TEST(ImagePictureGl, SamplesOnAPlane) {
  for (const TPixel32 &color2 : {TPixel32::White, TPixel32(90, 100, 230)})
    for (const View &view : kPlaneViews)
      for (const Sample &sample : samples()) {
        SCOPED_TRACE(sample.name + ", " + view.name);
        // The old code threw for floats.
        const bool floats       = sample.name == "float";
        const TRaster32P before = draw(true, [&] {
          if (floats) return;
          Old::PlaneViewer v = oldPlane(view.aff, TPixel32::White, color2);
          v.pushGLWorldCoordinates();
          v.drawBackground();
          glEnable(GL_BLEND);
          glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
          if (TVectorImageP vi = sample.image)
            v.draw(vi);
          else if (TToonzImageP ti = sample.image)
            v.draw(ti);
          else
            v.draw(TRasterImageP(sample.image));
          glDisable(GL_BLEND);
          v.popGLCoordinates();
        });
        Plane plane;
        plane.view      = view.aff;
        plane.colors[0] = TCanvasColor(1, 1, 1);
        plane.colors[1] = TCanvasColor::fromBytes(color2.r, color2.g, color2.b);
        const auto now  = [&](Surface &surface) {
          drawPlane(surface, plane);
          drawImageOnPlane(surface, sample.image, view.aff);
        };
        const TRaster32P after = draw(true, [&] {
          TGlImageSurface surface(kWindow);
          now(surface);
        });
        if (!floats)
          EXPECT_EQ(differing(before, after), 0) << where(before, after);
        EXPECT_GT(drawn(after), 0);

        if (!TVectorRasterizer::isAvailable()) continue;
        const TRaster32P ras(kWindow);
        RasterSurface surface(ras);
        now(surface);
        EXPECT_FALSE(surface.hasFailed());
        const bool vectors = (bool)TVectorImageP(sample.image);
        // The squares' edges go through the middle of pixels in these views,
        // which are then the one's or the other's, as the renderer likes.
        const bool squares = color2 != TPixel32::White;
        EXPECT_LE(differing(after, ras, vectors ? 60 : 2),
                  vectors || squares ? 0.03 * kWindow.lx * kWindow.ly : 0)
            << where(after, ras, 2);
      }
}

TEST(ImagePictureGl, LinesOnAPlane) {
  const TVectorImageP vi = samples()[0].image;
  ASSERT_TRUE(vi);
  const TMeshImageP mesh = triangles();
  for (const View &view : kPlaneViews) {
    SCOPED_TRACE(view.name);
    Old::PlaneViewer old = oldPlane(view.aff, TPixel32::White, TPixel32::White);
    compareLines(
        true,
        [&] {
          old.pushGLWorldCoordinates();
          old.drawVectors(vi);
          old.popGLCoordinates();
        },
        [&](Surface &s) { drawCenterlinesOnPlane(s, *vi, view.aff); });
    compareLines(
        true, [&] { old.drawMesh(mesh); },
        [&](Surface &s) { drawMeshOnPlane(s, *mesh, view.aff); });
    compareLines(
        true, [&] { old.drawInProgress(); },
        [&](Surface &s) {
          s.drawOnCanvas([](TCanvas &c) { drawWorkingFrame(c, kWindow); });
        });
  }
}
