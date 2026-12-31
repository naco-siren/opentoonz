// The commands of the menus go to what is selected (ShellCommands): cells of
// the timeline, or whatever else is a selection.

#include "shell_test_env.h"

#include "shell/shellcommands.h"

#include "toonz/toonzscene.h"
#include "toonz/tselection.h"
#include "toonz/txshcell.h"
#include "toonz/txshsimplelevel.h"

#include "tundo.h"
#include "tvectorimage.h"

using namespace shell_test;

namespace {

// As the ones of the tools
class Strokes final : public TSelection {
public:
  int deleted = 0;
  bool isEmpty() const override { return false; }
  void selectNone() override {}
  void enableCommands() override {
    enableCommand(this, "MI_Clear", &Strokes::remove);
  }
  void remove() { ++deleted; }
};

class ShellCommandsTest : public ShellTest {
public:
  ShellTimeline line{app, nullptr};
  ShellLayers layers{app};
  ShellCommands commands{app, line, layers};
  Strokes strokes;

  void SetUp() override {
    ShellTest::SetUp();
    asked.answer = DocumentHost::Answer::DontSave;
    TXshLevel *level =
        app.getCurrentScene()->getScene()->createNewLevel(PLI_XSHLEVEL, L"a");
    for (int i = 1; i <= 3; ++i) {
      level->getSimpleLevel()->setFrame(TFrameId(i), new TVectorImage);
      xsheet()->setCell(i - 1, 0, TXshCell(level, TFrameId(i)));
    }
    xsheet()->updateFrameCount();
    app.getCurrentXsheet()->notifyXsheetChanged();
  }
  void TearDown() override {
    strokes.makeNotCurrent();
    ShellTest::TearDown();
  }
  void select(int r0, int r1) {
    ASSERT_TRUE(line.press(ShellTimeline::Grip::Cell, r0, 0));
    line.drag(r1, 0);
    line.release();
  }
  std::string cells() const {
    std::string s;
    for (int r = 0; r < xsheet()->getFrameCount(); ++r) {
      const TXshCell cell = xsheet()->getCell(r, 0);
      s += cell.isEmpty() ? "-" : std::to_string(cell.m_frameId.getNumber());
    }
    return s;
  }
};

TEST_F(ShellCommandsTest, NothingIsSelected) {
  for (const char *id : {"MI_Cut", "MI_Paste", "MI_Clear", "MI_Reframe2"}) {
    EXPECT_FALSE(commands.isEnabled(id)) << id;
    EXPECT_FALSE(commands.execute(id)) << id;
  }
  EXPECT_EQ("123", cells());
}

TEST_F(ShellCommandsTest, AreForTheCellsThatAreSelected) {
  select(0, 2);
  EXPECT_FALSE(commands.isEnabled("MI_Group"));
  EXPECT_TRUE(commands.execute("MI_Reframe2"));
  EXPECT_EQ("112233", cells());
  // (what is selected stays as long as it was)
  select(0, 5);
  EXPECT_TRUE(commands.execute("MI_IncreaseStep"));
  EXPECT_EQ("111222333", cells());
  EXPECT_TRUE(commands.execute("MI_DecreaseStep"));
  EXPECT_EQ("112233", cells());
  EXPECT_TRUE(commands.execute("MI_Reframe4"));
  EXPECT_EQ("111122223333", cells());
  select(0, 11);
  EXPECT_TRUE(commands.execute("MI_Reframe1"));
  EXPECT_EQ("123", cells());

  select(0, 1);
  EXPECT_TRUE(commands.execute("MI_Copy"));
  select(2, 2);
  EXPECT_TRUE(commands.execute("MI_Paste"));
  EXPECT_EQ("12123", cells());
  select(3, 3);
  EXPECT_TRUE(commands.execute("MI_Insert"));
  EXPECT_EQ("121-23", cells());
  select(4, 5);
  EXPECT_TRUE(commands.execute("MI_Cut"));
  EXPECT_EQ("121", cells());
  select(0, 0);
  EXPECT_TRUE(commands.execute("MI_Clear"));
  EXPECT_EQ("-21", cells());

  while (TUndoManager::manager()->undo()) {
  }
  EXPECT_EQ("123", cells());
}

TEST_F(ShellCommandsTest, AreForAnotherSelectionWhenThatIsTheCurrentOne) {
  select(0, 2);
  strokes.makeCurrent();
  EXPECT_TRUE(commands.isEnabled("MI_Clear"));
  EXPECT_FALSE(commands.isEnabled("MI_Reframe2"));
  EXPECT_TRUE(commands.execute("MI_Clear"));
  EXPECT_FALSE(commands.execute("MI_Reframe2"));
  EXPECT_EQ(1, strokes.deleted);
  EXPECT_EQ("123", cells());

  select(1, 1);
  EXPECT_TRUE(commands.execute("MI_Clear"));
  EXPECT_EQ(1, strokes.deleted);
  EXPECT_EQ("1-3", cells());
}

}  // namespace
