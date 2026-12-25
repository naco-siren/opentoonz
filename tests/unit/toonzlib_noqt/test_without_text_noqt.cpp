// toonzlib without a text service, as it is in the build without Qt (step
// 18c and 18d of doc/nexttoonz_core_noqt.md, decision Q18-A): no service
// is built in; the clapperboard and the frame numbers are not drawn, the
// pixels are left as they were. The build with Qt tests the same with
// no service set (tests/unit/toonzlib_text) and MovieRenderer's warning
// (tests/unit/thread).

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "traster.h"
#include "trasterimage.h"
#include "ttextservice.h"
#include "toonz/boardsettings.h"
#include "toonz/toonzscene.h"
#include "toonz/trasterimageutils.h"

#include <memory>

TEST(WithoutText, NoServiceIsBuiltIn) {
  EXPECT_EQ(nullptr, TTextService::service());
}

TEST(WithoutText, NoBoardAndNoFrameNumbers) {
  ToonzScene scene;
  scene.load(nexttoonz_test::fixturePath("scenes/vector_basic.tnz"));
  BoardSettings board;
  TDimension dim(320, 180);
  EXPECT_FALSE(board.getBoardRaster(dim, 1, &scene));

  TRaster32P base(320, 180);
  base->fill(TPixel32(10, 20, 30, 255));
  TRaster32P got = base->clone();
  EXPECT_FALSE(TRasterImageUtils::addSceneNumbering(TRasterImageP(got), 1,
                                                    L"scene", 1));
  EXPECT_FALSE(
      TRasterImageUtils::addGlobalNumbering(TRasterImageP(got), L"scene", 1));
  for (int y = 0; y < 180; ++y)
    for (int x = 0; x < 320; ++x)
      ASSERT_EQ(base->pixels(y)[x], got->pixels(y)[x]);
}
