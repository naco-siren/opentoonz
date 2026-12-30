// The camera's size and the frame rate change (TSheetCmd::setCameraRes(),
// setFrameRate(); section 10.4 of doc/nexttoonz_native_shell_tools.md), and
// what a native shell shows follows: the canvas, the timeline, the playback.
// The commands themselves are tests/unit/toonzlib/test_sheet_cmds.cpp's.

#include "shell_test_env.h"

#include "shell/shelllayers.h"
#include "shell/shellplayback.h"
#include "shell/shelltimeline.h"

#include "toonz/sceneproperties.h"
#include "toonz/tcamera.h"
#include "toonz/toonzscene.h"
#include "toonz/tsheetcmd.h"
#include "toutputproperties.h"

#include <cstdlib>

using namespace shell_test;

namespace {

class ShellSceneSettingsTest : public ShellTest {
public:
  ToonzScene *scene() const { return app.getCurrentScene()->getScene(); }
  bool setSize(int lx, int ly) {
    return TSheetCmd::setCameraRes(TDimension(lx, ly),
                                   app.getXsheetCmdContext());
  }
  bool setRate(double rate) {
    return TSheetCmd::setFrameRate(rate, app.getXsheetCmdContext());
  }
};

TEST_F(ShellSceneSettingsTest, TheDrawingStaysAndTheCameraGrows) {
  app.getCurrentTool()->setTool(T_Brush);
  drawLine();
  ASSERT_TRUE(viewport.draw());
  viewport.finish();
  const TRaster32P before = picture();
  const TRectD camera     = viewport.getCameraRect();
  app.getCurrentScene()->setDirtyFlag(false);
  window.redraws = 0;

  ASSERT_TRUE(setSize(3840, 1080));
  EXPECT_GT(window.redraws, 0);
  EXPECT_TRUE(document.isModified());
  EXPECT_NEAR(viewport.getCameraRect().getLx(), 2 * camera.getLx(), 1e-6);
  EXPECT_NEAR(viewport.getCameraRect().getLy(), camera.getLy(), 1e-6);
  ASSERT_TRUE(viewport.draw());
  viewport.finish();
  const TRaster32P after = picture();
  // where the camera was, that is, there is more of it now beside that; and
  // without the mark in its middle, which has its proportions
  const auto differences = [&](int x0, int x1) {
    int n = 0;
    for (int y = 0; y < Ly; ++y)
      for (int x = x0; x < x1; ++x)
        if (std::abs(x - Lx / 2) > 40 || std::abs(y - Ly / 2) > 15)
          n += before->pixels(y)[x] != after->pixels(y)[x];
    return n;
  };
  const int left  = tceil(camera.x0 + Lx / 2) + 1,
            right = tfloor(camera.x1 + Lx / 2) - 1;
  EXPECT_GT(right - left, Lx / 2);
  EXPECT_EQ(differences(left, right), 0);
  EXPECT_GT(differences(0, left - 2), 0);

  // all of it is seen again when that is asked for
  viewport.resetView();
  EXPECT_NEAR(viewport.getCameraRect().getLx(), 0.95 * Lx, 1);

  ASSERT_TRUE(document.undo());
  EXPECT_EQ(scene()->getCurrentCamera()->getRes(), TDimension(1920, 1080));
  // the line is one step before it
  ASSERT_TRUE(document.undo());
  EXPECT_FALSE(setSize(1920, 1080));
}

// Whatever the preferences' size of new levels is.
TEST_F(ShellSceneSettingsTest, WhatIsDrawnFirstIsAsLargeAsTheCamera) {
  Preferences::instance()->setValue(DefLevelType, OVL_XSHLEVEL);
  ASSERT_TRUE(setSize(320, 200));
  viewport.resetView();
  app.getCurrentTool()->setTool(T_Brush);
  drawLine();
  TXshSimpleLevel *level = xsheet()->getCell(0, 0).getSimpleLevel();
  ASSERT_TRUE(level);
  EXPECT_EQ(level->getResolution(), TDimension(320, 200));
  // and stays that
  ASSERT_TRUE(setSize(640, 400));
  EXPECT_EQ(level->getResolution(), TDimension(320, 200));
  // a layer of its own, of either kind
  ShellLayers layers(app);
  for (int type : {OVL_XSHLEVEL, TZP_XSHLEVEL}) {
    ASSERT_TRUE(layers.add(type));
    level = app.getCurrentLevel()->getSimpleLevel();
    ASSERT_TRUE(level);
    EXPECT_EQ(level->getType(), type);
    EXPECT_EQ(level->getResolution(), TDimension(640, 400));
    EXPECT_EQ(level->getDpi(), scene()->getCurrentCamera()->getDpi());
  }
}

TEST_F(ShellSceneSettingsTest, ThePlaybackIsFasterAtOnce) {
  ShellPlayback playback(app, [] {});
  const double before = playback.rate();
  ASSERT_NE(before, 50);
  playback.play(ShellPlayback::How::Loop, 10);
  ASSERT_TRUE(setRate(50));
  EXPECT_EQ(playback.rate(), 50);
  EXPECT_NEAR(playback.due(), 10.02, 1e-9);
  playback.stop();
  ASSERT_TRUE(document.undo());
  EXPECT_EQ(playback.rate(), before);
}

TEST_F(ShellSceneSettingsTest, TheTimelineShowsWhereTheSoundIsNow) {
  ASSERT_TRUE(document.open(project() + "scenes/sound_column.tnz"));
  int told = 0;
  ShellTimeline line(app, [&](ShellTimeline::Change c) {
    told += c == ShellTimeline::Change::Cells;
  });
  int column = 0;
  while (line.layer(column).kind != ShellTimelineLayer::Kind::Sound)
    ASSERT_LT(++column, line.columnCount());
  const auto span = [&] {
    const std::vector<ShellTimelineSpan> all = line.spans(column, 0, 1000);
    EXPECT_EQ(all.size(), 1u);
    return all.empty() ? std::make_pair(-1, -1)
                       : std::make_pair(all[0].from, all[0].to);
  };
  const std::pair<int, int> before = span();
  const double rate =
      scene()->getProperties()->getOutputProperties()->getFrameRate();
  ASSERT_TRUE(setRate(2 * rate));
  EXPECT_GT(told, 0);
  EXPECT_EQ(span().first, 2 * before.first);
  EXPECT_NEAR(span().second + 1, 2 * (before.second + 1), 1);
  EXPECT_GE(line.rowCount(), span().second + 1);
  told = 0;
  ASSERT_TRUE(document.undo());
  EXPECT_GT(told, 0);
  EXPECT_EQ(span(), before);
}

}  // namespace
