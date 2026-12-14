// The icons of vector levels are drawn in a thread of their own, with the
// palette as it was when the icon was asked for (known issue 116: the thread
// copied the level's palette while the main thread was changing it).

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "timagecache.h"
#include "tlevel_io.h"
#include "tpalette.h"
#include "trasterimage.h"
#include "tstroke.h"
#include "tvectorimage.h"
#include "tvectorrasterizer.h"
#include "toonz/toonzscene.h"
#include "toonz/tproject.h"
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

}  // namespace
