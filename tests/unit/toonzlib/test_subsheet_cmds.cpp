// The commands on sub-xsheets without Qt (step 10 of
// doc/nexttoonz_phase3_canvas.md): TSubsheetCmd. What the application does
// with them, and what it asks before, is pinned in the running application
// (tools/appdrive).

#include "xsheet_cmds_env.h"

#include "tfx.h"
#include "toonz/childstack.h"
#include "toonz/fxdag.h"
#include "toonz/levelset.h"
#include "toonz/tcamera.h"
#include "toonz/tcolumnfx.h"
#include "toonz/tcolumnfxset.h"
#include "toonz/tstageobject.h"
#include "toonz/tstageobjecttree.h"
#include "toonz/tsubsheetcmd.h"
#include "toonz/txshchildlevel.h"
#include "toonz/txshcolumn.h"

namespace {

class SubsheetCmds : public XsheetCmds {
protected:
  // of the sheet that is open
  TXsheet *sheet() const { return m_xsheetHandle.getXsheet(); }

  TXsheet *child(int row, int col) const {
    TXshChildLevel *level = m_xsh->getCell(row, col).getChildLevel();
    return level ? level->getXsheet() : nullptr;
  }

  static std::string cells(TXsheet *xsh, int col) {
    std::string s;
    int r0, r1;
    if (!xsh || !xsh->getCellRange(col, r0, r1)) return s;
    for (int r = 0; r <= r1; ++r) {
      TXshCell c = xsh->getCell(r, col);
      if (r) s += ' ';
      if (c.isEmpty())
        s += "-";
      else
        s += (c.getChildLevel() ? std::string("sub")
                                : ::to_string(c.m_level->getName())) +
             std::to_string(c.m_frameId.getNumber());
    }
    return s;
  }
  std::string cells(int col) const { return cells(m_xsh, col); }

  static TStageObjectId parent(TXsheet *xsh, int col) {
    return xsh->getStageObjectParent(TStageObjectId::ColumnId(col));
  }
};

const TStageObjectId Peg = TStageObjectId::PegbarId(0);

}  // namespace

//-----------------------------------------------------------------------------
// open, close

TEST_F(SubsheetCmds, ASheetIsOpenedAndLeft) {
  put(0, "a1");
  put(1, "b1");
  // neither a drawing nor an empty cell has one
  EXPECT_FALSE(TSubsheetCmd::open(0, 0, 0, 0, m_ctx));
  EXPECT_FALSE(TSubsheetCmd::open(0, 5, 0, 5, m_ctx));
  EXPECT_FALSE(TSubsheetCmd::open(0, 0, 0, 0, m_ctx).error.empty());

  TSubsheetCmd::collapseColumns({1}, false, m_ctx);
  EXPECT_TRUE(TSubsheetCmd::open(0, 0, 0, 1, m_ctx));
  TXsheet *sub = child(0, 1);
  ASSERT_TRUE(sub);
  EXPECT_EQ(sheet(), sub);
  undo();
  EXPECT_EQ(sheet(), m_xsh);
  redo();
  EXPECT_EQ(sheet(), sub);

  EXPECT_TRUE(TSubsheetCmd::close(1, m_ctx));
  EXPECT_EQ(sheet(), m_xsh);
  EXPECT_EQ(m_columnHandle.getColumnIndex(), 1);
  EXPECT_EQ(history(), "Close SubXsheet");
  undo();
  EXPECT_EQ(sheet(), sub);
  redo();
  EXPECT_EQ(sheet(), m_xsh);
  EXPECT_FALSE(TSubsheetCmd::close(1, m_ctx));
}

TEST_F(SubsheetCmds, TheSheetOfTheSelectedCellsOrColumn) {
  put(0, "a1 a2 a3");
  put(1, "b1");
  ASSERT_TRUE(TSubsheetCmd::collapseColumns({0}, false, m_ctx));
  ASSERT_EQ(cells(0), "sub1 sub2 sub3");
  TXsheet *sub = child(0, 0);

  // the frame that the cell shows
  EXPECT_TRUE(TSubsheetCmd::open(1, 0, 2, 0, m_ctx));
  EXPECT_EQ(sheet(), sub);
  EXPECT_EQ(m_frameHandle.getFrameIndex(), 1);
  // again after undoing, wherever the current cell is
  undo();
  m_frameHandle.setFrameIndex(5);
  m_columnHandle.setColumnIndex(1);
  redo();
  EXPECT_EQ(sheet(), sub);
  TSubsheetCmd::close(9, m_ctx);
  EXPECT_EQ(sheet(), m_xsh);

  m_frameHandle.setFrame(2);
  EXPECT_TRUE(TSubsheetCmd::open({0}, m_ctx));
  EXPECT_EQ(sheet(), sub);
  EXPECT_EQ(m_frameHandle.getFrameIndex(), 2);
}

//-----------------------------------------------------------------------------
// collapse

TEST_F(SubsheetCmds, ColumnsAreCollapsed) {
  put(0, "a1 a2 a3");
  put(1, "b1");
  put(2, "b2 b2");
  std::set<int> selected;
  m_ctx.moveColumnSelection = [&](const std::set<int> &c) { selected = c; };

  EXPECT_TRUE(TSubsheetCmd::collapseColumns({0, 2}, false, m_ctx));
  EXPECT_EQ(cells(0), "sub1 sub2 sub3");
  EXPECT_EQ(cells(1), "b1");
  EXPECT_EQ(cells(2), "");
  EXPECT_EQ(cells(child(0, 0), 0), "a1 a2 a3");
  EXPECT_EQ(cells(child(0, 0), 1), "b2 b2");
  EXPECT_EQ(m_changes, 1);
  EXPECT_EQ(history(), "Collapse");

  undo();
  EXPECT_EQ(cells(0), "a1 a2 a3");
  EXPECT_EQ(cells(1), "b1");
  EXPECT_EQ(cells(2), "b2 b2");
  EXPECT_EQ(selected, (std::set<int>{0, 2}));
  redo();
  EXPECT_EQ(cells(0), "sub1 sub2 sub3");
  EXPECT_EQ(cells(1), "b1");
  EXPECT_EQ(selected, (std::set<int>{0}));

  EXPECT_FALSE(TSubsheetCmd::collapseColumns({}, false, m_ctx));
}

TEST_F(SubsheetCmds, ThePegbarsGoWithTheColumnsOrNot) {
  put(0, "a1 a2");
  EXPECT_FALSE(TSubsheetCmd::hasPegbars({0}, m_ctx));
  m_xsh->getStageObject(Peg);
  m_xsh->setStageObjectParent(TStageObjectId::ColumnId(0), Peg);
  EXPECT_TRUE(TSubsheetCmd::hasPegbars({0}, m_ctx));

  TSubsheetCmd::collapseColumns({0}, true, m_ctx);
  EXPECT_EQ(parent(child(0, 0), 0), Peg);
  EXPECT_EQ(parent(m_xsh, 0), TStageObjectId::TableId);
  undo();
  EXPECT_EQ(parent(m_xsh, 0), Peg);

  TSubsheetCmd::collapseColumns({0}, false, m_ctx);
  EXPECT_EQ(parent(child(0, 0), 0), TStageObjectId::TableId);
}

TEST_F(SubsheetCmds, TheSheetHasTheCamerasSize) {
  put(0, "a1");
  TCamera *camera =
      m_xsh->getStageObject(TStageObjectId::CameraId(0))->getCamera();
  camera->setRes(TDimension(321, 123));
  TSubsheetCmd::collapseColumns({0}, false, m_ctx);
  EXPECT_EQ(child(0, 0)
                ->getStageObject(TStageObjectId::CameraId(0))
                ->getCamera()
                ->getRes(),
            TDimension(321, 123));
}

TEST_F(SubsheetCmds, StageObjectsAreCollapsed) {
  put(0, "a1");
  put(1, "b1");
  m_xsh->getStageObject(Peg);
  m_xsh->setStageObjectParent(TStageObjectId::ColumnId(0), Peg);
  // the column of the sub-xsheet hangs where the collapsed ones hung
  EXPECT_TRUE(
      TSubsheetCmd::collapseObjects({TStageObjectId::ColumnId(0)}, m_ctx));
  EXPECT_EQ(cells(0), "sub1");
  EXPECT_EQ(parent(m_xsh, 0), Peg);
  undo();
  EXPECT_EQ(cells(0), "a1");
  EXPECT_EQ(parent(m_xsh, 0), Peg);

  // no column
  EXPECT_FALSE(TSubsheetCmd::collapseObjects({Peg}, m_ctx));
}

TEST_F(SubsheetCmds, FxsAreCollapsed) {
  put(0, "a1");
  put(1, "b1");
  TFx *column = m_xsh->getColumn(0)->getFx();
  EXPECT_TRUE(TSubsheetCmd::collapseFxs({column}, false, m_ctx));
  EXPECT_EQ(cells(0), "sub1");
  EXPECT_EQ(cells(1), "b1");
  EXPECT_EQ(history(), "Collapse (Fx)");
  undo();
  EXPECT_EQ(cells(0), "a1");
  redo();
  EXPECT_EQ(cells(0), "sub1");

  std::set<int> columns;
  std::set<TFx *> others;
  FxDag *dag = m_xsh->getFxDag();
  TSubsheetCmd::getColumnsAndFxs(
      std::vector<TFx *>{m_xsh->getColumn(1)->getFx(), dag->getXsheetFx(),
                         dag->getOutputFx(0)},
      columns, others);
  EXPECT_EQ(columns, (std::set<int>{1}));
  EXPECT_TRUE(others.empty());
  EXPECT_FALSE(TSubsheetCmd::collapseFxs({dag->getXsheetFx()}, false, m_ctx));
}

//-----------------------------------------------------------------------------
// explode

TEST_F(SubsheetCmds, ASubsheetIsExploded) {
  put(0, "a1 a2");
  put(1, "b1");
  put(2, "b3");
  TSubsheetCmd::collapseColumns({0, 1}, false, m_ctx);
  ASSERT_EQ(cells(0), "sub1 sub2");
  EXPECT_TRUE(TSubsheetCmd::doesExplodeRemoveColumn(0, 0, m_ctx));
  EXPECT_FALSE(TSubsheetCmd::doesExplodeRemoveColumn(0, 1, m_ctx));

  EXPECT_TRUE(TSubsheetCmd::explode(0, 0, false, m_ctx));
  EXPECT_EQ(cells(0), "a1 a2");
  EXPECT_EQ(cells(1), "b1");
  EXPECT_EQ(cells(2), "b3");
  EXPECT_EQ(parent(m_xsh, 0), TStageObjectId::TableId);
  EXPECT_EQ(history(), "Explode");
  undo();
  EXPECT_EQ(cells(0), "sub1 sub2");
  EXPECT_EQ(cells(1), "b3");
  redo();
  EXPECT_EQ(cells(0), "a1 a2");
  EXPECT_EQ(cells(1), "b1");
  EXPECT_EQ(cells(2), "b3");

  EXPECT_FALSE(TSubsheetCmd::explode(0, 0, false, m_ctx));
}

TEST_F(SubsheetCmds, TheTableOfAnExplodedSheetIsAPegbar) {
  put(0, "a1");
  TSubsheetCmd::collapseColumns({0}, false, m_ctx);
  EXPECT_TRUE(TSubsheetCmd::explode(0, 0, true, m_ctx));
  EXPECT_EQ(cells(0), "a1");
  const TStageObjectId peg = parent(m_xsh, 0);
  EXPECT_TRUE(peg.isPegbar());
  undo();
  EXPECT_FALSE(m_xsh->getStageObjectTree()->getStageObject(peg, false));
  redo();
  EXPECT_EQ(parent(m_xsh, 0), peg);
}

TEST_F(SubsheetCmds, TheOtherLevelsOfTheColumnStay) {
  put(0, "a1 a2");
  TSubsheetCmd::collapseColumns({0}, false, m_ctx);
  m_xsh->setCell(2, 0, cell(m_b, 1));
  ASSERT_EQ(cells(0), "sub1 sub2 b1");
  EXPECT_FALSE(TSubsheetCmd::doesExplodeRemoveColumn(0, 0, m_ctx));

  EXPECT_TRUE(TSubsheetCmd::explode(0, 0, false, m_ctx));
  EXPECT_EQ(cells(0), "- - b1");
  EXPECT_EQ(cells(1), "a1 a2");
  undo();
  EXPECT_EQ(cells(0), "sub1 sub2 b1");
  EXPECT_EQ(cells(1), "");
  redo();
  EXPECT_EQ(cells(0), "- - b1");
  EXPECT_EQ(cells(1), "a1 a2");
}

TEST_F(SubsheetCmds, TheInterfaceHearsWhereTheContentsWent) {
  put(0, "a1");
  std::vector<bool> isNew;
  std::vector<std::pair<TXsheet *, TXsheet *>> moves;
  std::vector<TStageObjectId> where;
  m_ctx.contentsMoved =
      [&](TXsheet *from, TXsheet *to, bool toNew,
          const std::map<TStageObjectId, TStageObjectId> &objects,
          const std::map<TFx *, TFx *> &fxs) {
        isNew.push_back(toNew);
        moves.push_back(std::make_pair(from, to));
        where.push_back(objects.at(TStageObjectId::ColumnId(0)));
        EXPECT_FALSE(fxs.empty());
      };
  TSubsheetCmd::collapseColumns({0}, false, m_ctx);
  TXsheet *sub = child(0, 0);
  TSubsheetCmd::explode(0, 0, false, m_ctx);
  EXPECT_EQ(isNew, (std::vector<bool>{true, false}));
  EXPECT_EQ(moves[0], std::make_pair(m_xsh, sub));
  EXPECT_EQ(moves[1], std::make_pair(sub, m_xsh));
  EXPECT_EQ(where[1], TStageObjectId::ColumnId(0));
}

//-----------------------------------------------------------------------------
// resequence, clone

TEST_F(SubsheetCmds, TheFramesInOrder) {
  put(0, "a1 a2 a3");
  TSubsheetCmd::collapseColumns({0}, false, m_ctx);
  EXPECT_TRUE(TSubsheetCmd::isSubsheetColumn(0, m_ctx));
  EXPECT_FALSE(TSubsheetCmd::isSubsheetColumn(1, m_ctx));
  m_xsh->clearCells(1, 0);
  m_xsh->setCell(3, 0, m_xsh->getCell(0, 0));
  ASSERT_EQ(cells(0), "sub1 - sub3 sub1");

  EXPECT_TRUE(TSubsheetCmd::resequence(0, m_ctx));
  EXPECT_EQ(cells(0), "sub1 sub2 sub3");
  EXPECT_EQ(history(), "Resequence :  Col1");
  undo();
  EXPECT_EQ(cells(0), "sub1 - sub3 sub1");
  redo();
  EXPECT_EQ(cells(0), "sub1 sub2 sub3");

  put(1, "a1");
  EXPECT_FALSE(TSubsheetCmd::resequence(1, m_ctx));
}

TEST_F(SubsheetCmds, ACloneHasTheSameLevels) {
  put(0, "a1 a2");
  put(1, "b1");
  TSubsheetCmd::collapseColumns({0}, false, m_ctx);
  EXPECT_TRUE(TSubsheetCmd::clone(0, false, m_ctx));
  EXPECT_EQ(cells(0), "sub1 sub2");
  EXPECT_EQ(cells(1), "sub1 sub2");
  EXPECT_EQ(cells(2), "b1");
  EXPECT_NE(child(0, 0), child(0, 1));
  EXPECT_EQ(cells(child(0, 1), 0), "a1 a2");
  EXPECT_EQ(child(0, 1)->getCell(0, 0).getSimpleLevel(), m_a);
  EXPECT_EQ(history(), "Clone Sub-xsheet :  Col2");
  undo();
  EXPECT_EQ(cells(1), "b1");
  redo();
  EXPECT_EQ(cells(1), "sub1 sub2");
  EXPECT_EQ(cells(2), "b1");
}

TEST_F(SubsheetCmds, AFullCloneHasCopiesOfTheLevels) {
  put(0, "a1 a2");
  TSubsheetCmd::collapseColumns({0}, false, m_ctx);
  // a sub-xsheet in it
  TSubsheetCmd::collapseColumns({0}, false, m_ctx);
  const int levels = scene()->getLevelSet()->getLevelCount();

  EXPECT_TRUE(TSubsheetCmd::clone(0, true, m_ctx));
  TXshChildLevel *inner = child(0, 1)->getCell(0, 0).getChildLevel();
  ASSERT_TRUE(inner);
  EXPECT_NE(inner, child(0, 0)->getCell(0, 0).getChildLevel());
  TXshSimpleLevel *copy = inner->getXsheet()->getCell(0, 0).getSimpleLevel();
  ASSERT_TRUE(copy);
  EXPECT_NE(copy, m_a);
  EXPECT_EQ(copy->getName(), L"a_clone");
  EXPECT_EQ(scene()->getLevelSet()->getLevelCount(), levels + 3);
  EXPECT_EQ(history(), "Full Clone Sub-xsheet :  Col2");
  undo();
  EXPECT_EQ(scene()->getLevelSet()->getLevelCount(), levels);
  redo();
  EXPECT_EQ(scene()->getLevelSet()->getLevelCount(), levels + 3);
}
