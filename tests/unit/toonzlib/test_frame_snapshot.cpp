// FrameSnapshot (toonz/framesnapshot.h): a frame taken by the thread that
// edits the scene and drawn by another is, pixel by pixel, the one that
// ToonzScene::renderFrame() draws, and stays so whatever is edited meanwhile
// (known issue 116). ThreadSanitizer runs this in the build without Qt.

#include <gtest/gtest.h>

#include "toonzlib_test_env.h"

#include "tconvert.h"
#include "tpalette.h"
#include "traster.h"
#include "trasterimage.h"
#include "tstroke.h"
#include "ttoonzimage.h"
#include "tvectorimage.h"
#include "tvectorrasterizer.h"
#include "toonz/framesnapshot.h"
#include "toonz/levelproperties.h"
#include "toonz/toonzscene.h"
#include "toonz/txshchildlevel.h"
#include "toonz/txsheet.h"
#include "toonz/txshleveltypes.h"
#include "toonz/txshsimplelevel.h"

#include <atomic>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace {

class FrameSnapshots : public ::testing::Test {
protected:
  bool m_wasSelected = false;  // put back afterwards
  void SetUp() override {
    if (!TVectorRasterizer::isAvailable())
      GTEST_SKIP() << "this build has no rasteriser but OpenGL";
    m_wasSelected = TVectorRasterizer::isSelected();
    TVectorRasterizer::select(true);
  }
  void TearDown() override { TVectorRasterizer::select(m_wasSelected); }
};

const TPixel32 kBackground(200, 220, 240, 255);

TRaster32P background(const TDimension &size) {
  TRaster32P ras(size);
  ras->fill(kBackground);
  return ras;
}

bool same(const TRaster32P &a, const TRaster32P &b) {
  for (int y = 0; y < a->getLy(); ++y)
    if (std::memcmp(a->pixels(y), b->pixels(y), a->getLx() * sizeof(TPixel32)))
      return false;
  return true;
}

TRaster32P drawnByAThread(const FrameSnapshot &snapshot,
                          const TDimension &size) {
  TRaster32P ras = background(size);
  std::thread thread([&] { snapshot.draw(ras); });
  thread.join();
  return ras;
}

}  // namespace

// All the scenes of the reference project, at the size of an icon and larger.
TEST_F(FrameSnapshots, AreTheFramesThatRenderFrameDraws) {
  std::set<std::string> names;
  const std::string folder =
      ::to_string(nexttoonz_test::fixturePath("scenes").getWideString());
  for (const auto &entry : std::filesystem::directory_iterator(folder))
    if (entry.path().extension() == ".tnz")
      names.insert(entry.path().filename().string());
  ASSERT_GT(names.size(), 20u);

  int loaded = 0, notEmpty = 0;
  for (const std::string &name : names) {
    ToonzScene scene;
    try {
      scene.load(nexttoonz_test::fixturePath("scenes/" + name));
    } catch (...) {  // effects that this program does not have
      continue;
    }
    ++loaded;
    const int count = scene.getFrameCount();
    for (int row : std::set<int>{0, count / 2, std::max(0, count - 1)})
      for (const TDimension &size : {TDimension(80, 60), TDimension(320, 180)}) {
        SCOPED_TRACE(name + " row " + std::to_string(row) + " width " +
                     std::to_string(size.lx));
        TRaster32P expected = background(size);
        scene.renderFrame(expected, row, 0, false);
        const FrameSnapshot snapshot(scene, size, row);
        EXPECT_TRUE(same(drawnByAThread(snapshot, size), expected));
        EXPECT_TRUE(same(drawnByAThread(snapshot, size), expected));  // again
        notEmpty += !same(expected, background(size));
      }
  }
  RecordProperty("loaded", loaded);
  printf("%d scenes of %d, %d frames not empty\n", loaded, (int)names.size(),
         notEmpty);
  EXPECT_GE(loaded, 15);
  EXPECT_GT(notEmpty, 60);
}

// The strokes, the palettes, the pixels, the levels' properties, the cells
// and the columns change while the thread draws.
TEST_F(FrameSnapshots, DoNotChangeWithTheScene) {
  ToonzScene scene;
  TXshChildLevel *child =
      scene.createNewLevel(CHILD_XSHLEVEL)->getChildLevel();
  TXsheet *sub = child->getXsheet();
  scene.getXsheet()->setCell(0, 0, TXshCell(child, TFrameId(1)));
  const TFrameId fid(1);

  TXshSimpleLevel *pli =
      scene.createNewLevel(PLI_XSHLEVEL, L"lines")->getSimpleLevel();
  TVectorImageP vi = pli->createEmptyFrame();
  const auto line  = [](int i) {
    TStroke *stroke = new TStroke(std::vector<TThickPoint>{
        TThickPoint(-150, i, 6), TThickPoint(0, 60 - i, 6),
        TThickPoint(150, -i, 6)});
    stroke->setStyle(1);
    return stroke;
  };
  for (int i = 0; i < 40; ++i) vi->addStroke(line(i));
  pli->setFrame(fid, vi);

  TXshSimpleLevel *tlv =
      scene.createNewLevel(TZP_XSHLEVEL, L"colours")->getSimpleLevel();
  TToonzImageP ti = tlv->createEmptyFrame();
  TRasterCM32P cm = ti->getRaster();
  const auto fillCm = [&](int paint) {
    for (int y = 0; y < cm->getLy(); y += 2)
      for (int x = 0; x < cm->getLx() / 2; ++x)
        cm->pixels(y)[x] = TPixelCM32(0, paint, 255);
  };
  fillCm(1);
  ti->setSavebox(cm->getBounds());
  tlv->setFrame(fid, ti);

  TXshSimpleLevel *ovl =
      scene.createNewLevel(OVL_XSHLEVEL, L"pixels")->getSimpleLevel();
  TRasterImageP ri = ovl->createEmptyFrame();
  TRaster32P full  = ri->getRaster();
  TRaster32P part =
      full->extract(0, 0, full->getLx() / 3, full->getLy() / 3);
  part->fill(TPixel32(250, 120, 0, 255));
  ovl->setFrame(fid, ri);

  // a vector level between two raster ones, and the same image twice
  sub->setCell(0, 0, TXshCell(ovl, fid));
  sub->setCell(0, 1, TXshCell(pli, fid));
  sub->setCell(0, 2, TXshCell(tlv, fid));
  sub->setCell(0, 3, TXshCell(pli, fid));
  sub->getColumn(3)->setOpacity(120);

  const TDimension size(160, 120);
  for (int round = 0; round < 6; ++round) {
    TRaster32P expected = background(size);
    scene.renderFrame(expected, 0, 0, false);
    ASSERT_FALSE(same(expected, background(size)));
    const FrameSnapshot snapshot(scene, size, 0);

    std::atomic<int> started(0);
    std::atomic<bool> done(false);
    std::vector<TRaster32P> drawn;
    for (int i = 0; i < 4; ++i) drawn.push_back(background(size));
    std::thread thread([&] {
      for (const TRaster32P &ras : drawn) {
        ++started;
        snapshot.draw(ras);
      }
      done = true;
    });
    while (!started) std::this_thread::yield();
    for (int k = 0; !done || k < 3; ++k) {
      vi->addStroke(line(50 + k % 50));
      vi->deleteStroke(0);
      for (TXshSimpleLevel *sl : {pli, tlv})
        sl->getPalette()->getStyle(1)->setMainColor(
            TPixel32(k * 7 % 256, round * 40, 90, 255));
      fillCm(1 + k % 2);
      part->fill(TPixel32(k % 256, 120, round * 30, 255));
      ovl->getProperties()->setDoPremultiply(k % 2);
      sub->getColumn(3)->setOpacity(60 + (k + round * 20) % 150);
      sub->setCell(0, 4, TXshCell(k % 2 ? pli : tlv, fid));
      sub->clearCells(0, 4);
    }
    thread.join();
    for (const TRaster32P &ras : drawn) EXPECT_TRUE(same(ras, expected));

    TRaster32P after = background(size);
    scene.renderFrame(after, 0, 0, false);
    EXPECT_FALSE(same(after, expected)) << "the editing is not seen";
  }
}
