// The icons of vector levels are drawn in a thread of their own, with the
// palette as it was when the icon was asked for (known issue 116: the thread
// copied the level's palette while the main thread was changing it). What else
// of a level they need is taken then too, and the icons of sub-xsheets and of
// rasters in memory are drawn by the main thread itself: the thread read the
// scene while it was being edited.

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "timage_io.h"
#include "timagecache.h"
#include "tlevel_io.h"
#include "tpalette.h"
#include "trasterimage.h"
#include "tstroke.h"
#include "ttoonzimage.h"
#include "tvectorimage.h"
#include "tvectorrasterizer.h"
#include "toonz/imagemanager.h"
#include "toonz/sceneproperties.h"
#include "toonz/toonzscene.h"
#include "toonz/tproject.h"
#include "toonz/txshchildlevel.h"
#include "toonz/txsheet.h"
#include "toonz/txshleveltypes.h"
#include "toonz/txshsimplelevel.h"
#include "toonzqt/icongenerator.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QTemporaryDir>

#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace {

const int kFrames = 12;
const int kMarker = kFrames + 1;  // its icon only tells that the others are

class IconPalette : public ::testing::Test {
protected:
  void SetUp() override {
    if (!TVectorRasterizer::isSelected())
      GTEST_SKIP() << "the icons need OpenGL in this build";
    IconGenerator::setFilmstripIconSize(TDimension(80, 60));
    m_scene.reset(new ToonzScene());
    TProjectManager::instance()->initializeScene(m_scene.get());
    m_sl = m_scene->createNewLevel(PLI_XSHLEVEL, L"icons")->getSimpleLevel();
    for (int i = 0; i < 60; ++i)
      m_sl->getPalette()->addStyle(TPixel32(i * 4, 255 - i * 4, 128));
    for (int f = 1; f <= kMarker; ++f) {
      TVectorImageP vi                = m_sl->createEmptyFrame();
      std::vector<TThickPoint> points = {TThickPoint(-40, -30 + f, 8),
                                         TThickPoint(0, 10, 8),
                                         TThickPoint(40, 30 - f, 8)};
      TStroke* stroke                 = new TStroke(points);
      stroke->setStyle(1);
      vi->addStroke(stroke);
      m_sl->setFrame(TFrameId(f), vi);
    }
  }

  void TearDown() override {
    IconGenerator::instance()->clearRequests();
    // The canceled icons are forgotten by name when their signals come, also
    // if they have been asked for again by then.
    QCoreApplication::processEvents();
    if (m_sl) waitForIcons();
    m_scene.reset();
  }

  static void setColor(TPalette* palette, const TPixel32& color) {
    palette->getStyle(1)->setMainColor(color);
  }

  void ask(int f) { IconGenerator::instance()->invalidate(m_sl, TFrameId(f)); }

  TRaster32P icon(int f) const {
    TRasterImageP ri =
        TImageCache::instance()->get(m_sl->getIconId(TFrameId(f)), false);
    return ri ? TRaster32P(ri->getRaster()) : TRaster32P();
  }

  void waitFor(int f) {
    QElapsedTimer timer;
    timer.start();
    while (!icon(f) && timer.elapsed() < 60000)
      QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    ASSERT_TRUE(icon(f));
  }

  // Asks for the last frame's icon, and waits for all those asked for: there
  // is one thread, which draws them in their order.
  void waitForIcons() {
    ask(kFrames);
    ask(kMarker);
    waitFor(kMarker);
    ASSERT_TRUE(icon(kFrames));
  }

  std::unique_ptr<ToonzScene> m_scene;
  TXshSimpleLevel* m_sl = nullptr;
};

bool same(const TRaster32P& a, const TRaster32P& b) {
  if (!a || !b || a->getSize() != b->getSize()) return false;
  for (int y = 0; y < a->getLy(); ++y)
    if (std::memcmp(a->pixels(y), b->pixels(y), a->getLx() * sizeof(TPixel32)))
      return false;
  return true;
}

// ThreadSanitizer reports the copying in the thread here, and now and then
// the program crashed without it.
TEST_F(IconPalette, ChangesWhileTheIconsAreDrawn) {
  TPalette* palette = m_sl->getPalette();
  TPaletteP other(palette->clone());
  for (int i = 0; i < 40; ++i) other->addStyle(TPixel32(i, i, i));
  TPaletteP first(palette->clone());
  for (int i = 0; i < 25; ++i) {
    for (int f = 1; f <= kFrames; ++f) ask(f);
    for (int k = 0; k < 10; ++k) {
      palette->assign(other.getPointer());
      setColor(palette, TPixel32(k, 0, 0));
      palette->assign(first.getPointer());
    }
    QCoreApplication::processEvents();
  }
  waitForIcons();
}

TEST_F(IconPalette, IsTheOneOfWhenTheIconWasAskedFor) {
  TPalette* palette = m_sl->getPalette();
  setColor(palette, TPixel32::Red);
  waitForIcons();
  const TRaster32P red = icon(kFrames)->clone();
  setColor(palette, TPixel32::Blue);
  waitForIcons();
  const TRaster32P blue = icon(kFrames)->clone();
  EXPECT_FALSE(same(red, blue));

  // the first ones keep the thread busy
  setColor(palette, TPixel32::Red);
  for (int f = 1; f < kFrames; ++f) ask(f);
  ask(kFrames);
  setColor(palette, TPixel32::Blue);  // nobody asks for the icon again
  waitFor(kFrames);
  EXPECT_TRUE(same(red, icon(kFrames)));

  // the application asks again when a color changes
  waitForIcons();
  EXPECT_TRUE(same(blue, icon(kFrames)));
}

// The icon is the one a file with the same drawing and palette has, which is
// drawn where it is asked for.
TEST_F(IconPalette, TheIconIsTheFilesOne) {
  TPalette* palette = m_sl->getPalette();
  setColor(palette, TPixel32(200, 40, 90));
  waitForIcons();
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const TFilePath path =
      TFilePath(dir.path().toStdWString()) + TFilePath("icons.pli");
  {
    TLevelP level;
    level->setPalette(palette);
    const TFrameId fid(kFrames);
    level->setFrame(fid, m_sl->getFrame(fid, false));
    TLevelWriterP writer(path);
    writer->save(level);
  }
  const TRaster32P expected = IconGenerator::generateVectorFileIcon(
      path, TDimension(80, 60), TFrameId(kFrames));
  EXPECT_TRUE(same(expected, icon(kFrames)));
}

// Strokes come and go in the frames whose icons are being drawn, and frames
// in the level.
TEST_F(IconPalette, DrawingsChangeWhileTheIconsAreDrawn) {
  for (int i = 0; i < 25; ++i) {
    for (int f = 1; f <= kFrames; ++f) ask(f);
    for (int k = 0; k < 10; ++k) {
      for (int f = 1; f <= kFrames; ++f) {
        TVectorImageP vi = m_sl->getFrame(TFrameId(f), true);
        std::vector<TThickPoint> points = {TThickPoint(-40, k, 3),
                                           TThickPoint(0, -k, 3),
                                           TThickPoint(40, f, 3)};
        TStroke* stroke                 = new TStroke(points);
        stroke->setStyle(1);
        vi->addStroke(stroke);
        if (vi->getStrokeCount() > 4) vi->deleteStroke(1);
      }
      m_sl->setFrame(TFrameId(1000 + k), m_sl->createEmptyFrame());
    }
    for (int k = 0; k < 10; ++k) m_sl->eraseFrame(TFrameId(1000 + k));
    QCoreApplication::processEvents();
  }
  waitForIcons();
}

// A sub-xsheet's icon is the picture of its first frame when its copy is
// taken, also if it is edited all the time; asked for many times before that,
// it is drawn once. One whose copy is older may come first, never last.
TEST_F(IconPalette, ASubXsheetChangesWhileItsIconIsDrawn) {
  TXshChildLevel* child =
      m_scene->createNewLevel(CHILD_XSHLEVEL)->getChildLevel();
  TXsheet* sub = child->getXsheet();
  const TFrameId fid(1);
  IconGenerator* generator = IconGenerator::instance();
  const std::string id = "sub:" + ::to_string(child->getName()) + "0";
  int drawn            = 0;
  // as the application does: the icon is dropped, then the xsheet asks for it
  const auto askForIt = [&] {
    generator->invalidate(child, fid);
    generator->getIcon(child, fid, false);
  };
  const auto connection =
      QObject::connect(generator, &IconGenerator::iconGenerated, [&] { ++drawn; });
  for (int i = 0; i < 25; ++i) {
    for (int f = 1; f <= kFrames; ++f) {
      sub->setCell(0, f % 3, TXshCell(m_sl, TFrameId(f)));
      askForIt();
      if (f % 2) sub->clearCells(0, f % 3);
    }
    QCoreApplication::processEvents();
  }
  sub->setCell(0, 0, TXshCell(m_sl, TFrameId(3)));
  QCoreApplication::processEvents();
  QObject::disconnect(connection);
  EXPECT_GE(drawn, 1);
  EXPECT_LE(drawn, 26);

  askForIt();
  TRaster32P expected(80, 60);
  TPixel32 background = m_scene->getProperties()->getBgColor();
  background.m        = 255;
  expected->fill(background);
  m_scene->renderFrame(expected, 0, sub, false);
  const auto isExpected = [&] {
    TRasterImageP ri = TImageCache::instance()->get(id, false);
    return ri && same(expected, ri->getRaster());
  };
  QElapsedTimer timer;
  timer.start();
  while (!isExpected() && timer.elapsed() < 60000)
    QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
  EXPECT_TRUE(isExpected());
  timer.start();
  while (timer.elapsed() < 200)
    QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
  EXPECT_TRUE(isExpected());
  bool uniform = true;
  for (int y = 0; y < 60; ++y)
    for (int x = 0; x < 80; ++x)
      uniform = uniform && expected->pixels(y)[x] == expected->pixels(0)[0];
  EXPECT_FALSE(uniform);
}

// A raster in memory is painted while its icon is asked for; the icon is
// the one of the picture as last painted.
TEST_F(IconPalette, ARasterChangesWhileItsIconIsDrawn) {
  TXshSimpleLevel* tlv =
      m_scene->createNewLevel(TZP_XSHLEVEL, L"iconsTlv")->getSimpleLevel();
  const TFrameId fid(1);
  TToonzImageP ti = tlv->createEmptyFrame();
  tlv->setFrame(fid, ti);
  const std::string id = tlv->getIconId(fid);
  TRasterCM32P raster  = ti->getRaster();
  for (int i = 1; i <= 40; ++i) {
    IconGenerator::instance()->invalidate(tlv, fid);
    for (int y = 0; y < raster->getLy(); ++y)
      for (int x = 0; x < raster->getLx(); ++x)
        raster->pixels(y)[x] = TPixelCM32(0, i, 255);
    if (i % 4 == 0) QCoreApplication::processEvents();
  }
  IconGenerator::instance()->invalidate(tlv, fid);
  QElapsedTimer timer;
  timer.start();
  auto paint = [&]() {
    TToonzImageP icon = TImageCache::instance()->get(id, false);
    if (!icon) return -1;
    const TRasterCM32P ras = icon->getRaster();
    return ras->pixels(ras->getLy() / 2)[ras->getLx() / 2].getPaint();
  };
  while (paint() != 40 && timer.elapsed() < 60000)
    QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
  EXPECT_EQ(paint(), 40);
}

// The images of a sub-xsheet that are still in files are loaded by the icons'
// thread; the main thread draws the icon once they are in memory, and not if
// the requests are cleared before.
TEST_F(IconPalette, ASubXsheetsFilesAreLoadedByTheThread) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const TFilePath path =
      TFilePath(dir.path().toStdWString()) + TFilePath("onfile.png");
  TRaster32P red(400, 300);
  red->fill(TPixel32::Red);
  TImageWriter::save(path, red);
  TXshLevel* level = m_scene->loadLevel(path);
  ASSERT_TRUE(level && level->getSimpleLevel());
  TXshSimpleLevel* sl = level->getSimpleLevel();
  std::vector<TFrameId> fids;
  sl->getFids(fids);
  ASSERT_EQ(fids.size(), 1u);
  TXshChildLevel* child =
      m_scene->createNewLevel(CHILD_XSHLEVEL)->getChildLevel();
  child->getXsheet()->setCell(0, 0, TXshCell(sl, fids[0]));
  const std::string id     = "sub:" + ::to_string(child->getName()) + "0";
  const std::string imgId  = sl->getImageId(fids[0]);
  IconGenerator* generator = IconGenerator::instance();
  const auto has           = [&] {
    return bool(TImageCache::instance()->get(id, false));
  };
  const auto wait = [&](int ms) {
    QElapsedTimer timer;
    timer.start();
    while (!has() && timer.elapsed() < ms)
      QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
  };

  generator->getIcon(child, TFrameId(1), false);
  generator->clearRequests();
  wait(500);
  EXPECT_FALSE(has());

  ImageManager::instance()->invalidate(imgId);
  ASSERT_FALSE(ImageManager::instance()->isCached(imgId));
  generator->getIcon(child, TFrameId(1), false);
  wait(60000);
  ASSERT_TRUE(has());
  EXPECT_TRUE(ImageManager::instance()->isCached(imgId));
  TRasterImageP ri        = TImageCache::instance()->get(id, false);
  const TRaster32P icon   = ri->getRaster();
  EXPECT_EQ(icon->pixels(30)[40], TPixel32::Red);
}

// While the user drags or scrolls, the icons that the main thread draws wait
// for a pause, but for one now and then; all are drawn once there is one.
TEST_F(IconPalette, TheIconsMakeWayForTheInput) {
  const int kChildren      = 12;
  IconGenerator* generator = IconGenerator::instance();
  std::vector<std::string> ids;
  for (int i = 0; i < kChildren; ++i) {
    TXshChildLevel* child =
        m_scene->createNewLevel(CHILD_XSHLEVEL)->getChildLevel();
    child->getXsheet()->setCell(0, 0, TXshCell(m_sl, TFrameId(1)));
    ids.push_back("sub:" + ::to_string(child->getName()) + "0");
    generator->getIcon(child, TFrameId(1), false);
  }
  const auto drawn = [&] {
    int count = 0;
    for (const std::string& id : ids)
      if (TImageCache::instance()->get(id, false)) ++count;
    return count;
  };

  QObject target;
  QElapsedTimer timer;
  timer.start();
  while (timer.elapsed() < 800) {
    QEvent move(QEvent::MouseMove);
    QCoreApplication::sendEvent(&target, &move);
    QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
  }
  EXPECT_GE(drawn(), 1);
  EXPECT_LE(drawn(), 5);

  timer.start();
  while (drawn() < kChildren && timer.elapsed() < 60000)
    QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
  EXPECT_EQ(drawn(), kChildren);
}

}  // namespace
