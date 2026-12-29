// Drawing again only what has changed (ViewerPicture::Kept, section 8.5 of
// doc/nexttoonz_phase3_canvas.md): whatever is done to a scene, one thing
// after the other, the picture is the one that drawing everything gives, bit
// for bit, and what is said to have changed holds everything that did.

#include <gtest/gtest.h>

#include "toonzlib_test_env.h"

#include "viewer_scene_env.h"

namespace {

const TDimension kView(480, 300);

int differing(const TRaster32P &a, const TRaster32P &b, const TRect &around) {
  int n = 0;  // outside \p around
  for (int y = 0; y < a->getLy(); ++y) {
    if (!std::memcmp(a->pixels(y), b->pixels(y), a->getLx() * sizeof(TPixel32)))
      continue;
    for (int x = 0; x < a->getLx(); ++x)
      if (around.isEmpty() || !around.contains(TPoint(x, y)))
        n += a->pixels(y)[x] != b->pixels(y)[x];
  }
  return n;
}

class Kept : public ::testing::Test {
protected:
  bool m_wasSelected = false;
  std::unique_ptr<ToonzScene> m_scene;
  ViewerPicture::Options m_options;
  ViewerPicture::Kept::Paint m_tool;
  ViewerPicture::Kept m_kept;
  TRaster32P m_before;  // the picture before the last one
  int m_row     = 0;
  double m_part = 0;  // of the view, the last time

  void SetUp() override {
    if (!TVectorRasterizer::isAvailable())
      GTEST_SKIP() << "this build has no rasteriser but OpenGL";
    m_wasSelected = TVectorRasterizer::isSelected();
    TVectorRasterizer::select(true);
  }
  void TearDown() override { TVectorRasterizer::select(m_wasSelected); }

  void load(const std::string &name) {
    m_scene.reset(new ToonzScene());
    m_scene->load(nexttoonz_test::fixturePath("scenes/" + name + ".tnz"));
  }

  void look(const ViewerPicture::Changes &changes, const std::string &what) {
    TRaster32P whole(kView);
    ASSERT_TRUE(ViewerPicture::draw(whole, m_scene.get(), m_row, m_options));
    if (m_tool)
      TVectorRasterizer::drawOnCanvas(whole, [&](TCanvas &canvas) {
        canvas.concat(
            TCanvasAffine::translation(0.5 * kView.lx, 0.5 * kView.ly));
        m_tool(canvas);
      });
    ASSERT_TRUE(
        m_kept.draw(kView, m_scene.get(), m_row, m_options, changes, m_tool));
    const TRaster32P picture = m_kept.picture();
    ASSERT_EQ(differing(whole, picture, TRect()), 0) << what;
    const TRect changed = m_kept.changed();
    if (m_before) {
      ASSERT_EQ(differing(m_before, picture, changed), 0) << what;
      if (changed.isEmpty())
        ASSERT_EQ(differing(m_before, picture, TRect()), 0) << what;
    }
    m_before = picture->clone();
    m_part   = changed.isEmpty() ? 0
                                 : double(changed.getLx()) * changed.getLy() /
                                       (kView.lx * kView.ly);
  }
};

}  // namespace

//-----------------------------------------------------------------------------

// The scenes there are: every frame, there and back, with things switched on
// and off around them.
TEST_F(Kept, EveryFrameOfTheScenes) {
  for (const char *name :
       {"vector_basic", "vector_styles", "raster_png_basic",
        "toonz_raster_basic", "stage_showcase", "plastic_basic", "subxsheet",
        "pegbar_hierarchy", "animated_palette_pli", "animated_palette_tlv",
        "texture_sequence_tlv"}) {
    load(name);
    m_row            = 0;
    m_options        = ViewerPicture::Options();
    m_options.view   = ViewerPicture::fitCamera(m_scene.get(), 0, kView, 0.9);
    const int frames = std::max(1, std::min(6, m_scene->getFrameCount()));
    for (int i = 0; i < 2 * frames; ++i) {
      m_row                = i < frames ? i : 2 * frames - 1 - i;
      m_options.colorCard  = i % 3 == 0;
      m_options.camera     = i % 4 != 1;
      m_options.fieldGuide = i % 5 == 4;
      // the second half of them with others shining through
      m_options.onionSkin.enable(i >= frames);
      m_options.onionSkin.setMos(-1, true);
      m_options.onionSkin.setMos(2, true);
      m_options.onionSkin.setFos(0, true);
      m_options.onionSkin.setFosOpacity(0, 0.6);
      m_options.onionSkin.setIsWholeScene(i % 2);
      m_options.column = i % 3;
      look(ViewerPicture::Changes(),
           std::string(name) + ", step " + std::to_string(i));
      if (HasFatalFailure()) return;
    }
    // the same again: nothing
    look(ViewerPicture::Changes(), name);
    EXPECT_EQ(m_part, 0) << name;
  }
}

// Whoever does the work: a view large enough for the work to be given out.
TEST_F(Kept, TheSamePixelsHoweverManyThreads) {
  const TDimension view(900, 600);
  for (const char *name :
       {"vector_basic", "vector_styles", "raster_png_basic",
        "toonz_raster_basic", "stage_showcase", "plastic_basic", "subxsheet",
        "pegbar_hierarchy", "texture_sequence_tlv"}) {
    load(name);
    for (double angle : {0.0, 25.0}) {
      m_options.view = TRotation(angle) *
                       ViewerPicture::fitCamera(m_scene.get(), 0, view, 0.9);
      TRaster32P one;
      for (int threads : {1, 2, 5, 8}) {
        TParallel::setThreadCount(threads);
        TRaster32P picture(view);
        const bool isDrawn =
            ViewerPicture::draw(picture, m_scene.get(), 0, m_options);
        TParallel::setThreadCount(0);
        ASSERT_TRUE(isDrawn) << name;
        if (!one) one = picture;
        EXPECT_EQ(differing(one, picture, TRect()), 0)
            << name << ", turned by " << angle << ", threads: " << threads;
      }
    }
  }
}

TEST_F(Kept, IsWholeIn3d) {
  load("stage_showcase");
  m_options.view = ViewerPicture::fitCamera(m_scene.get(), 0, kView, 0.9);
  look({}, "flat");
  m_options.in3d      = true;
  m_options.look.zoom = 0.4 * m_options.view.a11;
  look({}, "3D");
  m_options.look.phi = 20;
  look({}, "3D, turned");
  m_options.in3d = false;
  look({}, "flat again");
}

//-----------------------------------------------------------------------------
// A scene of every kind of column, drawn on at random

namespace {

class KeptAtRandom : public Kept, public ::testing::WithParamInterface<int> {
protected:
  SceneAtRandom m_random{m_scene, m_options};
  double real(double from, double to) { return m_random.real(from, to); }
  int whole(int below) { return m_random.whole(below); }
};

}  // namespace

TEST_P(KeptAtRandom, OneThingAfterTheOther) {
  m_random.m_random.seed(GetParam());
  load("vector_basic");
  m_random.make();
  const bool hasMarks = GetParam() >= 40;
  if (hasMarks) m_random.addFrames();
  look({}, "at first");
  // with room for what is below and above, for some of it, and for none
  const std::size_t one   = std::size_t(kView.lx) * kView.ly * 4;
  const std::size_t limit = one * (4 + GetParam() % 3 * 3);
  m_kept.setMemoryLimit(limit);

  double asked = 0, answered = 0;
  for (int step = 0; step < 60 && !HasFatalFailure(); ++step) {
    ViewerPicture::Changes changes;
    std::string what;
    int kind = 20;
    if (hasMarks && whole(2)) {
      what  = m_random.changeMarks();
      m_row = m_random.m_row;
    } else
      kind = m_random.change(step, changes, what);
    if (kind < 10 && !changes.where.isEmpty() && !changes.palette) asked += 1;
    what = "step " + std::to_string(step) + ", " + what;
    if (whole(3) == 0) {
      const TPixel32 c = m_random.colour();
      const TPointD at(real(-200, 200), real(-130, 130));
      const double size = real(3, 90);
      if (whole(4))
        m_tool = [=](TCanvas &canvas) {
          TCanvasPath path;
          path.moveTo(toCanvas(at));
          path.lineTo(toCanvas(at + TPointD(size, 0)));
          path.lineTo(toCanvas(at + TPointD(0, size)));
          TCanvasPaint paint(toCanvas(c));
          canvas.fillPath(path, TCanvasFillRule::NonZero, paint);
          paint.blend = TCanvasBlend::Contrast;
          canvas.strokePath(path, TCanvasPen(), paint);
        };
      else
        m_tool = nullptr;
    }
    look(changes, what);
    EXPECT_LE(m_kept.memory(), limit) << what;
    if (kind < 10 && !changes.where.isEmpty() && !changes.palette)
      answered += m_part;
  }
  if (hasMarks) return;  // the drawing is in other places as well
  // What a tool does somewhere is drawn somewhere: a stroke's or a patch's
  // rectangle, and where the tool's own drawing was.
  EXPECT_LT(answered / asked, 0.6);
}

INSTANTIATE_TEST_SUITE_P(, KeptAtRandom, ::testing::Range(0, 60));

//-----------------------------------------------------------------------------

// TRop::quickPut() of a rectangle, for all it draws from and any transform.
TEST(QuickPut, ARectangleIsThatOfTheWhole) {
  std::mt19937 random(7);
  const auto real = [&](double from, double to) {
    return from + (to - from) * (random() / 4294967296.0);
  };
  const TDimension size(70, 50), view(160, 120);
  TRaster32P full(size), behind(view);
  TRasterGR8P grey(size);
  TRasterCM32P inks(size);
  TPaletteP palette(new TPalette);
  while (palette->getStyleCount() < 6)
    palette->addStyle(TPixel32(random() % 256, random() % 256, random() % 256,
                               random() % 2 ? 255 : random() % 256));
  for (int y = 0; y < size.ly; ++y)
    for (int x = 0; x < size.lx; ++x) {
      full->pixels(y)[x] =
          premultiply(TPixel32(random() % 256, random() % 256, random() % 256,
                               random() % 3 ? random() % 256 : 255));
      grey->pixels(y)[x] = TPixelGR8(random() % 256);
      inks->pixels(y)[x] = TPixelCM32(random() % 6, random() % 6,
                                      random() % 3 ? random() % 256 : 255);
    }
  for (int y = 0; y < view.ly; ++y)
    for (int x = 0; x < view.lx; ++x)
      behind->pixels(y)[x] =
          TPixel32(random() % 256, random() % 256, random() % 256, 255);

  TRop::CmappedQuickputSettings settings;
  settings.m_globalColorScale = TPixel32(0, 0, 0, 200);
  settings.m_inkIndex         = 2;
  for (int i = 0; i < 3000; ++i) {
    TAffine aff = TTranslation(real(-60, 150), real(-60, 110));
    if (i % 3 == 0) aff = aff * TRotation(real(0, 360));
    aff = aff * TScale(real(0.2, 5) * (random() % 4 ? 1 : -1), real(0.2, 5));
    const TPixel32 scale =
        random() % 2 ? TPixel32::Black : TPixel32(random() % 256, 0, 0, 180);
    const int x = random() % view.lx, y = random() % view.ly;
    const TRect only(x, y, std::min<int>(x + random() % 60, view.lx - 1),
                     std::min<int>(y + random() % 60, view.ly - 1));
    const auto put = [&](const TRect *only) {
      const TRaster32P out = behind->clone();
      switch (i % 5) {
      case 0:
        TRop::quickPut(out, full, aff, scale, false, i % 2, false, false, only);
        break;
      case 1:
        TRop::quickPut(out, full, aff, scale, true, false, i % 2, false, only);
        break;
      case 2:
        TRop::quickPut(out, grey, aff, scale, false, false, false, false, only);
        break;
      case 3:
        TRop::quickPut(out, inks, palette, aff, scale, i % 2, only);
        break;
      default:
        TRop::quickPut(out, inks, palette, aff, settings, only);
      }
      return out;
    };
    const TRaster32P whole = put(nullptr), part = put(&only);
    for (int y = 0; y < view.ly; ++y)
      for (int x = 0; x < view.lx; ++x)
        ASSERT_EQ(part->pixels(y)[x], only.contains(TPoint(x, y))
                                          ? whole->pixels(y)[x]
                                          : behind->pixels(y)[x])
            << i << ": " << x << ", " << y;
  }
}
