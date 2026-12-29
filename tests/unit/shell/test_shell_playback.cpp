// Which frame is due while a native shell plays the scene, and the range it
// plays (core/shell, ShellPlayback). The clock is the test's. That the range's
// ends move as those of the Qt application do is checked by
// tools/appdrive/native.py.

#include "shell_test_env.h"

#include "shell/shellplayback.h"

#include "toonz/levelset.h"
#include "toonz/sceneproperties.h"
#include "toonz/toonzscene.h"
#include "toonz/txshcell.h"
#include "toonz/txsheet.h"
#include "toonz/txshsimplelevel.h"
#include "toutputproperties.h"

#include "tundo.h"

#include <memory>
#include <random>
#include <string>
#include <vector>

using namespace shell_test;

namespace {

typedef ShellPlayback::How How;

class ShellPlaybackTest : public ShellTest {
public:
  int told = 0;
  std::unique_ptr<ShellPlayback> playback;

  void SetUp() override {
    ShellTest::SetUp();
    asked.answer = DocumentHost::Answer::DontSave;
    Preferences::instance()->setValue(rewindAfterPlayback, true);
    playback.reset(new ShellPlayback(app, [this] { ++told; }));
  }
  void TearDown() override {
    playback.reset();
    Preferences::instance()->setValue(rewindAfterPlayback, true);
    ShellTest::TearDown();
  }

  // a scene of so many frames, ten in a second
  void make(int frames, double rate = 10) {
    ToonzScene *scene = app.getCurrentScene()->getScene();
    TXshLevel *level  = scene->createNewLevel(PLI_XSHLEVEL, L"long");
    for (int row = 0; row < frames; ++row)
      xsheet()->setCell(row, 0, TXshCell(level, TFrameId(1)));
    xsheet()->updateFrameCount();
    scene->getProperties()->getOutputProperties()->setFrameRate(rate);
    app.getCurrentXsheet()->notifyXsheetChanged();
    app.getCurrentScene()->notifySceneChanged();
    told = 0;
  }
  void goTo(int row) { app.getCurrentFrame()->setFrame(row); }
  int row() const { return app.getCurrentFrame()->getFrame(); }
  std::string range() const {
    const ShellPlayback::Range r = playback->range();
    return r.isEmpty() ? "none"
                       : std::to_string(r.from) + "-" + std::to_string(r.to);
  }
  // as a screen that is refreshed so often, from \p from on
  std::vector<int> shown(double from, double to, double every) {
    std::vector<int> rows;
    for (double t = from; t < to && playback->isPlaying(); t += every) {
      playback->tick(t);
      if (rows.empty() || rows.back() != row()) rows.push_back(row());
    }
    return rows;
  }
};

TEST_F(ShellPlaybackTest, EveryFrameOnceAndBackToTheFirst) {
  make(5);
  goTo(2);
  playback->play(How::Once, 100);
  EXPECT_TRUE(playback->isPlaying());
  EXPECT_EQ(told, 1);
  EXPECT_NEAR(playback->due(), 100.1, 1e-9);
  EXPECT_EQ(shown(100, 110, 1 / 60.0), (std::vector<int>{2, 3, 4, 0}));
  EXPECT_FALSE(playback->isPlaying());
  EXPECT_EQ(told, 2);
}

TEST_F(ShellPlaybackTest, StaysOnTheLastOneIfThatIsWanted) {
  Preferences::instance()->setValue(rewindAfterPlayback, false);
  make(3);
  playback->play(How::Once, 0);
  EXPECT_EQ(shown(0, 10, 0.02), (std::vector<int>{0, 1, 2}));
  EXPECT_FALSE(playback->isPlaying());
  // and from there it begins with the first
  playback->play(How::Once, 20);
  EXPECT_EQ(row(), 0);
}

TEST_F(ShellPlaybackTest, GoesRound) {
  make(3);
  playback->play(How::Loop, 0);
  EXPECT_EQ(shown(0, 0.85, 0.02),
            (std::vector<int>{0, 1, 2, 0, 1, 2, 0, 1, 2}));
  EXPECT_TRUE(playback->isPlaying());
  // pressed again, either of them: it stops where it is
  playback->play(How::Once, 1);
  EXPECT_FALSE(playback->isPlaying());
  EXPECT_EQ(row(), 2);
}

TEST_F(ShellPlaybackTest, FramesThatWereNotShownInTimeAreLeftOut) {
  make(10);
  playback->play(How::Once, 0);
  // the screen gets a picture every quarter of a second
  EXPECT_EQ(shown(0, 10, 0.25), (std::vector<int>{0, 2, 5, 7, 9, 0}));
  // held up for long: on from where it is, not to where it would be
  playback->play(How::Once, 20);
  playback->tick(20.1);
  EXPECT_EQ(row(), 1);
  playback->tick(27);
  EXPECT_EQ(row(), 2);
  playback->tick(27.05);
  EXPECT_EQ(row(), 2);
  playback->tick(27.1);
  EXPECT_EQ(row(), 3);
  // a clock that goes back does nothing
  playback->tick(5);
  EXPECT_EQ(row(), 3);
}

TEST_F(ShellPlaybackTest, KeepsTimeOverALongWay) {
  make(1000, 24);
  playback->play(How::Once, 3);
  std::mt19937 random(1);
  double t = 3;
  while (t < 40) {
    t += 0.001 * (1 + random() % 40);
    playback->tick(t);
    ASSERT_EQ(row(), int((t - 3) * 24 + 1e-6)) << t;
  }
}

TEST_F(ShellPlaybackTest, OnlyTheRange) {
  make(10);
  playback->setFrom(3);
  playback->setTo(5);
  EXPECT_EQ(range(), "3-5");
  goTo(8);
  playback->play(How::Once, 0);
  EXPECT_EQ(shown(0, 10, 0.02), (std::vector<int>{3, 4, 5, 3}));
  goTo(4);
  playback->play(How::Once, 0);
  EXPECT_EQ(shown(0, 10, 0.02), (std::vector<int>{4, 5, 3}));
  playback->clearRange();
  playback->play(How::Once, 0);
  EXPECT_EQ(shown(0, 10, 0.02), (std::vector<int>{3, 4, 5, 6, 7, 8, 9, 0}));
}

TEST_F(ShellPlaybackTest, AnEmptySceneAndOneFrame) {
  playback->play(How::Once, 0);
  EXPECT_EQ(shown(0, 1, 0.02), (std::vector<int>{0}));
  EXPECT_FALSE(playback->isPlaying());
  make(1);
  playback->play(How::Loop, 0);
  EXPECT_EQ(shown(0, 1, 0.02), (std::vector<int>{0}));
  EXPECT_TRUE(playback->isPlaying());
  // it stops with the scene
  told = 0;
  ASSERT_TRUE(document.newScene());
  EXPECT_FALSE(playback->isPlaying());
  EXPECT_GE(told, 1);
}

TEST_F(ShellPlaybackTest, TheRangesEndsAndTheirUndo) {
  make(10);
  EXPECT_EQ(range(), "none");
  playback->setTo(6);
  EXPECT_EQ(range(), "0-6");
  EXPECT_EQ(told, 1);
  EXPECT_TRUE(app.getCurrentScene()->getDirtyFlag());
  playback->setFrom(8);
  EXPECT_EQ(range(), "8-8");
  playback->setTo(2);
  EXPECT_EQ(range(), "2-2");
  playback->clearRange();
  EXPECT_EQ(range(), "none");
  playback->clearRange();  // nothing, and nothing to undo
  for (const char *before : {"2-2", "8-8", "0-6", "none"}) {
    document.undo();
    EXPECT_EQ(range(), before);
  }
  for (const char *after : {"0-6", "8-8", "2-2", "none"}) {
    document.redo();
    EXPECT_EQ(range(), after);
  }
}

TEST_F(ShellPlaybackTest, TheEndsAreDragged) {
  make(10);
  EXPECT_FALSE(playback->press(4));
  ASSERT_TRUE(playback->press(9));
  playback->drag(7);
  playback->drag(5);
  EXPECT_FALSE(document.undo());  // not while it is held
  playback->release();
  EXPECT_EQ(range(), "0-5");
  ASSERT_TRUE(playback->press(0));
  playback->drag(3);
  playback->drag(8);  // past the other, which stays
  EXPECT_EQ(range(), "5-8");
  playback->drag(-3);
  playback->release();
  EXPECT_EQ(range(), "0-5");
  playback->press(5);
  playback->drag(6);
  playback->release();
  document.undo();
  EXPECT_EQ(range(), "0-5");
  document.undo();
  EXPECT_EQ(range(), "0-9");
  document.undo();
  EXPECT_EQ(range(), "none");
  // the scene goes in the middle of it
  make(10);
  ASSERT_TRUE(playback->press(9));
  playback->drag(4);
  ASSERT_TRUE(document.newScene());
  EXPECT_FALSE(playback->isDragging());
  EXPECT_FALSE(app.areCellsDragged());
}

TEST_F(ShellPlaybackTest, NoToolWorksMeanwhile) {
  make(5);
  app.getCurrentTool()->setTool(T_Brush);
  playback->play(How::Loop, 0);
  drawLine();
  EXPECT_FALSE(TUndoManager::manager()->undo());
  playback->stop();
  EXPECT_EQ(row(), 0);
  drawLine();
  EXPECT_TRUE(document.undo());
}

}  // namespace
