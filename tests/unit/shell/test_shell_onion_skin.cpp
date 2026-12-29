// The frames that shine through, as a native shell's menu and ruler get them
// (core/shell, ShellOnionSkin), and that they are in its picture. That a
// press and a drag do what they do on the Qt application's ruler is checked
// by tools/appdrive/native.py.

#include "shell_test_env.h"

#include "shell/shellonionskin.h"
#include "shell/shellplayback.h"

#include "toonz/toonzscene.h"
#include "toonz/txsheet.h"

#include <memory>
#include <sstream>
#include <string>

using namespace shell_test;

namespace {

typedef ShellOnionSkin::Which Which;

class ShellOnionSkinTest : public ShellTest {
public:
  int told = 0;
  std::unique_ptr<ShellOnionSkin> onion;

  void SetUp() override {
    ShellTest::SetUp();
    asked.answer = DocumentHost::Answer::DontSave;
    keepPreferences();
    onion.reset(new ShellOnionSkin(app, [this] { ++told; }));
  }
  void TearDown() override {
    onion.reset();
    keepPreferences();
    ShellTest::TearDown();
  }
  void keepPreferences() {
    Preferences *p = Preferences::instance();
    p->setValue(onionSkinEnabled, true);
    p->setValue(onionSkinDuringPlayback, false);
    p->setValue(NumberingSystem, 0);
  }

  void goTo(int row) { app.getCurrentFrame()->setFrame(row); }

  // "3 5f 6f(0.5)": the rows, f: fixed, and how much of it if that is set
  std::string marks() const {
    std::ostringstream out;
    for (const ShellOnionMark &m : onion->marks()) {
      out << (out.tellp() > 0 ? " " : "") << m.row << (m.isFixed ? "f" : "");
      if (!m.isAutomatic) out << "(" << m.opacity << ")";
    }
    return out.str();
  }
};

TEST_F(ShellOnionSkinTest, BeginsWithTheThreeBefore) {
  goTo(5);
  EXPECT_FALSE(onion->isOn());
  onion->setOn(true);
  EXPECT_TRUE(onion->isOn());
  EXPECT_EQ(marks(), "2 3 4");
  EXPECT_EQ(told, 1);
  onion->setOn(true);
  EXPECT_EQ(told, 1);
  goTo(7);
  EXPECT_EQ(marks(), "4 5 6");
  onion->setOn(false);
  EXPECT_FALSE(onion->isOn());
  EXPECT_EQ(marks(), "4 5 6");
  // and those that are there stay
  onion->press(8, false);
  onion->release();
  EXPECT_TRUE(onion->isOn());
}

TEST_F(ShellOnionSkinTest, IsGoneWithTheScene) {
  onion->setOn(true);
  onion->press(4, true);
  told = 0;
  ASSERT_TRUE(document.newScene());
  EXPECT_FALSE(onion->isDragging());
  EXPECT_FALSE(onion->isOn());
  EXPECT_EQ(marks(), "");
  EXPECT_GE(told, 1);
}

TEST_F(ShellOnionSkinTest, ThePressSetsOrTakesAwayAndTheDragDoesTheSame) {
  goTo(5);
  onion->setOn(true);
  ASSERT_TRUE(onion->press(7, false));
  onion->drag(9);
  EXPECT_EQ(marks(), "2 3 4 7 8 9");
  onion->release();
  onion->drag(12);
  EXPECT_EQ(marks(), "2 3 4 7 8 9");
  ASSERT_TRUE(onion->press(3, false));
  onion->drag(2);
  onion->release();
  EXPECT_EQ(marks(), "4 7 8 9");
  ASSERT_TRUE(onion->press(1, true));
  onion->drag(-4);
  onion->release();
  EXPECT_EQ(marks(), "0f 1f 4 7 8 9");
  EXPECT_TRUE(onion->hasMark(1, true));
  EXPECT_FALSE(onion->hasMark(1, false));
  EXPECT_TRUE(onion->hasMark(7, false));
  EXPECT_FALSE(onion->hasMark(7, true));
  goTo(6);
  EXPECT_EQ(marks(), "0f 1f 5 8 9 10");
}

TEST_F(ShellOnionSkinTest, SomethingElseEndsTheDrag) {
  goTo(5);
  onion->setOn(true);
  onion->press(7, false);
  goTo(6);
  EXPECT_FALSE(onion->isDragging());
  onion->press(8, false);
  onion->clear(Which::All);
  EXPECT_FALSE(onion->isDragging());
  onion->press(8, false);
  app.getCurrentOnionSkin()->notifyOnionSkinMaskChanged();
  EXPECT_FALSE(onion->isDragging());
}

TEST_F(ShellOnionSkinTest, WhereThereIsNoMark) {
  goTo(5);
  EXPECT_FALSE(onion->press(5, false));
  EXPECT_FALSE(onion->press(5, true));
  EXPECT_FALSE(onion->press(-1, true));
  Preferences::instance()->setValue(onionSkinEnabled, false);
  EXPECT_FALSE(onion->press(6, true));
  EXPECT_EQ(told, 0);
}

TEST_F(ShellOnionSkinTest, HowMuchIsSeen) {
  goTo(5);
  onion->setOn(true);
  std::vector<ShellOnionMark> all = onion->marks();
  ASSERT_EQ(all.size(), 3u);
  // the nearer, the more
  EXPECT_LT(all[0].opacity, all[1].opacity);
  EXPECT_LT(all[1].opacity, all[2].opacity);
  EXPECT_NEAR(all[2].opacity, 1 - OnionSkinMask::getOnionSkinFade(-1), 1e-9);
  // by the marks, not the frames
  onion->clear(Which::Moving);
  onion->press(0, false);
  onion->release();
  ASSERT_EQ(onion->marks().size(), 1u);
  EXPECT_NEAR(onion->marks()[0].opacity, all[2].opacity, 1e-9);

  EXPECT_TRUE(onion->setOpacity(onion->marks()[0], 0.5));
  EXPECT_EQ(marks(), "0(0.5)");
  EXPECT_TRUE(onion->setOpacity(onion->marks()[0], 7));
  EXPECT_EQ(marks(), "0(1)");
  EXPECT_TRUE(onion->setAutomatic(onion->marks()[0]));
  EXPECT_EQ(marks(), "0");
  ShellOnionMark none;
  none.row = 3;
  EXPECT_FALSE(onion->setOpacity(none, 0.5));
  none.isFixed = true;
  EXPECT_FALSE(onion->setAutomatic(none));
}

TEST_F(ShellOnionSkinTest, Clears) {
  goTo(5);
  const auto fill = [&] {
    onion->clear(Which::All);
    onion->setOn(true);
    onion->press(8, true);
    onion->release();
  };
  fill();
  EXPECT_EQ(marks(), "2 3 4 8f");
  onion->clear(Which::Fixed);
  EXPECT_EQ(marks(), "2 3 4");
  fill();
  onion->clear(Which::Moving);
  EXPECT_EQ(marks(), "8f");
  onion->clear(Which::All);
  EXPECT_EQ(marks(), "");
  EXPECT_FALSE(onion->isOn());
}

TEST_F(ShellOnionSkinTest, IsInThePicture) {
  const auto drawn = [this] {
    EXPECT_TRUE(viewport.draw());
    return picture();
  };
  app.getCurrentTool()->setTool(T_Brush);
  drawLine();
  goTo(1);
  viewport.invalidateAll();
  // the next drawing, on another place
  viewport.enter();
  press(100, 400);
  for (int i = 1; i <= 20; ++i) drag(100 + 10 * i, 400);
  release(300, 400);
  app.getCurrentTool()->setTool(T_Hand);
  ASSERT_NE(xsheet()->getCell(0, 0), xsheet()->getCell(1, 0));
  const auto differing = [](const TRaster32P &a, const TRaster32P &b) {
    int n = 0;
    for (int y = 0; y < a->getLy(); ++y)
      for (int x = 0; x < a->getLx(); ++x)
        n += a->pixels(y)[x] != b->pixels(y)[x];
    return n;
  };
  viewport.leave();
  const TRaster32P bare = drawn();
  onion->setOn(true);
  const TRaster32P with = drawn();
  EXPECT_GT(differing(bare, with), 200);

  // not while it plays, unless that is wanted; and it is as it was after
  ShellPlayback playback(app, nullptr);
  Preferences::instance()->setValue(rewindAfterPlayback, true);
  app.getCurrentFrame()->setPlaying(true);
  EXPECT_EQ(differing(bare, drawn()), 0);
  Preferences::instance()->setValue(onionSkinDuringPlayback, true);
  viewport.invalidateAll();
  EXPECT_EQ(differing(with, drawn()), 0);
  Preferences::instance()->setValue(onionSkinDuringPlayback, false);
  playback.stop();
  EXPECT_EQ(differing(with, drawn()), 0);
  EXPECT_TRUE(onion->isOn());

  onion->setOn(false);
  EXPECT_EQ(differing(bare, drawn()), 0);
}

}  // namespace
