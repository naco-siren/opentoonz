// Levels that come from a file into the cells (TLevelCmd::placeLoadedLevel()),
// and undoing that (known issues 232, 233).

#include "xsheet_cmds_env.h"

#include "toonz/levelset.h"
#include "toonz/tlevelcmd.h"
#include "toonz/txshcolumn.h"
#include "tvectorimage.h"

namespace {

class LoadedLevels : public XsheetCmds {
protected:
  void SetUp() override {
    XsheetCmds::SetUp();
    m_new = level(L"n");
    for (int f = 1; f <= 3; ++f)
      m_new->setFrame(TFrameId(f), new TVectorImage());
  }

  // where it went
  int load(int row, int col, const TLevelCmd::TLevelExposure &how = {},
           bool isNew = true) {
    m_columnHandle.setColumnIndex(col);
    TLevelCmd::placeLoadedLevel(m_new, isNew, TFilePath(), row, col, how,
                                m_ctx);
    EXPECT_EQ(m_columnHandle.getColumnIndex(), col);
    return col;
  }

  bool isThere() const { return scene()->getLevelSet()->hasLevel(L"n"); }

  TXshSimpleLevel *m_new = nullptr;
};

TEST_F(LoadedLevels, BeforeOthersInTheColumn) {
  put(0, "- - - - - a1 a2");
  const TXshSimpleLevelP alive(m_new);
  EXPECT_EQ(load(1, 0), 0);
  EXPECT_EQ(cells(0), "- n1 n2 n3 - a1 a2");
  EXPECT_EQ(history(), "Load Level  n");
  undo();
  EXPECT_EQ(cells(0), "- - - - - a1 a2");
  EXPECT_FALSE(isThere());
  redo();
  EXPECT_EQ(cells(0), "- n1 n2 n3 - a1 a2");
  EXPECT_TRUE(isThere());
}

TEST_F(LoadedLevels, BetweenOthersAndBehindThem) {
  put(0, "a1 - - - a2");
  EXPECT_EQ(load(1, 0, {}, false), 0);
  EXPECT_EQ(cells(0), "a1 n1 n2 n3 a2");
  EXPECT_EQ(load(6, 0, {}, false), 0);
  EXPECT_EQ(cells(0), "a1 n1 n2 n3 a2 - n1 n2 n3");
  EXPECT_EQ(m_xsh->getFrameCount(), 9);
  undo();
  EXPECT_EQ(cells(0), "a1 n1 n2 n3 a2");
  EXPECT_EQ(m_xsh->getFrameCount(), 5);
  undo();
  EXPECT_EQ(cells(0), "a1 - - - a2");
  EXPECT_TRUE(isThere());  // it was before
  redo();
  redo();
  EXPECT_EQ(cells(0), "a1 n1 n2 n3 a2 - n1 n2 n3");
}

TEST_F(LoadedLevels, ANewColumnWhereThereIsNoRoom) {
  put(0, "- - a1");
  put(1, "b1");
  EXPECT_EQ(load(0, 0, {}, false), 1);
  EXPECT_EQ(cells(0), "- - a1");
  EXPECT_EQ(cells(1), "n1 n2 n3");
  EXPECT_EQ(cells(2), "b1");
  undo();
  EXPECT_EQ(cells(1), "b1");
  redo();
  EXPECT_EQ(cells(1), "n1 n2 n3");
  EXPECT_EQ(cells(2), "b1");
}

TEST_F(LoadedLevels, ALockedColumnTakesNothing) {
  put(0, "a1");
  m_xsh->getColumn(0)->lock(true);
  EXPECT_EQ(load(4, 0, {}, false), 1);
  EXPECT_EQ(cells(0), "a1");
  EXPECT_EQ(cells(1), "- - - - n1 n2 n3");
  // nor a level that is created
  m_columnHandle.setColumnIndex(0);
  m_frameHandle.setFrame(6);
  TLevelCmd::TNewLevel level;
  level.type = PLI_XSHLEVEL;
  EXPECT_TRUE(TLevelCmd::needsNewColumn(level, m_ctx));
  m_xsh->getColumn(0)->lock(false);
  EXPECT_FALSE(TLevelCmd::needsNewColumn(level, m_ctx));
}

TEST_F(LoadedLevels, AsTheDialogSays) {
  put(0, "- - - - - - a1");
  TLevelCmd::TLevelExposure how;
  how.from = 2, how.to = 3;
  how.step = 2, how.inc = 1, how.count = 4;
  EXPECT_EQ(load(1, 0, how, false), 0);
  EXPECT_EQ(cells(0), "- n2 n2 n3 n3 - a1");
  undo();
  EXPECT_EQ(cells(0), "- - - - - - a1");
  redo();
  EXPECT_EQ(cells(0), "- n2 n2 n3 n3 - a1");
  undo();
  // more cells than the level has frames, and than there is room for
  how.count = 6;
  EXPECT_EQ(load(1, 0, how, false), 1);
  EXPECT_EQ(cells(0), "- - - - - - a1");
}

TEST_F(LoadedLevels, OnlyInTheScene) {
  put(0, "a1 a2");
  const TXshSimpleLevelP alive(m_new);
  TLevelCmd::addLoadedLevelUndo(m_new, true, TFilePath(), 0, 0, 0, false,
                                m_ctx);
  undo();
  EXPECT_FALSE(isThere());
  EXPECT_EQ(cells(0), "a1 a2");
  redo();
  EXPECT_TRUE(isThere());
  EXPECT_EQ(cells(0), "a1 a2");
}

}  // namespace
