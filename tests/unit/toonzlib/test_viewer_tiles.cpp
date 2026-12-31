// The picture in tiles (ViewerPicture::Tiles, section 8 of
// doc/nexttoonz_native_shell_tools.md): whatever is done to a scene and to
// the view, and whoever draws, a tile has the pixels that drawing it from
// scratch gives, bit for bit; and a frame that is being drawn is not
// disturbed by what happens to the scene meanwhile.

#include <gtest/gtest.h>

#include "viewer_scene_env.h"

#include "tcolorstyles.h"
#include "toonz/frozenframe.h"
#include "toonz/levelset.h"
#include "toonz/onionskinmask.h"
#include "toonz/stage.h"
#include "toonz/stageparts.h"
#include "toonz/stagevisitor.h"
#include "toonz/viewer/viewertiles.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <map>
#include <mutex>
#include <random>
#include <set>
#include <thread>

using ViewerPicture::Gesture;
using ViewerPicture::Tiles;

namespace {

const int kTile = Tiles::c_size;

bool isSame(const TRaster32P &a, const TRaster32P &b) {
  for (int y = 0; y < a->getLy(); ++y)
    if (std::memcmp(a->pixels(y), b->pixels(y), a->getLx() * sizeof(TPixel32)))
      return false;
  return true;
}

int differing(const TRaster32P &a, const TRaster32P &b) {
  int n = 0;
  for (int y = 0; y < a->getLy(); ++y)
    for (int x = 0; x < a->getLx(); ++x)
      n += a->pixels(y)[x] != b->pixels(y)[x];
  return n;
}

// Instead of the graphics card
class Store final : public ViewerPicture::TileStore {
  std::mutex m_mutex;
  std::map<int, TRaster32P> m_tiles;
  std::set<int> m_dropped;

public:
  std::atomic<int> made{0}, changed{0};
  std::atomic<int> delay{0};  // of make(), in milliseconds

  void make(int id, const TRaster32P &pixels) override {
    if (delay) std::this_thread::sleep_for(std::chrono::milliseconds(delay));
    ++made;
    std::lock_guard<std::mutex> lock(m_mutex);
    EXPECT_FALSE(m_tiles.count(id) || m_dropped.count(id)) << id;
    m_tiles[id] = pixels->clone();
  }
  void change(int id, const TRect &where, const TRaster32P &pixels) override {
    ++changed;
    std::lock_guard<std::mutex> lock(m_mutex);
    ASSERT_TRUE(m_tiles.count(id));
    m_tiles[id]->copy(pixels->extract(where.x0, where.y0, where.x1, where.y1),
                      where.getP00());
  }
  void drop(int id) override {
    std::lock_guard<std::mutex> lock(m_mutex);
    EXPECT_EQ(m_tiles.erase(id), 1u) << id;
    m_dropped.insert(id);
  }
  TRaster32P tile(int id) {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_tiles.count(id) ? m_tiles[id] : TRaster32P();
  }
  std::size_t count() {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_tiles.size();
  }
};

class TilesTest : public ::testing::Test {
protected:
  bool m_wasSelected = false;
  std::unique_ptr<ToonzScene> m_scene;
  ViewerPicture::Options m_options;
  TDimension m_view = TDimension(900, 700);
  int m_row         = 0;
  Store m_store;
  std::atomic<int> m_told{0};
  Tiles m_tiles{m_store, [this] { ++m_told; }};

  void SetUp() override {
    if (!TVectorRasterizer::isAvailable())
      GTEST_SKIP() << "this build has no rasteriser but OpenGL";
    m_wasSelected = TVectorRasterizer::isSelected();
    TVectorRasterizer::select(true);
  }
  void TearDown() override {
    m_tiles.clear();
    EXPECT_EQ(m_store.count(), 0u);
    TParallel::setThreadCount(0);
    TVectorRasterizer::select(m_wasSelected);
  }

  void load(const std::string &name) {
    m_scene.reset(new ToonzScene());
    m_scene->load(nexttoonz_test::fixturePath("scenes/" + name + ".tnz"));
  }
  void fit(double part = 0.9) {
    m_options.view = ViewerPicture::fitCamera(m_scene.get(), 0, m_view, part);
  }

  bool draw(Tiles::What what,
            const ViewerPicture::Changes &changes = ViewerPicture::Changes(),
            bool isMoving                         = false) {
    return m_tiles.draw(m_view, m_scene.get(), m_row, m_options, what, changes,
                        isMoving);
  }

  // What is shown, as the graphics card puts it together; \p missing: how
  // many pixels no tile covers
  TRaster32P shown(int *missing = nullptr) {
    TRaster32P picture(m_view);
    picture->fill(TPixel32(1, 2, 3, 4));
    for (const Tiles::Place &place : m_tiles.places()) {
      EXPECT_TRUE(place.isMoved);
      const TRaster32P tile = m_store.tile(place.id);
      if (!tile) {
        ADD_FAILURE() << "shown, and not there: " << place.id;
        continue;
      }
      picture->copy(tile, TPoint(tround(place.aff.a13), tround(place.aff.a23)));
    }
    if (missing) {
      *missing = 0;
      for (int y = 0; y < m_view.ly; ++y)
        for (int x = 0; x < m_view.lx; ++x)
          *missing += picture->pixels(y)[x] == TPixel32(1, 2, 3, 4);
    }
    return picture;
  }

  // How many pixels of the view no tile covers, and how many only one of the
  // overview does; and those are, each of them, what drawing the scene at
  // that scale gives.
  std::pair<int, int> exposed(const std::string &what) {
    std::vector<int> by(m_view.lx * m_view.ly);
    bool isOver = false;
    for (const Tiles::Place &place : m_tiles.places()) {
      if (!place.isOverview) isOver = true;
      EXPECT_FALSE(isOver && place.isOverview) << what << ": on top";
      const TRectD box = place.aff * TRectD(0, 0, kTile, kTile);
      for (int y = std::max(0, tceil(box.y0 - 0.5));
           y < std::min(m_view.ly, tceil(box.y1 - 0.5)); ++y)
        for (int x = std::max(0, tceil(box.x0 - 0.5));
             x < std::min(m_view.lx, tceil(box.x1 - 0.5)); ++x)
          by[y * m_view.lx + x] = place.isOverview ? 1 : 2;
      if (!place.isOverview) continue;
      // in its place: a point of the scene is where it is in the view
      const TAffine a =
          (place.aff * TTranslation(place.origin) * place.view).inv() *
          TTranslation(0.5 * m_view.lx, 0.5 * m_view.ly) * m_options.view;
      EXPECT_TRUE(a.isIdentity(1e-6)) << what;
      ViewerPicture::Options options = m_options;
      options.isPart                 = true;
      options.view                   = place.view;
      options.origin                 = place.origin;
      options.camera = options.safeAreas = options.fieldGuide = false;
      TRaster32P whole(kTile, kTile);
      EXPECT_TRUE(ViewerPicture::draw(whole, m_scene.get(), m_row, options));
      EXPECT_EQ(differing(whole, m_store.tile(place.id)), 0) << what;
    }
    return {(int)std::count(by.begin(), by.end(), 0),
            (int)std::count(by.begin(), by.end(), 1)};
  }

  // Every tile that is shown from scratch: with an origin of its own, as a
  // picture of that size.
  void check(const std::string &what) {
    int missing = 0;
    shown(&missing);
    ASSERT_EQ(missing, 0) << what;
    for (const Tiles::Place &place : m_tiles.places()) {
      ASSERT_FALSE(place.isOverview) << what;
      ViewerPicture::Options options = m_options;
      const TPointD corner(place.aff.a13, place.aff.a23);
      options.isPart = true;
      options.view   = place.view;
      options.origin = place.origin;
      // that is this view, moved
      const TAffine a =
          (TTranslation(corner + place.origin) * place.view).inv() *
          TTranslation(0.5 * m_view.lx, 0.5 * m_view.ly) * m_options.view;
      ASSERT_TRUE(a.isIdentity(1e-6)) << what;
      TRaster32P whole(kTile, kTile);
      ASSERT_TRUE(ViewerPicture::draw(whole, m_scene.get(), m_row, options));
      const int n = differing(whole, m_store.tile(place.id));
      ASSERT_EQ(n, 0) << what << ", the tile at " << corner.x << ", "
                      << corner.y;
    }
  }
};

}  // namespace

//-----------------------------------------------------------------------------

TEST_F(TilesTest, EveryFrameOfTheScenes) {
  for (const char *name :
       {"vector_basic", "vector_styles", "raster_png_basic",
        "toonz_raster_basic", "stage_showcase", "plastic_basic", "subxsheet",
        "pegbar_hierarchy", "animated_palette_pli", "animated_palette_tlv",
        "texture_sequence_tlv"}) {
    load(name);
    m_options = ViewerPicture::Options();
    fit();
    const int frames = std::max(1, std::min(4, m_scene->getFrameCount()));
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
      ASSERT_TRUE(draw(Tiles::All));
      m_tiles.finish();
      check(std::string(name) + ", step " + std::to_string(i));
      if (HasFatalFailure()) return;
    }
    // the same again: nothing
    const int made = m_store.made, changed = m_store.changed;
    m_tiles.finish(true);
    const int around = m_store.made;
    draw(Tiles::All);
    m_tiles.finish(true);
    EXPECT_GE(around, made);
    EXPECT_EQ(m_store.made, around) << name;
    EXPECT_EQ(m_store.changed, changed) << name;
  }
}

TEST_F(TilesTest, APanDrawsOnlyWhatComesIntoView) {
  load("stage_showcase");
  fit();
  ASSERT_TRUE(draw(Tiles::All));
  m_tiles.finish(true);
  const int before = m_store.made;
  for (int i = 0; i < 40; ++i) {
    m_options.view = TTranslation(37, i % 2 ? 11 : -13) * m_options.view;
    ASSERT_TRUE(draw(Tiles::View));
    m_tiles.finish(true);
    int missing;
    shown(&missing);
    ASSERT_EQ(missing, 0) << i;
  }
  check("after all of them");
  // 1480 pixels: three columns of five tiles, or one more
  EXPECT_LE(m_store.made - before, 4 * 6);
  EXPECT_EQ(m_store.changed, 0);
  // and back, half of a pixel off: other tiles
  m_options.view = TTranslation(-740.5, 0) * m_options.view;
  ASSERT_TRUE(draw(Tiles::View));
  m_tiles.finish();
  check("half of a pixel off");
}

//-----------------------------------------------------------------------------

class TilesAtRandom : public TilesTest,
                      public ::testing::WithParamInterface<int> {
protected:
  SceneAtRandom m_random{m_scene, m_options};
};

// One thing after the other, often before the last is on screen; now and
// then it waits, and looks at every pixel.
TEST_P(TilesAtRandom, OneThingAfterTheOther) {
  const int seed = GetParam();
  m_random.m_random.seed(1000 + seed);
  const int threads[] = {1, 2, 5, 8};
  TParallel::setThreadCount(threads[seed % 4]);
  m_tiles.setGesture(Gesture(seed % 3));
  load("vector_basic");
  m_random.make();
  const bool hasMarks = seed >= 24;
  if (hasMarks) m_random.addFrames();
  ASSERT_TRUE(draw(Tiles::All));
  bool isMoving = false;
  for (int step = 0; step < 60; ++step) {
    ViewerPicture::Changes changes;
    std::string what;
    Tiles::What asked = Tiles::Some;
    if (m_random.whole(3) == 0) {
      asked = Tiles::View;
      if (m_random.whole(3)) {
        const TPoint by(m_random.whole(400) - 200, m_random.whole(300) - 150);
        m_options.view = TTranslation(by.x, by.y) * m_options.view;
        what           = "pan";
      } else {
        const double factor = m_random.real(0.8, 1.25);
        m_options.view      = TScale(factor) * m_options.view;
        isMoving            = m_random.whole(2);
        what                = "zoom";
      }
    } else if (hasMarks && m_random.whole(3)) {
      what  = m_random.changeMarks();
      m_row = m_random.m_row;
      asked = Tiles::All;
    } else {
      const int kind = m_random.change(step, changes, what);
      if (!changes.image && !changes.palette) asked = Tiles::All;
      if (kind == 16) isMoving = false;
    }
    if (m_random.whole(10) == 0) {
      m_view = TDimension(700 + m_random.whole(300), 500 + m_random.whole(300));
      what += ", another size";
    }
    ASSERT_TRUE(draw(asked, changes, isMoving)) << what;
    if (m_random.whole(4) == 0) m_tiles.doIdleWork();
    if (m_random.whole(3)) continue;
    // The scene is not to change without a word, so all that has been said
    // by now is on screen when it is done.
    m_tiles.finish(m_random.whole(2));
    EXPECT_FALSE(m_tiles.isBusy());
    isMoving = false;
    check("step " + std::to_string(step) + ", " + what);
    if (HasFatalFailure()) return;
    const TRect part(m_random.whole(300), m_random.whole(300), 420, 390);
    const TRaster32P now = shown(), read = m_tiles.read(part);
    ASSERT_EQ(differing(now->extract(part.x0, part.y0, part.x1, part.y1), read),
              0)
        << what;
    if (m_random.whole(2)) continue;
    // the overview, from far away, as far as there is one that is right, or
    // all of it; and back, as if nothing had been
    const bool isAll = m_random.whole(2);
    if (isAll) {
      m_tiles.finish(true);
      m_tiles.doIdleWork(true);
      EXPECT_FALSE(m_tiles.hasIdleWork() && m_tiles.slowColumns().empty());
    }
    const TAffine view = m_options.view;
    m_store.delay      = 5;
    m_options.view =
        TTranslation(0.8 * m_view.lx, -0.7 * m_view.ly) * m_options.view;
    ASSERT_TRUE(draw(Tiles::View));
    const auto bare = exposed("far from step " + std::to_string(step));
    if (isAll && !m_tiles.places().empty()) EXPECT_EQ(bare.first, 0);
    m_store.delay  = 0;
    m_options.view = view;
    ASSERT_TRUE(draw(Tiles::View));
    if (HasFailure()) return;
  }
}

INSTANTIATE_TEST_SUITE_P(, TilesAtRandom, ::testing::Range(0, 40));

//-----------------------------------------------------------------------------

// The colours of every style there is, dragged and then something else
// happens: what is noted of the outlines is late by then
TEST_F(TilesTest, TheColoursOfEveryStyle) {
  std::mt19937 random(11);
  const auto whole = [&](int below) { return int(random() % below); };
  for (const char *name : {"vector_styles", "stage_showcase",
                           "animated_palette_pli", "animated_palette_tlv"}) {
    SCOPED_TRACE(name);
    load(name);
    fit();
    m_row = m_scene->getFrameCount() / 2;
    ASSERT_TRUE(draw(Tiles::All));
    m_tiles.finish();
    std::vector<TXshSimpleLevel *> levels;
    TLevelSet *all = m_scene->getLevelSet();
    for (int i = 0; i < all->getLevelCount(); ++i)
      if (TXshSimpleLevel *sl = all->getLevel(i)->getSimpleLevel())
        if (sl->getPalette()) levels.push_back(sl);
    ASSERT_FALSE(levels.empty());
    int changed = 0, dragged = 0;
    for (TXshSimpleLevel *sl : levels) {
      TPalette *palette = sl->getPalette();
      for (int s = 1; s < palette->getStyleCount(); ++s) {
        const TColorStyleP first = palette->getStyle(s)->clone();
        const auto dragTo        = [&](int param, const TPixel32 &colour) {
          TColorStyle *style = palette->getStyle(s)->clone();
          if (param < style->getColorParamCount())
            style->setColorParamValue(param, colour);
          palette->setStyle(s, style);
          ViewerPicture::Changes changes;
          changes.palette = palette;
          return draw(Tiles::Some, changes);
        };
        const int params = std::max(1, first->getColorParamCount());
        const int param  = whole(params);
        for (int i = 0; i < 3; ++i, ++dragged) {
          const int before = m_store.changed + m_store.made;
          ASSERT_TRUE(dragTo(param, TPixel32(whole(256), whole(256), whole(256),
                                             i == 1 ? whole(256) : 255)));
          m_tiles.finish();
          changed += m_store.changed + m_store.made != before;
          check("style " + std::to_string(s) + ", step " + std::to_string(i));
          if (HasFatalFailure()) return;
        }
        // another number of the style, or back to what it was: as an undo
        TColorStyle *style = palette->getStyle(s)->clone();
        ViewerPicture::Changes changes;
        const int kind = whole(4);
        if (kind == 0 && style->getParamCount() > 0 &&
            style->getParamType(0) == TColorStyle::DOUBLE) {
          double min, max;
          style->getParamRange(0, min, max);
          style->setParamValue(0, 0.5 * (min + max));
          palette->setStyle(s, style);
          changes.palette = palette;
        } else {
          delete style;
          palette->setStyle(s, first->clone());
          if (kind == 1) changes.palette = palette;
          if (kind == 2)
            changes.image = sl->getFrame(sl->getFirstFid(), false).getPointer();
          if (kind == 2) changes.palette = palette;
        }
        ASSERT_TRUE(draw(changes.palette ? Tiles::Some : Tiles::All, changes));
        m_tiles.finish();
        check("style " + std::to_string(s) + ", then " + std::to_string(kind));
        if (HasFatalFailure()) return;
      }
    }
    EXPECT_GT(changed, 0);
    m_tiles.clear();
  }
}

//-----------------------------------------------------------------------------

class TilesDragged : public TilesAtRandom {};

// The same column again and again, as when a selection is dragged: tiles go on
// from what is below it. Now and then something else happens, below it too.
TEST_P(TilesDragged, WhatIsBelowIsKept) {
  const int seed = GetParam();
  m_random.m_random.seed(3000 + seed);
  const int threads[] = {1, 2, 5, 8};
  TParallel::setThreadCount(threads[seed % 4]);
  load("vector_basic");
  m_random.make();
  const std::size_t tile = std::size_t(kTile) * kTile * 4;
  if (seed % 3 == 2)  // as much as the threads need, and a little
    m_tiles.setLimits(std::size_t(288) << 20,
                      (std::max(1, TParallel::threadCount() - 1) +
                       2 * TParallel::threadCount()) *
                              3 * tile +
                          24 * tile);
  ASSERT_TRUE(draw(Tiles::All));
  m_tiles.finish(true);
  std::size_t least = m_tiles.copyBytes(), most = least;
  int column = 1 + m_random.whole(int(m_random.m_levels.size()) - 1);
  for (int step = 0; step < 50; ++step) {
    ViewerPicture::Changes changes;
    std::string what  = "column " + std::to_string(column);
    Tiles::What asked = Tiles::Some;
    const int kind    = m_random.whole(24);
    if (kind == 0) {
      const TPoint by(m_random.whole(900) - 450, m_random.whole(700) - 350);
      m_options.view = TTranslation(by.x, by.y) * m_options.view;
      asked          = Tiles::View;
      what           = "pan";
    } else if (kind == 1) {
      m_options.view = TScale(m_random.real(0.8, 1.25)) * m_options.view;
      asked          = Tiles::View;
      what           = "zoom";
    } else if (kind == 2) {
      m_random.paint(m_random.whole(std::max(1, column)));
      asked = Tiles::All;
      what  = "one below";
    } else if (kind == 3) {
      m_random.change(1, changes, what);
      if (!changes.image && !changes.palette) asked = Tiles::All;
    } else if (kind == 4) {
      column = m_random.whole(int(m_random.m_levels.size()));
      continue;
    } else {
      for (int i = 0; i < 6; ++i) m_random.paint(column);
      changes.image =
          m_random.m_levels[column]->getFrame(TFrameId(1), false).getPointer();
    }
    ASSERT_TRUE(draw(asked, changes)) << what;
    if (m_random.whole(3) == 0) {
      most = std::max(most, m_tiles.copyBytes());
      continue;
    }
    m_tiles.finish(m_random.whole(3) == 0);
    most = std::max(most, m_tiles.copyBytes());
    check("step " + std::to_string(step) + ", " + what);
    if (HasFatalFailure()) return;
    if (m_random.whole(12) == 0) m_tiles.doIdleWork();
  }
  EXPECT_GT(most, least + 2 * tile);  // it was
  m_tiles.finish(true);
  m_tiles.doIdleWork(true);
  EXPECT_FALSE(m_tiles.hasIdleWork());
}

// Out of sight nothing is compared: what was kept there is not used again.
TEST_P(TilesDragged, NothingIsKeptFromFarAway) {
  if (GetParam() > 3) return;
  m_random.m_random.seed(4000 + GetParam());
  load("vector_basic");
  m_random.make();
  const auto dragged = [&] {
    for (int k = 0; k < 4; ++k) {
      for (int i = 0; i < 9; ++i) m_random.paint(6);
      ViewerPicture::Changes changes;
      changes.image =
          m_random.m_levels[6]->getFrame(TFrameId(1), false).getPointer();
      draw(Tiles::Some, changes);
      m_tiles.finish();
    }
  };
  draw(Tiles::All);
  dragged();
  const TAffine view = m_options.view;
  m_options.view     = TTranslation(9000, 0) * view;
  draw(Tiles::View);
  m_tiles.finish();
  for (int i = 0; i < 60; ++i) m_random.paint(m_random.whole(6));
  draw(Tiles::All);
  m_tiles.finish();
  m_options.view = view;
  draw(Tiles::View);
  m_tiles.finish();
  check("back again");
  dragged();
  check("and dragged");
}

INSTANTIATE_TEST_SUITE_P(, TilesDragged, ::testing::Range(0, 24));

//-----------------------------------------------------------------------------
// The frame that is being drawn

class FrozenAtRandom : public TilesAtRandom {};

// Threads draw one frame again and again while everything that can be done to
// a scene is done to it: they always get the same pixels. (With the thread
// sanitizer: and nothing of the scene is read.)
TEST_P(FrozenAtRandom, IsNotDisturbedByWhatHappensToTheScene) {
  m_random.m_random.seed(2000 + GetParam());
  load(GetParam() % 3 ? "vector_basic" : "plastic_basic");
  if (GetParam() % 3)
    m_random.make();
  else
    fit(0.7);
  const bool hasMarks = GetParam() >= 9;
  if (hasMarks) {
    if (GetParam() % 3) m_random.addFrames();
    m_options.onionSkin.enable(true);
    m_options.onionSkin.setIsWholeScene(true);
    for (int by : {-2, -1, 1}) m_options.onionSkin.setMos(by, true);
    m_row = 2;
  }

  const TCanvasIRect area(0, 0, 1024, 1024);
  Stage::RasterCopies copies;
  const auto visit = [&](std::function<void(Stage::RasterPainter &)> setUp) {
    ImagePainter::VisualSettings vs = ToonzScene::getFrameVisualSettings();
    vs.m_forSceneIcon               = false;
    Stage::RasterPainter painter(TDimension(1024, 1024), m_options.view,
                                 TRect(0, 0, 1023, 1023), vs, false);
    painter.setTarget(TRaster32P(1, 1));
    painter.setDrawWhatItCan(true);
    setUp(painter);
    Stage::VisitArgs args;
    args.m_scene = m_scene.get();
    args.m_xsh   = m_scene->getXsheet();
    args.m_row   = m_row;
    args.m_osm   = &m_options.onionSkin;
    Stage::visit(painter, args);
    painter.flushRasterImages();
  };
  const auto freeze = [&] {
    Stage::FrameParts parts;
    visit([&](Stage::RasterPainter &p) { p.setParts(&parts); });
    const auto frame = std::make_shared<Stage::FrozenFrame>(
        area, TPointD(512, 512), &copies, &parts);
    copies.begin();
    visit([&](Stage::RasterPainter &p) { p.setFrozen(frame.get()); });
    copies.end();
    EXPECT_FALSE(frame->isShared());
    return frame;
  };
  const auto drawn = [&](const Stage::FrozenFrame &frame, int tile,
                         Stage::FrozenFrame::Scratch &scratch) {
    TRaster32P ras(kTile, kTile);
    ras->fill(TPixel32(90, 100, 110));
    frame.draw(ras, TPoint(tile % 2 * kTile, tile / 2 * kTile),
               ras->getBounds(), scratch);
    return ras;
  };

  for (int round = 0; round < 3; ++round) {
    const auto frame = freeze();
    std::vector<TRaster32P> before;
    Stage::FrozenFrame::Scratch scratch;
    for (int i = 0; i < 4; ++i) before.push_back(drawn(*frame, i, scratch));

    std::atomic<bool> isOver{false};
    std::atomic<int> wrong{0}, count{0};
    std::vector<std::thread> threads;
    for (int t = 0; t < 3; ++t)
      threads.emplace_back([&, t] {
        TParallel::workAlone();
        Stage::FrozenFrame::Scratch mine;
        for (int i = t; !isOver || i < t + 4; ++i, ++count)
          if (!isSame(before[i % 4], drawn(*frame, i % 4, mine))) ++wrong;
      });
    std::vector<std::shared_ptr<Stage::FrozenFrame>> others;
    if (m_random.m_levels.empty()) {
      // the deformed drawing: its frames, one after the other
      for (int i = 0; i < 12; ++i) {
        m_row = i % std::max(1, m_scene->getFrameCount());
        others.push_back(freeze());
      }
      m_row = hasMarks ? 2 : 0;
    } else
      for (int step = 0; step < 40; ++step) {
        ViewerPicture::Changes changes;
        std::string what;
        if (hasMarks && step % 3 == 0) {
          m_random.changeMarks();
          m_row = m_random.m_row;
        } else
          m_random.change(step, changes, what);
        // the same copies are taken for others at the same time
        if (step % 8 == 0) others.push_back(freeze());
        if (others.size() > 2) others.erase(others.begin());
      }
    isOver = true;
    for (std::thread &thread : threads) thread.join();
    EXPECT_EQ(wrong, 0) << "of " << count;
  }
  copies.clear();
  EXPECT_EQ(copies.bytes(), 0u);
}

INSTANTIATE_TEST_SUITE_P(, FrozenAtRandom, ::testing::Range(0, 15));

//-----------------------------------------------------------------------------

// What is waiting to be drawn when nobody wants it any more
TEST_F(TilesTest, LetsGoOfWhatIsBeingDrawn) {
  load("stage_showcase");
  fit();
  m_store.delay = 3;
  TParallel::setThreadCount(3);
  for (int i = 0; i < 12; ++i) {
    m_options.view =
        TScale(i % 2 ? 1.3 : 0.7) * m_options.view;  // another view
    m_row = i % 3;                                   // and frame
    ASSERT_TRUE(draw(Tiles::All));
    if (i % 4 == 3) {  // another scene, the old one is gone
      std::unique_ptr<ToonzScene> old = std::move(m_scene);
      load(i % 8 == 3 ? "raster_png_basic" : "toonz_raster_basic");
      ASSERT_TRUE(draw(Tiles::All));
      old.reset();
    }
    if (i % 5 == 4) m_tiles.clear();  // the window is closed
  }
  ASSERT_TRUE(draw(Tiles::All));
  m_tiles.finish();
  check("the last one");
  // and one that is destroyed in the middle of it
  Store store;
  store.delay = 3;
  {
    Tiles tiles(store, nullptr);
    ASSERT_TRUE(tiles.draw(m_view, m_scene.get(), 0, m_options, Tiles::All));
  }
  EXPECT_EQ(store.count(), 0u);
  EXPECT_EQ(m_tiles.isBusy(), false);
}

// What is shown while the view is zoomed, and until the next one is there
TEST_F(TilesTest, WhatIsShownWhileTheViewIsZoomed) {
  load("stage_showcase");
  TParallel::setThreadCount(2);  // one draws, one tile after the other
  for (Gesture gesture : {Gesture::Sharpen, Gesture::Together, Gesture::Hold}) {
    m_tiles.clear();
    m_tiles.setGesture(gesture);
    fit();
    ASSERT_TRUE(draw(Tiles::All));
    m_tiles.finish();
    const TAffine before = m_options.view;
    m_store.delay        = 20;
    m_options.view       = TScale(1.5) * before;
    ASSERT_TRUE(draw(Tiles::View, {}, true));
    ASSERT_FALSE(m_tiles.places().empty());
    for (const Tiles::Place &place : m_tiles.places()) {
      EXPECT_EQ(place.isMoved, gesture == Gesture::Hold);
      EXPECT_NEAR(place.aff.a11, gesture == Gesture::Hold ? 1 : 1.5, 1e-9);
    }
    EXPECT_EQ(m_tiles.shownView(),
              gesture == Gesture::Hold ? before : m_options.view);
    // it stops
    ASSERT_TRUE(draw(Tiles::View));
    EXPECT_TRUE(m_tiles.isBusy());
    bool isMixed = false;
    while (m_tiles.isBusy()) {
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
      ASSERT_TRUE(draw(Tiles::View));
      int moved = 0;
      for (const Tiles::Place &place : m_tiles.places()) moved += place.isMoved;
      isMixed |= moved && moved < (int)m_tiles.places().size();
    }
    EXPECT_EQ(isMixed, gesture == Gesture::Sharpen);
    m_store.delay = 0;
    check("when it has stopped");
  }
}

// Another frame comes all at once, however the view changes with it.
TEST_F(TilesTest, TheOverviewIsShownWhereThereIsNothingElse) {
  for (const char *name :
       {"vector_basic", "vector_styles", "raster_png_basic",
        "toonz_raster_basic", "stage_showcase", "plastic_basic", "subxsheet"}) {
    load(name);
    m_row = 0;
    fit();
    ASSERT_TRUE(draw(Tiles::All));
    EXPECT_FALSE(m_tiles.hasIdleWork());  // there is something to do
    m_tiles.finish(true);
    EXPECT_TRUE(m_tiles.hasIdleWork());
    m_tiles.doIdleWork(true);
    EXPECT_FALSE(m_tiles.hasIdleWork());
    const auto none = std::make_pair(0, 0);
    draw(Tiles::View);
    EXPECT_EQ(exposed(name), none);
    check(name);

    // a pan: nothing that is new is there yet
    const TAffine view = m_options.view;
    m_store.delay      = 20;
    m_options.view     = TTranslation(m_view.lx, -m_view.ly) * view;
    draw(Tiles::View);
    auto now = exposed(std::string(name) + ", far away");
    EXPECT_EQ(now.first, 0);
    EXPECT_GT(now.second, m_view.lx * m_view.ly / 4);
    m_tiles.finish();
    check(std::string(name) + ", far away");

    // zoomed out, and turned
    m_options.view = view;
    draw(Tiles::View);
    m_tiles.finish(true);
    m_options.view = TScale(0.4) * TRotation(10) * view;
    draw(Tiles::View, ViewerPicture::Changes(), true);
    now = exposed(std::string(name) + ", smaller");
    EXPECT_EQ(now.first, 0);
    EXPECT_GT(now.second, 0);
    m_options.view = view;
    draw(Tiles::View);
    m_tiles.finish(true);
    m_tiles.doIdleWork(true);

    // another frame: the old one is not to be seen any more
    m_row          = 1;
    m_options.view = TTranslation(m_view.lx, 0) * view;
    draw(Tiles::All);
    for (const Tiles::Place &place : m_tiles.places())
      EXPECT_FALSE(place.isOverview) << name;
    // nor when it is there, and the view is moved at once
    m_store.delay = 0;
    m_tiles.finish();
    m_store.delay  = 20;
    m_options.view = TTranslation(0, 2 * m_view.ly) * m_options.view;
    draw(Tiles::View);
    exposed(std::string(name) + ", another frame at once");
    m_options.view = TTranslation(0, -2 * m_view.ly) * m_options.view;
    draw(Tiles::View);
    m_store.delay = 0;
    m_tiles.finish(true);
    m_tiles.doIdleWork(true);
    m_store.delay  = 20;
    m_options.view = TTranslation(-m_view.lx, 0) * m_options.view;
    draw(Tiles::View);
    EXPECT_EQ(exposed(std::string(name) + ", another frame").first, 0);
    m_store.delay = 0;
    m_tiles.clear();
    if (HasFailure()) return;
  }
}

// In a wide view it goes farther than what is compared at each change.
TEST_F(TilesTest, TheOverviewIsNotOfAnotherFrame) {
  load("stage_showcase");
  m_view = TDimension(4000, 300);
  m_tiles.setLimits(std::size_t(600) << 20, std::size_t(256) << 20);
  int old = 0;
  for (double x : {-1.0, 0.0, 1.0}) {
    m_row = 0;
    m_options.view =
        TTranslation(4000 * x, 0) *
        ViewerPicture::fitCamera(m_scene.get(), 0, TDimension(4000, 3000), 0.9);
    ASSERT_TRUE(draw(Tiles::All));
    m_tiles.finish(true);
    m_tiles.doIdleWork(true);
    m_row = 5;
    ASSERT_TRUE(draw(Tiles::All));
    m_tiles.finish();
    m_store.delay = 20;
    for (int i = 0; i < 2; ++i) {
      m_options.view = TTranslation(i ? 7600 : -3800, 0) * m_options.view;
      draw(Tiles::View);
      exposed("from " + std::to_string(x));
      for (const Tiles::Place &place : m_tiles.places())
        old += place.isOverview;
    }
    m_store.delay = 0;
  }
  EXPECT_EQ(old, 0);
}

TEST_F(TilesTest, TheOverviewDrawsOnlyWhatHasChanged) {
  load("stage_showcase");
  fit();
  ASSERT_TRUE(draw(Tiles::All));
  m_tiles.finish(true);
  m_tiles.doIdleWork(true);
  const int before = m_store.made;
  draw(Tiles::All);  // and nothing has
  EXPECT_TRUE(m_tiles.hasIdleWork());
  m_tiles.doIdleWork(true);
  EXPECT_EQ(m_store.made, before);
  // a short pan: it reaches far enough
  m_options.view = TTranslation(100, 50) * m_options.view;
  draw(Tiles::View);
  m_tiles.finish(true);
  EXPECT_FALSE(m_tiles.hasIdleWork());
  // it is in the limit, and smaller when that is small
  const std::size_t tile = std::size_t(kTile) * kTile * 4;
  for (int most : {288, 60, 20}) {
    m_tiles.clear();
    m_tiles.setLimits(most * tile, std::size_t(256) << 20);
    ASSERT_TRUE(draw(Tiles::All));
    m_tiles.finish(true);
    const std::size_t without = m_tiles.tileBytes();
    m_tiles.doIdleWork(true);
    EXPECT_EQ(m_tiles.tileBytes(), m_store.count() * tile);
    EXPECT_LE(m_tiles.tileBytes(), std::max(without, most * tile));
    EXPECT_LE(m_tiles.tileBytes() - without, most * tile / 6);
    draw(Tiles::All);
    m_tiles.finish(true);
    EXPECT_LE(m_tiles.tileBytes(), std::max(without, most * tile)) << most;
  }
}

TEST_F(TilesTest, AnotherFrameIsNotShownInPieces) {
  load("stage_showcase");
  fit();
  ASSERT_TRUE(draw(Tiles::All));
  m_tiles.finish();
  const TRaster32P before = shown();
  m_store.delay           = 10;
  m_row                   = 2;
  m_options.background    = TPixel32(10, 20, 30);
  ASSERT_TRUE(draw(Tiles::All));
  int waited = 0;
  for (; m_tiles.isBusy(); ++waited) {
    ASSERT_EQ(differing(before, shown()), 0);
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    ASSERT_TRUE(draw(Tiles::View));
  }
  EXPECT_GT(waited, 0);
  check("the other frame");
}

// A small change is drawn before draw() returns, but not where so many layers
// are on top of each other that it takes long.
TEST_F(TilesTest, ASmallChangeUnderManyLayersIsNotDrawnAtOnce) {
  load("vector_basic");
  TXsheet *xsh = m_scene->getXsheet();
  while (xsh->getColumnCount()) xsh->removeColumn(0);
  TXshSimpleLevel *level =
      m_scene->createNewLevel(PLI_XSHLEVEL, L"spot")->getSimpleLevel();
  for (int f = 1; f <= 2; ++f) {
    std::vector<TThickPoint> points;
    for (int i = 0; i < 5; ++i)
      points.push_back(TThickPoint(5 * i, i % 2 ? 4 * f : 0, 2));
    TVectorImageP image(new TVectorImage);
    image->setPalette(level->getPalette());
    image->addStroke(new TStroke(points));
    level->setFrame(TFrameId(f), image);
  }
  const auto addLayers = [&](int count) {
    for (int c = xsh->getColumnCount(); c < count; ++c)
      for (int row = 0; row < 2; ++row)
        xsh->setCell(row, c, TXshCell(level, TFrameId(1 + row)));
  };
  m_options.colorCard = m_options.table = true;

  addLayers(3);
  ASSERT_TRUE(draw(Tiles::All));
  m_tiles.finish(true);
  int changed = m_store.changed, made = m_store.made;
  m_row = 1;
  ASSERT_TRUE(draw(Tiles::All));
  EXPECT_FALSE(m_tiles.isBusy());
  EXPECT_GT(m_store.changed, changed);
  EXPECT_EQ(m_store.made, made);
  check("three layers");

  addLayers(80);
  ASSERT_TRUE(draw(Tiles::All));
  m_tiles.finish(true);
  const TRaster32P before = shown();
  m_store.delay           = 5;
  changed = m_store.changed, made = m_store.made;
  m_row = 0;
  ASSERT_TRUE(draw(Tiles::All));
  EXPECT_TRUE(m_tiles.isBusy());
  EXPECT_EQ(differing(before, shown()), 0);  // all at once, when it is there
  m_tiles.finish(true);
  EXPECT_EQ(m_store.changed, changed);
  // and no more tiles than the spot is in: the four in the middle at most
  EXPECT_GT(m_store.made, made);
  EXPECT_LE(m_store.made, made + 4);
  check("eighty layers");

  // but what a tool works on follows it
  changed             = m_store.changed;
  TVectorImageP image = level->getFrame(TFrameId(1), true);
  image->getStroke(0)->transform(TTranslation(3, 3));
  image->getStroke(0)->invalidate();
  ViewerPicture::Changes changes;
  changes.image = image.getPointer();
  ASSERT_TRUE(draw(Tiles::Some, changes));
  EXPECT_FALSE(m_tiles.isBusy());
  EXPECT_GT(m_store.changed, changed);
  check("eighty layers, and a tool");
}

// A column there is no room for a copy of is drawn all the same, before
// draw() returns, and it says which one it is.
TEST_F(TilesTest, AColumnTooLargeToBeCopied) {
  SceneAtRandom random(m_scene, m_options);
  random.m_random.seed(5);
  load("vector_basic");
  random.make();
  const std::size_t threads = (std::max(1, TParallel::threadCount() - 1) +
                               2 * TParallel::threadCount()) *
                              3 * std::size_t(kTile) * kTile * 4;
  // two rasters of 400 x 260
  m_tiles.setLimits(std::size_t(64) << 20, threads + 2 * 400 * 260 * 4 + 1000);
  ASSERT_TRUE(draw(Tiles::All));
  EXPECT_FALSE(m_tiles.isBusy());
  EXPECT_FALSE(m_tiles.slowColumns().empty());
  for (int column : m_tiles.slowColumns())  // (the last may be a sub-xsheet)
    if (column < int(random.m_levels.size()))
      EXPECT_NE(random.m_levels[column]->getType(), PLI_XSHLEVEL);
  check("at first");
  for (int step = 0; step < 30; ++step) {
    ViewerPicture::Changes changes;
    std::string what;
    random.change(step, changes, what);
    if (step % 3 == 0) m_options.view = TTranslation(200, 100) * m_options.view;
    ASSERT_TRUE(draw(
        changes.image || changes.palette ? Tiles::Some : Tiles::All, changes));
    EXPECT_FALSE(m_tiles.isBusy()) << what;
    EXPECT_LE(m_tiles.copyBytes(), threads + 2 * 400 * 260 * 4 + 1000) << what;
    check(what);
    if (HasFatalFailure()) return;
  }
  // with room for them
  m_tiles.setLimits(std::size_t(64) << 20, std::size_t(256) << 20);
  m_options.view = TScale(1.1) * m_options.view;
  ASSERT_TRUE(draw(Tiles::All));
  m_tiles.finish();
  EXPECT_TRUE(m_tiles.slowColumns().empty());
  check("with room");
}

// Room for one raster is enough for a column with another one in each frame:
// the last frame's goes first.
TEST_F(TilesTest, ALargeRasterInEachFrame) {
  SceneAtRandom random(m_scene, m_options);
  load("raster_png_basic");
  TXsheet *xsh = m_scene->getXsheet();
  while (xsh->getColumnCount() > 0) xsh->removeColumn(0);
  random.addColumn(OVL_XSHLEVEL);
  random.addColumn(OVL_XSHLEVEL);
  xsh->setCell(1, 0, xsh->getCell(0, 1));
  xsh->removeColumn(1);
  xsh->updateFrameCount();
  fit();
  const std::size_t threads = (std::max(1, TParallel::threadCount() - 1) +
                               2 * TParallel::threadCount()) *
                              3 * std::size_t(kTile) * kTile * 4;
  const std::size_t one     = std::size_t(kWidth) * kHeight * 4;
  m_tiles.setLimits(std::size_t(64) << 20, threads + one + one / 2);
  for (int i = 0; i < 6; ++i) {
    m_row = i % 2;
    ASSERT_TRUE(draw(Tiles::All));
    EXPECT_TRUE(m_tiles.slowColumns().empty()) << i;
    EXPECT_LE(m_tiles.copyBytes(), threads + one + one / 2);
    m_tiles.finish();
    check("frame " + std::to_string(m_row));
  }
}

// Columns that a mesh deforms (Plastic). What they are drawn with is kept as
// long as it stays the same: whatever is done to the drawings, the colours, the
// deformation and the view, the pixels are those of drawing it from scratch.
TEST_F(TilesTest, WhatAMeshDeformsIsKept) {
  SceneAtRandom random(m_scene, m_options);
  random.m_random.seed(11);
  load("plastic_basic");
  TXsheet *xsh = m_scene->getXsheet();
  int mesh     = -1;
  for (int i = 0; i < xsh->getColumnCount(); ++i)
    if (xsh->getColumn(i)->getColumnType() == TXshColumn::eMeshType) mesh = i;
  ASSERT_GE(mesh, 0);
  const int first   = xsh->getColumnCount();
  const int types[] = {PLI_XSHLEVEL, TZP_XSHLEVEL, OVL_XSHLEVEL};
  for (int i = 0; i < 3; ++i) {
    random.addColumn(types[i]);
    for (int row = 1; row < 8; ++row)
      xsh->setCell(row, first + i, xsh->getCell(0, first + i));
    xsh->getStageObject(TStageObjectId::ColumnId(first + i))
        ->setParent(TStageObjectId::ColumnId(mesh));
  }
  xsh->updateFrameCount();
  fit();
  for (const bool isRoom : {true, false}) {
    if (!isRoom) {
      m_tiles.clear();
      m_tiles.setLimits(std::size_t(64) << 20, 0);
    }
    ASSERT_TRUE(draw(Tiles::All));
    m_tiles.finish();
    check("at first");
    // (the vector one too: no raster of the scene's)
    const std::vector<int> &slow = m_tiles.slowColumns();
    EXPECT_EQ(std::count(slow.begin(), slow.end(), first), isRoom ? 0 : 1);
    for (int step = 0; step < 40; ++step) {
      const int which        = random.whole(3);
      TXshSimpleLevel *level = random.m_levels[which];
      ViewerPicture::Changes changes;
      std::string what;
      switch (random.whole(7)) {
      case 0:
      case 1:
        random.paint(which);
        changes.image = level->getFrame(TFrameId(1), false).getPointer();
        what          = "drawn on";
        break;
      case 2:
        if (TPalette *palette = level->getPalette())
          palette->getStyle(1 + random.whole(3))->setMainColor(random.colour());
        what = "a colour";
        break;
      case 3:
        m_row = random.whole(8);
        what  = "another frame";
        break;
      case 4:
        m_options.view = TScale(random.real(0.8, 1.25)) * m_options.view;
        what           = "another view";
        break;
      case 5:
        xsh->getColumn(first + which)->setOpacity(random.whole(256));
        what = "opacity";
        break;
      default:
        what = "nothing";
      }
      ASSERT_TRUE(draw(changes.image ? Tiles::Some : Tiles::All, changes));
      m_tiles.finish();
      check(what + ", step " + std::to_string(step));
      if (HasFatalFailure()) return;
    }
  }
}

// The texture of a deformed column, by itself
TEST(RasterCopiesTest, KeepsATextureForAsLongAsItIsTheSame) {
  Stage::RasterCopies copies;
  const TDimension size(100, 50);
  int painted      = 0;
  const auto paint = [&](const TRaster32P &ras) {
    ras->fill(TPixel32(++painted, 0, 0));
  };
  const auto get = [&](std::uint64_t slot, std::uint64_t content,
                       const TDimension &size) {
    return copies.getTexture(slot, content, size, paint);
  };
  const std::size_t bytes = 100 * 50 * 4;
  auto one                = get(1, 7, size);
  EXPECT_EQ(get(1, 7, size), one);
  EXPECT_EQ(painted, 1);
  // others while someone has it: it stays as it was
  const auto other = get(1, 8, size);
  EXPECT_NE(other, one);
  EXPECT_EQ(TRaster32P(*one)->pixels(0)[0].r, 1);
  EXPECT_EQ(TRaster32P(*other)->pixels(0)[0].r, 2);
  EXPECT_EQ(copies.bytes(), 2 * bytes);
  one = nullptr;
  EXPECT_EQ(copies.bytes(), bytes);
  // of no known content: always anew
  get(2, 0, size), get(2, 0, size);
  EXPECT_EQ(painted, 4);
  // another size
  EXPECT_EQ((*get(2, 9, TDimension(10, 10)))->getLx(), 10);
  // what is not asked for goes
  copies.begin();
  get(2, 9, TDimension(10, 10));
  copies.end();
  EXPECT_EQ(copies.bytes(), bytes + 400);  // (other is still had)
  // no room, but for what this snapshot does not have
  copies.setLimit(bytes + 400);
  EXPECT_EQ(get(3, 1, size), nullptr);
  copies.setLimit(2 * bytes);
  copies.begin();
  EXPECT_NE(get(3, 1, size), nullptr);
  copies.end();
  EXPECT_EQ(copies.bytes(), 2 * bytes);
  copies.clear();
  EXPECT_EQ(copies.bytes(), bytes);
}

TEST_F(TilesTest, StaysWithinTheLimits) {
  load("stage_showcase");
  fit();
  // 900 x 700 pixels: up to 3 x 3 in view, 5 x 5 with those around
  const std::size_t tile = std::size_t(kTile) * kTile * 4;
  m_tiles.setLimits(12 * tile, std::size_t(256) << 20);
  ASSERT_TRUE(draw(Tiles::All));
  m_tiles.finish(true);
  for (int i = 0; i < 20; ++i) {
    m_options.view = TTranslation(170, 90) * m_options.view;
    ASSERT_TRUE(draw(Tiles::View));
    m_tiles.finish(true);
    EXPECT_LE(m_tiles.tileBytes(), 12 * tile);
    int missing;
    shown(&missing);
    ASSERT_EQ(missing, 0);
  }
  EXPECT_EQ(m_tiles.tileBytes(), m_store.count() * tile);
}
