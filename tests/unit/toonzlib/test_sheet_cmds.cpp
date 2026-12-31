// The commands on whole rows, on notes, marks and on what the columns and the
// sheet are (TSheetCmd), and the ones on cells that came with them, without Qt
// (step 10 of doc/nexttoonz_phase3_canvas.md). What the application does with
// them is pinned in the running application (tools/appdrive).

#include "xsheet_cmds_env.h"

#include "tnzsound.h"
#include "toutputproperties.h"
#include "tvectorimage.h"
#include "toonz/navigationtags.h"
#include "toonz/sceneproperties.h"
#include "toonz/tcamera.h"
#include "toonz/tcellcmd.h"
#include "toonz/tsheetcmd.h"
#include "toonz/tstageobject.h"
#include "toonz/tstageobjecttree.h"
#include "toonz/txshchildlevel.h"
#include "toonz/txshcolumn.h"
#include "toonz/txshlevelcolumn.h"
#include "toonz/txshsoundcolumn.h"
#include "toonz/txshsoundlevel.h"
#include "toonz/txshsoundtextcolumn.h"

#include <cmath>
#include <mutex>

namespace {

class SheetCmds : public XsheetCmds {
protected:
  void SetUp() override {
    XsheetCmds::SetUp();
    // frames 1 to 4
    for (int i = 1; i <= 4; ++i) {
      m_a->setFrame(TFrameId(i), new TVectorImage());
      m_b->setFrame(TFrameId(i), new TVectorImage());
    }
  }

  TStageObject *object(int col) const {
    return m_xsh->getStageObject(TStageObjectId::ColumnId(col));
  }
  static int historyCount() {
    return TUndoManager::manager()->getHistoryCount();
  }
};

}  // namespace

//-----------------------------------------------------------------------------
// rows

TEST_F(SheetCmds, AFrameIsInsertedAndRemovedInAllColumns) {
  put(0, "a1 a2 a3");
  put(1, "b1 - b3");
  object(0)->setKeyframeWithoutUndo(1);
  object(0)->setKeyframeWithoutUndo(2);

  TSheetCmd::insertFrame(1, m_ctx);
  EXPECT_EQ(cells(0), "a1 a2 a2 a3");
  EXPECT_EQ(cells(1), "b1 - - b3");
  EXPECT_TRUE(object(0)->isKeyframe(2));
  EXPECT_TRUE(object(0)->isKeyframe(3));
  EXPECT_FALSE(object(0)->isKeyframe(1));
  EXPECT_EQ(history(), "Insert Frame  at Frame 2");
  undo();
  EXPECT_EQ(cells(0), "a1 a2 a3");
  EXPECT_EQ(cells(1), "b1 - b3");
  EXPECT_TRUE(object(0)->isKeyframe(1));
  EXPECT_FALSE(object(0)->isKeyframe(3));

  TSheetCmd::removeFrames(1, 1, m_ctx);
  EXPECT_EQ(cells(0), "a1 a3");
  EXPECT_EQ(cells(1), "b1 b3");
  EXPECT_TRUE(object(0)->isKeyframe(1));
  EXPECT_FALSE(object(0)->isKeyframe(2));
  EXPECT_EQ(history(), "Remove Frame  at Frame 2");
  undo();
  EXPECT_EQ(cells(0), "a1 a2 a3");
  EXPECT_EQ(cells(1), "b1 - b3");
  EXPECT_TRUE(object(0)->isKeyframe(1));
  EXPECT_TRUE(object(0)->isKeyframe(2));

  EXPECT_TRUE(TSheetCmd::hasCells(1, 1, m_ctx));
  EXPECT_FALSE(TSheetCmd::hasCells(3, 9, m_ctx));
}

TEST_F(SheetCmds, TagsMoveWithTheRowsAndKeepTheirColour) {
  put(0, "a1 a2 a3 a4");
  NavigationTags *tags = m_xsh->getNavigationTags();
  const TPixel32 colour(10, 20, 30);
  tags->addTag(2, L"here");
  tags->setTagColor(2, colour);
  TSheetCmd::insertFrame(1, m_ctx);
  EXPECT_FALSE(tags->isTagged(2));
  EXPECT_TRUE(tags->isTagged(3));
  undo();
  EXPECT_TRUE(tags->isTagged(2));
  TSheetCmd::removeFrames(2, 2, m_ctx);
  EXPECT_FALSE(tags->isTagged(2));
  undo();
  ASSERT_TRUE(tags->isTagged(2));
  EXPECT_EQ(tags->getTagLabel(2), L"here");
  EXPECT_EQ(tags->getTagColor(2), colour);
}

//-----------------------------------------------------------------------------
// drawings

TEST_F(SheetCmds, TheNextDrawingAroundTheEnd) {
  put(0, "a1 a1 a4 - a2");
  EXPECT_TRUE(TSheetCmd::changeDrawings(0, 0, 2, 0, 1, m_ctx));
  EXPECT_EQ(cells(0), "a2 a2 a1 - a2");
  EXPECT_EQ(history(), "Change current drawing 1");
  undo();
  EXPECT_EQ(cells(0), "a1 a1 a4 - a2");
  EXPECT_TRUE(TSheetCmd::changeDrawings(0, 0, 0, 0, -1, m_ctx));
  EXPECT_EQ(cells(0), "a4 a1 a4 - a2");
  undo();

  // an empty cell goes with the one above, and is empty again afterwards
  EXPECT_TRUE(TSheetCmd::changeDrawings(3, 0, 3, 0, 1, m_ctx));
  undo();
  EXPECT_EQ(cells(0), "a1 a1 a4 - a2");

  const int count = historyCount();
  EXPECT_FALSE(TSheetCmd::changeDrawings(0, 5, 0, 5, 1, m_ctx));
  EXPECT_EQ(historyCount(), count);
}

TEST_F(SheetCmds, TheNextDrawingInTheWholeHold) {
  put(0, "a1 a1 a1 a2");
  EXPECT_TRUE(TSheetCmd::changeHeldDrawings(1, 0, 1, 0, 1, m_ctx));
  EXPECT_EQ(cells(0), "a1 a2 a2 a2");
  undo();
  EXPECT_EQ(cells(0), "a1 a1 a1 a2");
}

//-----------------------------------------------------------------------------
// columns

TEST_F(SheetCmds, NotesHaveTheirOwnColumn) {
  put(0, "a1");
  TSheetCmd::newNoteLevel(1, m_ctx);
  ASSERT_TRUE(m_xsh->getColumn(1)->getSoundTextColumn());
  EXPECT_EQ(history(), "New Note Level");
  undo();
  EXPECT_FALSE(m_xsh->getColumn(1) &&
               m_xsh->getColumn(1)->getSoundTextColumn());
  redo();
  EXPECT_TRUE(m_xsh->getColumn(1)->getSoundTextColumn());
  EXPECT_EQ(cells(0), "a1");
}

TEST_F(SheetCmds, EmptyColumnsAreRemoved) {
  put(0, "a1");
  put(3, "b1");
  std::set<int> asked;
  m_ctx.canDeleteColumns = [&](const std::set<int> &columns) {
    asked = columns;
    return false;
  };
  EXPECT_FALSE(TSheetCmd::removeEmptyColumns(m_ctx));
  EXPECT_EQ(asked, (std::set<int>{1, 2}));
  EXPECT_EQ(cells(3), "b1");
  m_ctx.canDeleteColumns = nullptr;
  EXPECT_TRUE(TSheetCmd::removeEmptyColumns(m_ctx));
  EXPECT_EQ(cells(1), "b1");
  undo();
  EXPECT_EQ(cells(3), "b1");
}

TEST_F(SheetCmds, ACellIsMarkedAndUnmarked) {
  put(0, "a1 a2");
  auto mark = [&]() {
    return m_xsh->getColumn(0)->getCellColumn()->getCellMark(1);
  };
  EXPECT_TRUE(TSheetCmd::setCellMark(1, 0, 3, m_ctx));
  EXPECT_EQ(mark(), 3);
  EXPECT_TRUE(TSheetCmd::setCellMark(1, 0, 3, m_ctx));
  EXPECT_EQ(mark(), -1);
  undo();
  EXPECT_EQ(mark(), 3);
  undo();
  EXPECT_EQ(mark(), -1);
  EXPECT_FALSE(TSheetCmd::setCellMark(1, 7, 3, m_ctx));
}

TEST_F(SheetCmds, TheMaskIsForVectors) {
  put(0, "a1");
  EXPECT_TRUE(TSheetCmd::toggleMask(0, m_ctx));
  EXPECT_TRUE(m_xsh->getColumn(0)->isMask());
  undo();
  EXPECT_FALSE(m_xsh->getColumn(0)->isMask());
  EXPECT_FALSE(TSheetCmd::toggleMask(4, m_ctx));
}

TEST_F(SheetCmds, AColumnIsLinkedAndRepeats) {
  put(0, "a1");
  put(1, "b1");
  const TStageObjectId id = TStageObjectId::ColumnId(0);
  EXPECT_TRUE(TSheetCmd::linkTo(id, TStageObjectId::ColumnId(1), m_ctx));
  EXPECT_EQ(m_xsh->getStageObjectParent(id), TStageObjectId::ColumnId(1));
  EXPECT_EQ(history(), "Change Pegbar");
  undo();
  EXPECT_EQ(m_xsh->getStageObjectParent(id), TStageObjectId::TableId);

  TSheetCmd::toggleCycle(id, m_ctx);
  EXPECT_TRUE(object(0)->isCycleEnabled());
  undo();
  EXPECT_FALSE(object(0)->isCycleEnabled());
}

TEST_F(SheetCmds, AnotherCameraInTheCameraColumn) {
  put(0, "a1");
  m_xsh->getStageObject(TStageObjectId::CameraId(1));
  EXPECT_EQ(m_xsh->getCameraColumnIndex(), 0);
  EXPECT_TRUE(TSheetCmd::setCameraColumn(1, m_ctx));
  EXPECT_EQ(m_xsh->getCameraColumnIndex(), 1);
  undo();
  EXPECT_EQ(m_xsh->getCameraColumnIndex(), 0);
  EXPECT_FALSE(TSheetCmd::setCameraColumn(0, m_ctx));
}

TEST_F(SheetCmds, ThePlayRange) {
  put(0, "a1 a2 a3 a4");
  auto range = [&]() {
    const TSheetCmd::PlayRange r = TSheetCmd::getPlayRange(m_ctx);
    return std::vector<int>{r.r0, r.r1, r.step};
  };
  const std::vector<int> none = range();
  EXPECT_GT(none[0], none[1]);
  TSheetCmd::PlayRange r;
  r.r0 = 1;
  r.r1 = 2;
  TSheetCmd::setPlayRange(r, m_ctx);
  EXPECT_EQ(range(), (std::vector<int>{1, 2, 1}));
  undo();
  EXPECT_EQ(range(), none);
  redo();
  EXPECT_EQ(range(), (std::vector<int>{1, 2, 1}));
}

//-----------------------------------------------------------------------------
// what the movie is

TEST_F(SheetCmds, TheCamerasSizeInPixels) {
  TCamera *camera = scene()->getCurrentCamera();
  camera->setRes(TDimension(1920, 1080));
  camera->setSize(TDimensionD(16, 9));
  camera->setInterestRect(TRect(1, 2, 30, 40));
  m_sceneHandle.setDirtyFlag(false);
  const int count = historyCount();
  m_changes       = 0;

  EXPECT_FALSE(TSheetCmd::setCameraRes(TDimension(1920, 1080), m_ctx));
  EXPECT_FALSE(TSheetCmd::setCameraRes(TDimension(0, 1080), m_ctx));
  EXPECT_FALSE(TSheetCmd::setCameraRes(TDimension(1920, -1), m_ctx));
  EXPECT_EQ(historyCount(), count);
  EXPECT_EQ(m_changes, 0);
  EXPECT_FALSE(m_sceneHandle.getDirtyFlag());

  EXPECT_TRUE(TSheetCmd::setCameraRes(TDimension(1080, 1920), m_ctx));
  EXPECT_EQ(camera->getRes(), TDimension(1080, 1920));
  EXPECT_EQ(camera->getDpi(), TPointD(120, 120));
  EXPECT_DOUBLE_EQ(camera->getSize().lx, 9);
  EXPECT_DOUBLE_EQ(camera->getSize().ly, 16);
  EXPECT_TRUE(camera->getInterestRect().isEmpty());
  EXPECT_EQ(history(), "Modify Camera Size  : 1920x1080  >  1080x1920");
  EXPECT_EQ(historyCount(), count + 1);
  EXPECT_EQ(m_changes, 1);
  EXPECT_TRUE(m_sceneHandle.getDirtyFlag());
  undo();
  EXPECT_EQ(camera->getRes(), TDimension(1920, 1080));
  EXPECT_EQ(camera->getSize(), TDimensionD(16, 9));
  EXPECT_EQ(camera->getInterestRect(), TRect(1, 2, 30, 40));
  EXPECT_EQ(m_changes, 2);
  redo();
  EXPECT_EQ(camera->getRes(), TDimension(1080, 1920));
  EXPECT_EQ(m_changes, 3);
}

// Pixels that are not square stay as they are, and it is the current camera's
// size also when that is another one afterwards.
TEST_F(SheetCmds, TheSizeOfTheCameraThatWasTheCurrentOne) {
  TStageObjectTree *objects   = m_xsh->getStageObjectTree();
  const TStageObjectId second = TStageObjectId::CameraId(1);
  TCamera *camera             = m_xsh->getStageObject(second)->getCamera();
  camera->setRes(TDimension(720, 576));
  camera->setSize(TDimensionD(12, 9));
  const TPointD dpi = camera->getDpi();
  objects->setCurrentCameraId(second);
  EXPECT_TRUE(TSheetCmd::setCameraRes(TDimension(360, 288), m_ctx));
  EXPECT_NEAR(camera->getDpi().x, dpi.x, 1e-9);
  EXPECT_NEAR(camera->getDpi().y, dpi.y, 1e-9);
  objects->setCurrentCameraId(TStageObjectId::CameraId(0));
  const TDimension first = scene()->getCurrentCamera()->getRes();
  undo();
  EXPECT_EQ(camera->getRes(), TDimension(720, 576));
  EXPECT_EQ(scene()->getCurrentCamera()->getRes(), first);
}

TEST_F(SheetCmds, TheFrameRate) {
  put(0, "a1 a2 a3");
  TOutputProperties *output = scene()->getProperties()->getOutputProperties();
  output->setFrameRate(24);
  m_sceneHandle.setDirtyFlag(false);
  const int count = historyCount();
  m_changes       = 0;
  for (double rate : {24.0, 0.0, 0.5, -12.0, 100.5, std::nan("")})
    EXPECT_FALSE(TSheetCmd::setFrameRate(rate, m_ctx)) << rate;
  EXPECT_EQ(historyCount(), count);
  EXPECT_EQ(m_changes, 0);
  EXPECT_FALSE(m_sceneHandle.getDirtyFlag());

  EXPECT_TRUE(TSheetCmd::setFrameRate(23.976, m_ctx));
  EXPECT_EQ(output->getFrameRate(), 23.976);
  EXPECT_EQ(history(), "Modify Frame Rate  : 24  >  23.976");
  EXPECT_TRUE(m_sceneHandle.getDirtyFlag());
  EXPECT_EQ(m_changes, 1);
  EXPECT_TRUE(TSheetCmd::setFrameRate(100, m_ctx));
  EXPECT_EQ(history(), "Modify Frame Rate  : 23.976  >  100");
  EXPECT_EQ(cells(0), "a1 a2 a3");
  undo();
  undo();
  EXPECT_EQ(output->getFrameRate(), 24);
  redo();
  EXPECT_EQ(output->getFrameRate(), 23.976);
}

// The sound is at the same time, and where it was when that is undone, though
// its frames were rounded: in the sheet and in one inside it.
TEST_F(SheetCmds, TheFrameRateMovesTheSound) {
  static std::once_flag soundIo;
  std::call_once(soundIo, initSoundIo);
  scene()->getProperties()->getOutputProperties()->setFrameRate(24);
  TXshSoundLevelP tone = new TXshSoundLevel(L"tone");  // of a second
  tone->setType(SND_XSHLEVEL);
  tone->setFrameRate(24);
  tone->loadSoundTrack(nexttoonz_test::fixturePath("extras/tone_440hz.wav"));
  TXshChildLevel *child =
      scene()->createNewLevel(CHILD_XSHLEVEL, L"child")->getChildLevel();
  TXsheet *inside = child->getXsheet();
  put(0, "a1 a2 a3");
  m_xsh->setCell(0, 1, cell(child, 1));
  const auto putSound = [&](TXsheet *xsh, int col, int row, int from, int to) {
    for (int f = from; f <= to; ++f)
      ASSERT_TRUE(
          xsh->setCell(row + f - from, col, cell(tone.getPointer(), f)));
  };
  putSound(m_xsh, 2, 25, 0, 23);
  putSound(m_xsh, 2, 49, 5, 11);
  putSound(inside, 0, 7, 3, 23);
  m_xsh->updateFrameCount();
  const auto sound = [&]() {
    std::string s;
    for (TXsheet *xsh : {m_xsh, inside}) {
      TXshSoundColumn *column =
          xsh->getColumn(xsh == m_xsh ? 2 : 0)->getSoundColumn();
      for (int r = 0, r0, r1; r <= column->getMaxFrame(); ++r) {
        if (!column->getLevelRange(r, r0, r1)) continue;
        s += std::to_string(r0) + "-" + std::to_string(r1) + ":" +
             std::to_string(column->getCell(r0).getFrameId().getNumber()) +
             "-" +
             std::to_string(column->getCell(r1).getFrameId().getNumber()) + " ";
        r = r1;
      }
      s += "| ";
    }
    return s + std::to_string(m_xsh->getFrameCount());
  };
  const std::string before = "25-48:0-23 49-55:5-11 | 7-27:3-23 | 56";
  ASSERT_EQ(sound(), before);

  EXPECT_TRUE(TSheetCmd::setFrameRate(12, m_ctx));
  const std::string after = sound();
  EXPECT_EQ(after, "13-24:0-11 25-27:3-5 | 4-13:2-11 | 28");
  undo();
  EXPECT_EQ(sound(), before);
  redo();
  EXPECT_EQ(sound(), after);
  EXPECT_TRUE(TSheetCmd::setFrameRate(29.97, m_ctx));
  undo();
  EXPECT_EQ(sound(), after);
  undo();
  EXPECT_EQ(sound(), before);
}

//-----------------------------------------------------------------------------
// cells

TEST_F(SheetCmds, CellsAreStretched) {
  put(0, "a1 a2 a3 a4 b1");
  put(1, "b1 b2 b3 b4 a1");
  std::vector<std::vector<int>> selected;
  m_ctx.moveCellSelection = [&](int r0, int c0, int r1, int c1) {
    selected.push_back({r0, c0, r1, c1});
  };
  EXPECT_TRUE(TCellCmd::timeStretch(0, 0, 3, 0, 8, 0, 0, m_ctx));
  EXPECT_EQ(cells(0), "a1 a1 a2 a2 a3 a3 a4 a4 b1");
  EXPECT_EQ(cells(1), "b1 b2 b3 b4 a1");
  EXPECT_EQ(history(), "Time Stretch");
  undo();
  EXPECT_EQ(cells(0), "a1 a2 a3 a4 b1");
  EXPECT_EQ(selected,
            (std::vector<std::vector<int>>{{0, 0, 7, 0}, {0, 0, 3, 0}}));

  EXPECT_TRUE(TCellCmd::timeStretch(0, 0, 3, 1, 2, 0, -1, m_ctx));
  EXPECT_EQ(cells(0), "a1 a3 b1");
  EXPECT_EQ(cells(1), "b1 b3 a1");
  undo();
  EXPECT_EQ(cells(0), "a1 a2 a3 a4 b1");
  EXPECT_EQ(cells(1), "b1 b2 b3 b4 a1");
  EXPECT_EQ(selected.size(), 2u);

  EXPECT_FALSE(TCellCmd::timeStretch(0, 0, 3, 0, 4, 0, 0, m_ctx));
  EXPECT_FALSE(TCellCmd::timeStretch(0, 0, 3, 0, 0, 0, 0, m_ctx));
}

// It read behind the last of the cells since OpenToonz rounded instead of
// taking the whole part.
TEST_F(SheetCmds, StretchedCellsAreTheOnesThereWere) {
  for (int rows = 3; rows <= 9; ++rows) {
    put(0, "a1 a2");
    TCellCmd::timeStretch(0, 0, 1, 0, rows, 0, 0, m_ctx);
    std::string expected;
    for (int i = 0; i < rows; ++i)
      expected += std::string(i ? " " : "") + (i * 2 < rows ? "a1" : "a2");
    EXPECT_EQ(cells(0), expected);
    undo();
    EXPECT_EQ(cells(0), "a1 a2");
  }
}

TEST_F(SheetCmds, CellsAreRepeated) {
  put(0, "a1 a2 b1");
  EXPECT_TRUE(TCellCmd::repeatCells(0, 0, 1, 0, 4, m_ctx));
  EXPECT_EQ(cells(0), "a1 a2 a1 a2 a1 b1");
  EXPECT_EQ(history(), "Duplicate");
  undo();
  EXPECT_EQ(cells(0), "a1 a2 b1");
  EXPECT_FALSE(TCellCmd::repeatCells(0, 0, 1, 0, 1, m_ctx));
}

TEST_F(SheetCmds, NumbersAreWritten) {
  put(0, "a1 a1 a1 a1 a1");
  TCellCmd::AutoInput input;
  input.from      = 1;
  input.to        = 3;
  input.increment = 0;
  input.step      = 2;
  EXPECT_EQ(TCellCmd::autoInputNumbers(input, {0}, {m_a}, 0, 4, true, m_ctx),
            6);
  EXPECT_EQ(cells(0), "a1 a1 a2 a2 a3");
  EXPECT_EQ(history(), "Auto Input Cell Numbers : Overwrite");
  undo();
  EXPECT_EQ(cells(0), "a1 a1 a1 a1 a1");

  // backwards, with a gap, inserted
  input.from     = 3;
  input.to       = 2;
  input.step     = 1;
  input.interval = 1;
  EXPECT_EQ(TCellCmd::autoInputNumbers(input, {0}, {m_a}, 1, 4, false, m_ctx),
            3);
  EXPECT_EQ(cells(0), "a1 a3 - a2 a1 a1 a1 a1");
  EXPECT_EQ(history(), "Auto Input Cell Numbers : Insert");
  undo();
  EXPECT_EQ(cells(0), "a1 a1 a1 a1 a1");

  input.from = 20;
  input.to   = 30;
  EXPECT_EQ(TCellCmd::autoInputNumbers(input, {0}, {m_a}, 1, 4, false, m_ctx),
            0);
}

// The other level's frames are used up; it used to throw.
TEST_F(SheetCmds, NumbersOfALevelThatHasNoneOfThem) {
  put(0, "a1 a1");
  put(1, "b1 b1");
  m_a->setFrame(TFrameId(7), new TVectorImage());
  TCellCmd::AutoInput input;
  input.from = 7;
  input.to   = 7;
  EXPECT_EQ(
      TCellCmd::autoInputNumbers(input, {0, 1}, {m_a, m_b}, 0, 1, true, m_ctx),
      1);
  EXPECT_EQ(cells(0), "a7 a1");
  EXPECT_EQ(cells(1), "b1 b1");
}
