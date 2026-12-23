// The editing commands on cells, columns and the scene's levels, without Qt
// (steps 21b, 21c, 21e of doc/nexttoonz_core_noqt.md): TCellCmd, TColumnCmd,
// TLevelCmd, and dragging cells. What the application does with them is pinned in the running
// application (tools/appdrive).

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "tfx.h"
#include "tfxutil.h"
#include "tnzsound.h"
#include "toutputproperties.h"
#include "trasterfx.h"
#include "tundo.h"
#include "toonz/celldatacore.h"
#include "toonz/fxdag.h"
#include "toonz/levelset.h"
#include "toonz/sceneproperties.h"
#include "toonz/stageobjectsdatacore.h"
#include "toonz/tcellcmd.h"
#include "toonz/tcelldrag.h"
#include "toonz/tcolumncmd.h"
#include "toonz/tcolumnfx.h"
#include "toonz/tcolumnfxset.h"
#include "toonz/tcolumnhandlecore.h"
#include "toonz/tfxhandlecore.h"
#include "toonz/tlevelcmd.h"
#include "toonz/tobjecthandlecore.h"
#include "toonz/toonzscene.h"
#include "toonz/tproject.h"
#include "toonz/tscenehandlecore.h"
#include "toonz/tstageobject.h"
#include "toonz/txsheet.h"
#include "toonz/txsheethandlecore.h"
#include "toonz/txshcell.h"
#include "toonz/txshchildlevel.h"
#include "toonz/txshcolumn.h"
#include "toonz/txshleveltypes.h"
#include "toonz/txshsimplelevel.h"
#include "toonz/txshsoundcolumn.h"
#include "toonz/txshsoundlevel.h"
#include "toonz/txshsoundtextcolumn.h"
#include "toonz/txshzeraryfxcolumn.h"

#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace {

// An fx with one input, to see what becomes of the ones below a column.
class OneInputFx final : public TRasterFx {
  FX_DECLARATION(OneInputFx)
  TRasterFxPort m_input;

public:
  OneInputFx() { addInputPort("Source", m_input); }
  bool canHandle(const TRenderSettings &, double) override { return true; }
  std::string getPluginId() const override { return std::string(); }
  bool doGetBBox(double, TRectD &, const TRenderSettings &) override {
    return false;
  }
  void doCompute(TTile &, double, const TRenderSettings &) override {}
};

}  // namespace

FX_IDENTIFIER(OneInputFx, "xsheetCmdsOneInputFx")

namespace {

class XsheetCmds : public ::testing::Test {
protected:
  void SetUp() override {
    TUndoManager::manager()->setUndoMemorySize(20);
    ToonzScene *scene = new ToonzScene();
    TProjectManager::instance()->initializeScene(scene);
    m_sceneHandle.setScene(scene);
    m_xsh = scene->getXsheet();
    m_xsheetHandle.setXsheet(m_xsh);
    m_a = level(L"a");
    m_b = level(L"b");

    m_ctx.xsheet = &m_xsheetHandle;
    m_ctx.scene  = &m_sceneHandle;
    m_ctx.object = &m_objectHandle;
    m_ctx.fx     = &m_fxHandle;
    m_ctx.column = &m_columnHandle;

    m_xsheetHandle.addListener([this](TXsheetHandleCore::Event e, int) {
      if (e == TXsheetHandleCore::Event::XsheetChanged) m_changes++;
    });
  }

  void TearDown() override {
    TUndoManager::manager()->reset();
    m_fxHandle.setFx(nullptr);
    m_xsheetHandle.setXsheet(nullptr);
    m_sceneHandle.setScene(nullptr);
  }

  ToonzScene *scene() const { return m_sceneHandle.getScene(); }

  TXshSimpleLevel *level(const std::wstring &name) {
    return scene()->createNewLevel(PLI_XSHLEVEL, name)->getSimpleLevel();
  }

  static TXshCell cell(TXshLevel *level, int frame) {
    return TXshCell(level, TFrameId(frame));
  }

  // "a1 a1 - b2": the column's cells from row 0; "-" is an empty one
  void put(int col, const std::string &text) {
    int r = 0;
    for (size_t i = 0; i < text.size(); ++r) {
      size_t end = text.find(' ', i);
      if (end == std::string::npos) end = text.size();
      const std::string word = text.substr(i, end - i);
      if (word != "-")
        m_xsh->setCell(r, col, cell(word[0] == 'a' ? m_a : m_b,
                                    std::stoi(word.substr(1))));
      i = end + 1;
    }
  }

  std::string cells(int col) const {
    std::string s;
    int r0, r1;
    if (!m_xsh->getCellRange(col, r0, r1)) return s;
    for (int r = 0; r <= r1; ++r) {
      TXshCell c = m_xsh->getCell(r, col);
      if (r) s += ' ';
      s += c.isEmpty() ? std::string("-")
                       : ::to_string(c.m_level->getName()) +
                             std::to_string(c.m_frameId.getNumber());
    }
    return s;
  }

  static std::string history() {
    TUndoManager *um = TUndoManager::manager();
    const int i      = um->getCurrentHistoryIndex();
    return i ? ::to_string(um->getUndoItem(i)->getHistoryString()) : "";
  }

  static void undo() { EXPECT_TRUE(TUndoManager::manager()->undo()); }
  static void redo() { EXPECT_TRUE(TUndoManager::manager()->redo()); }

  TSceneHandleCore m_sceneHandle;
  TXsheetHandleCore m_xsheetHandle;
  TObjectHandleCore m_objectHandle;
  TFxHandleCore m_fxHandle;
  TColumnHandleCore m_columnHandle;
  TXsheetCmdContext m_ctx;
  TXsheet *m_xsh       = nullptr;
  TXshSimpleLevel *m_a = nullptr;
  TXshSimpleLevel *m_b = nullptr;
  int m_changes        = 0;
};

}  // namespace

//-----------------------------------------------------------------------------
// cells

TEST_F(XsheetCmds, CellsAreDeletedWithOrWithoutShift) {
  put(0, "a1 a2 a3 a4");
  EXPECT_TRUE(TCellCmd::deleteCells(1, 0, 2, 0, false, m_ctx));
  EXPECT_EQ(cells(0), "a1 - - a4");
  EXPECT_EQ(history(), "Delete Cells");
  EXPECT_TRUE(m_sceneHandle.getDirtyFlag());
  undo();
  EXPECT_EQ(cells(0), "a1 a2 a3 a4");

  EXPECT_TRUE(TCellCmd::deleteCells(1, 0, 2, 0, true, m_ctx));
  EXPECT_EQ(cells(0), "a1 a4");
  undo();
  EXPECT_EQ(cells(0), "a1 a2 a3 a4");
  redo();
  EXPECT_EQ(cells(0), "a1 a4");

  // nothing there
  EXPECT_FALSE(TCellCmd::deleteCells(5, 0, 6, 0, false, m_ctx));
  EXPECT_FALSE(TCellCmd::deleteCells(5, 1, 4, 0, false, m_ctx));
}

// Known issue 112: what deleting and cutting cells kept was not freed with
// the history. The kept cells hold their level.
TEST_F(XsheetCmds, TheHistoryFreesTheCellsItKept) {
  put(0, "a1 a2 a3 a4");
  const int count = m_a->getRefCount();
  for (int i = 0; i < 3; ++i) {
    TCellCmd::deleteCells(1, 0, 2, 0, false, m_ctx);
    undo();
    TCellCmd::cutCells(1, 0, 2, 0, m_ctx);
    undo();
  }
  EXPECT_GT(m_a->getRefCount(), count);
  TUndoManager::manager()->reset();
  EXPECT_EQ(m_a->getRefCount(), count);
}

// If only the first cell of a hold is selected the whole hold goes, with a redo
// too (known issue 122).
TEST_F(XsheetCmds, AHoldGoesWithItsFirstCell) {
  for (bool shift : {false, true}) {
    SCOPED_TRACE(shift);
    m_xsh->clearCells(0, 0, 10);
    put(0, "a1 a2 a2 a2 a3");
    TCellCmd::deleteCells(1, 0, 1, 0, shift, m_ctx);
    const std::string after = cells(0);
    EXPECT_EQ(after, shift ? "a1 a3" : "a1 - - - a3");
    undo();
    EXPECT_EQ(cells(0), "a1 a2 a2 a2 a3");
    redo();
    EXPECT_EQ(cells(0), after);
    undo();
    EXPECT_EQ(cells(0), "a1 a2 a2 a2 a3");
  }
}

TEST_F(XsheetCmds, AColumnLeftEmptyIsANewOne) {
  put(0, "a1 a2");
  put(1, "b1 b2");
  TStageObjectId id = TStageObjectId::ColumnId(0);
  m_xsh->getStageObject(id)->setParent(TStageObjectId::ColumnId(1));
  TXshColumn *column = m_xsh->getColumn(0);

  TCellCmd::deleteCells(0, 0, 1, 0, false, m_ctx);
  EXPECT_EQ(cells(0), "");
  EXPECT_EQ(cells(1), "b1 b2");
  EXPECT_EQ(m_xsh->getColumnCount(), 2);
  EXPECT_NE(m_xsh->getColumn(0), column);
  undo();
  EXPECT_EQ(cells(0), "a1 a2");
  EXPECT_EQ(m_xsh->getColumn(0), column);
  EXPECT_EQ(m_xsh->getStageObject(id)->getParent(),
            TStageObjectId::ColumnId(1));
  redo();
  EXPECT_EQ(cells(0), "");
  undo();

  TCellCmd::cutCells(0, 0, 1, 0, m_ctx);
  EXPECT_EQ(cells(0), "");
  EXPECT_EQ(m_xsh->getColumnCount(), 2);
  undo();
  EXPECT_EQ(cells(0), "a1 a2");
}

TEST_F(XsheetCmds, TheInterfaceCanStopADeletionAndDropsItsSelection) {
  put(0, "a1 a2");
  put(1, "b1 b2 b3");
  std::set<int> asked;
  bool answer = false;
  int dropped = 0;
  m_ctx.canDeleteColumns = [&](const std::set<int> &columns) {
    asked = columns;
    return answer;
  };
  m_ctx.dropCellSelection = [&]() { dropped++; };

  EXPECT_FALSE(TCellCmd::deleteCells(0, 0, 1, 1, false, m_ctx));
  EXPECT_FALSE(TCellCmd::cutCells(0, 0, 1, 1, m_ctx));
  EXPECT_EQ(asked, (std::set<int>{0}));
  EXPECT_EQ(cells(0), "a1 a2");
  EXPECT_EQ(history(), "");
  EXPECT_EQ(dropped, 0);

  answer = true;
  EXPECT_TRUE(TCellCmd::cutCells(0, 0, 1, 1, m_ctx));
  EXPECT_EQ(dropped, 1);
  EXPECT_EQ(cells(0), "");
  EXPECT_EQ(cells(1), "b3");
  EXPECT_EQ(history(), "Cut Cells  etc..");
  undo();
  EXPECT_EQ(dropped, 1);
  redo();
  EXPECT_EQ(dropped, 2);
}

TEST_F(XsheetCmds, CellsArePasted) {
  put(0, "a1 a2 a3");
  TCellDataCore data;
  data.setCells(m_xsh, 0, 0, 1, 0);
  int r0 = 1, c0 = 0, r1 = 1, c1 = 0;
  EXPECT_TRUE(TCellCmd::canPasteCells(data, r0, c0, m_ctx));
  EXPECT_TRUE(TCellCmd::pasteCells(data, r0, c0, r1, c1, m_ctx));
  EXPECT_EQ(r0, 1);
  EXPECT_EQ(r1, 2);
  EXPECT_EQ(cells(0), "a1 a1 a2 a2 a3");
  EXPECT_EQ(history(), "Paste Cells");
  undo();
  EXPECT_EQ(cells(0), "a1 a2 a3");
  redo();
  EXPECT_EQ(cells(0), "a1 a1 a2 a2 a3");

  TCmdResult result =
      TCellCmd::pasteCells(TCellDataCore(), r0, c0, r1, c1, m_ctx);
  EXPECT_FALSE(result);
  EXPECT_EQ(result.error, L"No data to paste.");

  m_xsh->getColumn(0)->lock(true);
  result = TCellCmd::pasteCells(data, r0, c0, r1, c1, m_ctx);
  EXPECT_FALSE(result);
  EXPECT_EQ(result.error, L"");
}

TEST_F(XsheetCmds, ASubXsheetIsNotPastedInItself) {
  TXshChildLevel *child =
      scene()->createNewLevel(CHILD_XSHLEVEL)->getChildLevel();
  m_xsh->setCell(0, 0, cell(child, 1));
  TCellDataCore data;
  data.setCells(m_xsh, 0, 0, 0, 0);
  m_xsheetHandle.setXsheet(child->getXsheet());
  int r0 = 0, c0 = 0, r1, c1;
  TCmdResult result = TCellCmd::pasteCells(data, r0, c0, r1, c1, m_ctx);
  EXPECT_FALSE(result);
  EXPECT_EQ(result.error,
            L"It is not possible to paste the cells: there is a circular "
            L"reference.");
  EXPECT_EQ(history(), "");
}

TEST_F(XsheetCmds, PastedLevelsAreRegistered) {
  // a level of another scene, one of whose name is here, and a new one
  TXshLevelP other(new TXshSimpleLevel(L"a"));
  other->setType(PLI_XSHLEVEL);
  other->setScene(scene());
  put(0, "a1");
  m_xsh->setCell(0, 1, cell(other.getPointer(), 1));
  TCellDataCore data;
  data.setCells(m_xsh, 0, 1, 0, 1);
  m_xsh->clearCells(0, 1);

  int r0 = 0, c0 = 2, r1, c1;
  EXPECT_TRUE(TCellCmd::pasteCells(data, r0, c0, r1, c1, m_ctx));
  EXPECT_EQ(other->getName(), L"a_1");
  EXPECT_EQ(scene()->getLevelSet()->getLevel(L"a_1"), other.getPointer());
  EXPECT_EQ(cells(2), "a_11");
  EXPECT_EQ(history(), "Paste Cells  etc..");
  undo();
  EXPECT_EQ(other->getName(), L"a");
  EXPECT_EQ(scene()->getLevelSet()->getLevel(L"a_1"), nullptr);
  EXPECT_EQ(scene()->getLevelSet()->getLevel(L"a"), m_a);
  redo();
  EXPECT_EQ(other->getName(), L"a_1");
}

TEST_F(XsheetCmds, EmptyCellsAreInserted) {
  put(0, "a1 a2");
  put(1, "b1 b2");
  TCellCmd::insertCells(1, 0, 2, 1, m_ctx);
  EXPECT_EQ(cells(0), "a1 - - a2");
  EXPECT_EQ(cells(1), "b1 - - b2");
  EXPECT_EQ(history(), "Insert Cells");
  undo();
  EXPECT_EQ(cells(0), "a1 a2");
  redo();
  EXPECT_EQ(cells(1), "b1 - - b2");
}

TEST_F(XsheetCmds, CellsAreStepped) {
  put(0, "a1 - a2 a9");
  int r1 = 2;
  TCellCmd::stepCells(0, 0, r1, 0, 2, m_ctx);
  EXPECT_EQ(r1, 5);
  EXPECT_EQ(cells(0), "a1 a1 - - a2 a2 a9");
  EXPECT_EQ(history(), "Step 2");
  undo();
  EXPECT_EQ(cells(0), "a1 - a2 a9");

  m_xsh->getColumn(0)->lock(true);
  EXPECT_TRUE(TCellCmd::areColumnsLocked(m_xsh, 0, 3));
  r1 = 2;
  TCellCmd::stepCells(0, 0, r1, 0, 2, m_ctx);
  EXPECT_EQ(r1, 2);
  EXPECT_EQ(cells(0), "a1 - a2 a9");
}

// Known issue 114: the second column was written past the end of an array as
// long as the first one's result...
TEST_F(XsheetCmds, StepIsResetInColumnsOfDifferentLengths) {
  put(0, "a1 a1 a1 a1 a1 a1 a1 a1 a9");
  put(1, "b1 b2 b3 b4 b5 b6 b7 b8 b9");
  for (int i = 0; i < 20; ++i) {
    TCellCmd::resetStepCells(0, 0, 7, 1, m_ctx);
    EXPECT_EQ(cells(0), "a1 a9");
    EXPECT_EQ(cells(1), "b1 b2 b3 b4 b5 b6 b7 b8 b9");
    undo();
    EXPECT_EQ(cells(0), "a1 a1 a1 a1 a1 a1 a1 a1 a9");
    EXPECT_EQ(cells(1), "b1 b2 b3 b4 b5 b6 b7 b8 b9");
  }
}

// ... and undoing left one cell too many when the range begins with an empty
// one.
TEST_F(XsheetCmds, ResetStepOfARangeThatBeginsEmptyIsUndone) {
  put(0, "- - a1 a1 a9");
  TCellCmd::resetStepCells(0, 0, 3, 0, m_ctx);
  EXPECT_EQ(cells(0), "- a1 a9");
  undo();
  EXPECT_EQ(cells(0), "- - a1 a1 a9");
  redo();
  EXPECT_EQ(cells(0), "- a1 a9");
}

TEST_F(XsheetCmds, HoldsGetLongerAndShorter) {
  put(0, "a1 a1 a2 a9");
  int r1 = 2;
  TCellCmd::increaseStepCells(0, 0, r1, 0, m_ctx);
  EXPECT_EQ(cells(0), "a1 a1 a1 a2 a2 a9");
  EXPECT_EQ(r1, 4);
  EXPECT_EQ(history(), "Unidentified Action");
  undo();
  EXPECT_EQ(cells(0), "a1 a1 a2 a9");
  redo();

  TCellCmd::decreaseStepCells(0, 0, r1, 0, m_ctx);
  EXPECT_EQ(cells(0), "a1 a1 a2 a9");
  EXPECT_EQ(r1, 2);
  undo();
  EXPECT_EQ(cells(0), "a1 a1 a1 a2 a2 a9");
}

// Empty cells, before, between and after the holds, are not steps (known issue
// 123).
TEST_F(XsheetCmds, HoldsAroundEmptyCellsComeBack) {
  const struct {
    const char *before, *longer, *shorter;
    int rows;
  } cases[] = {
      {"a1 - - a2 b1 b2", "a1 a1 - - a2 a2 b1 b2", "a1 - - a2 b1 b2", 4},
      {"a1 a1 - - a1 a1 b1 b2", "a1 a1 a1 - - a1 a1 a1 b1 b2",
       "a1 - - a1 b1 b2", 6},
      {"- - a1 a1 - b1 b2", "- - a1 a1 a1 - b1 b2", "- - a1 - b1 b2", 5},
  };
  for (const auto &c : cases) {
    SCOPED_TRACE(c.before);
    for (bool increase : {true, false}) {
      SCOPED_TRACE(increase);
      m_xsh->clearCells(0, 0, 20);
      put(0, c.before);
      int r1 = c.rows - 1;
      if (increase)
        TCellCmd::increaseStepCells(0, 0, r1, 0, m_ctx);
      else
        TCellCmd::decreaseStepCells(0, 0, r1, 0, m_ctx);
      const char *after = increase ? c.longer : c.shorter;
      EXPECT_EQ(cells(0), after);
      undo();
      EXPECT_EQ(cells(0), c.before);
      redo();
      EXPECT_EQ(cells(0), after);
      undo();
      EXPECT_EQ(cells(0), c.before);
    }
  }
}

TEST_F(XsheetCmds, CellsAreReframed) {
  put(0, "a1 a2 a2 a2 a3 a3");
  put(2, "b1 b2 b3 b4");
  // column 1 does not exist; the hold of the last row goes along
  EXPECT_EQ(TCellCmd::reframeCells(0, 2, {0, 1, 2}, 2, m_ctx), 6);
  EXPECT_EQ(cells(0), "a1 a1 a2 a2 a3 a3");
  EXPECT_EQ(cells(2), "b1 b1 b2 b2 b3 b3 b4");
  EXPECT_EQ(history(), "Reframe to 2's");
  undo();
  EXPECT_EQ(cells(0), "a1 a2 a2 a2 a3 a3");
  EXPECT_EQ(cells(2), "b1 b2 b3 b4");
  redo();
  EXPECT_EQ(cells(2), "b1 b1 b2 b2 b3 b3 b4");
  undo();

  EXPECT_EQ(TCellCmd::reframeCells(0, 1, {2}, 1, m_ctx, 1), 4);
  EXPECT_EQ(cells(2), "b1 - b2 - b3 b4");
  EXPECT_EQ(history(), "Reframe to 1's with 1 blanks");
  EXPECT_EQ(TCellCmd::reframeCells(0, 1, {1}, 1, m_ctx), -1);
}

//-----------------------------------------------------------------------------
// columns

TEST_F(XsheetCmds, EmptyColumnsAreInsertedByRuns) {
  put(0, "a1");
  put(1, "a2");
  put(2, "a3");
  TColumnCmd::insertEmptyColumns({0, 1}, m_ctx);
  EXPECT_EQ(m_xsh->getColumnCount(), 5);
  EXPECT_EQ(cells(2), "a1");
  EXPECT_EQ(history(), "Insert Column :  Col1");
  undo();
  EXPECT_EQ(m_xsh->getColumnCount(), 3);

  TColumnCmd::insertEmptyColumns({0, 2}, m_ctx, true);
  EXPECT_EQ(cells(0), "a1");
  EXPECT_EQ(cells(2), "a2");
  EXPECT_EQ(cells(3), "a3");
  EXPECT_EQ(history(), "Insert Column :  Col2, Col4");
  undo();

  // the camera's column: only after it
  TColumnCmd::insertEmptyColumns({-1}, m_ctx);
  EXPECT_EQ(m_xsh->getColumnCount(), 3);
  TColumnCmd::insertEmptyColumns({-1}, m_ctx, true);
  EXPECT_EQ(cells(1), "a1");
}

TEST_F(XsheetCmds, AColumnTakesItsFxsAndComesBackWithItsLinks) {
  put(0, "a1 a2");
  put(1, "b1");
  TStageObjectId id0 = TStageObjectId::ColumnId(0),
                 id1 = TStageObjectId::ColumnId(1);
  m_xsh->getStageObject(id1)->setParent(id0);
  TFxP fx(new OneInputFx());
  FxDag *dag = m_xsh->getFxDag();
  dag->getInternalFxs()->addFx(fx.getPointer());
  TFx *columnFx = m_xsh->getColumn(0)->getFx();
  fx->getInputPort(0)->setFx(columnFx);
  m_fxHandle.setFx(fx.getPointer());

  EXPECT_EQ(TColumnCmd::getFxsOfColumns(m_xsh, {columnFx}),
            (std::vector<TFx *>{fx.getPointer()}));
  EXPECT_TRUE(
      TColumnCmd::getFxsOfColumns(m_xsh, {m_xsh->getColumn(1)->getFx()})
          .empty());

  std::set<int> indices = {-1, 0};
  TColumnCmd::deleteColumns(indices, m_ctx);
  EXPECT_TRUE(indices.empty());
  EXPECT_EQ(m_xsh->getColumnCount(), 1);
  EXPECT_EQ(cells(0), "b1");
  EXPECT_EQ(dag->getInternalFxs()->getFxCount(), 0);
  EXPECT_EQ(m_fxHandle.getFx(), nullptr);
  EXPECT_EQ(history(), "Delete Column :  Col1");

  undo();
  EXPECT_EQ(cells(0), "a1 a2");
  EXPECT_EQ(cells(1), "b1");
  EXPECT_EQ(dag->getInternalFxs()->getFxCount(), 1);
  EXPECT_EQ(fx->getInputPort(0)->getFx(), columnFx);
  EXPECT_EQ(m_xsh->getStageObject(id1)->getParent(), id0);

  // the fx stays, without its input
  indices = {0};
  TColumnCmd::deleteColumns(indices, m_ctx, true);
  EXPECT_EQ(dag->getInternalFxs()->getFxCount(), 1);
  undo();
  EXPECT_EQ(fx->getInputPort(0)->getFx(), columnFx);
}

TEST_F(XsheetCmds, ColumnsArePasted) {
  put(0, "a1 a2");
  put(1, "b1");
  StageObjectsDataCore data;
  data.storeColumns({0, 1}, m_xsh, StageObjectsDataCore::eDoClone);
  data.storeColumnFxs({0, 1}, m_xsh, StageObjectsDataCore::eDoClone);

  std::set<int> indices = {1};
  EXPECT_TRUE(TColumnCmd::pasteColumns(indices, data, m_ctx));
  EXPECT_EQ(indices, (std::set<int>{1, 2}));
  EXPECT_EQ(m_xsh->getColumnCount(), 4);
  EXPECT_EQ(cells(1), "a1 a2");
  EXPECT_EQ(cells(2), "b1");
  EXPECT_EQ(cells(3), "b1");
  EXPECT_EQ(history(), "Paste Column :  Col2, Col3");
  undo();
  EXPECT_EQ(m_xsh->getColumnCount(), 2);
  redo();
  EXPECT_EQ(cells(1), "a1 a2");
  EXPECT_EQ(m_xsh->getColumnCount(), 4);

  TColumnCmd::addPasteColumnsUndo({3}, m_ctx, L"As if pasted");
  EXPECT_EQ(history(), "As if pasted");
  undo();
  EXPECT_EQ(m_xsh->getColumnCount(), 3);
}

TEST_F(XsheetCmds, PastedColumnsBringTheirLevels) {
  TXshLevelP other(new TXshSimpleLevel(L"c"));
  other->setType(PLI_XSHLEVEL);
  other->setScene(scene());
  m_xsh->setCell(0, 0, cell(other.getPointer(), 1));
  StageObjectsDataCore data;
  data.storeColumns({0}, m_xsh, StageObjectsDataCore::eDoClone);
  data.storeColumnFxs({0}, m_xsh, StageObjectsDataCore::eDoClone);

  std::set<int> indices = {0};
  EXPECT_TRUE(TColumnCmd::pasteColumns(indices, data, m_ctx));
  EXPECT_EQ(scene()->getLevelSet()->getLevel(L"c"), other.getPointer());
  // one step of the history
  undo();
  EXPECT_EQ(scene()->getLevelSet()->getLevel(L"c"), nullptr);
  EXPECT_EQ(m_xsh->getColumnCount(), 1);
  EXPECT_EQ(history(), "");
}

TEST_F(XsheetCmds, ColumnsAreMovedWithTheCurrentOne) {
  put(0, "a1");
  put(1, "a2");
  put(2, "a3");
  put(3, "a4");
  auto order = [this]() {
    return cells(0) + " " + cells(1) + " " + cells(2) + " " + cells(3);
  };
  int dropped         = 0;
  m_ctx.dropSelection = [&]() { dropped++; };
  m_columnHandle.setColumnIndex(1);

  TColumnCmd::moveColumns({0, 1}, 2, m_ctx);
  EXPECT_EQ(order(), "a3 a4 a1 a2");
  EXPECT_EQ(m_columnHandle.getColumnIndex(), 3);
  EXPECT_EQ(history(), "Move Columns");
  EXPECT_EQ(dropped, 0);
  undo();
  EXPECT_EQ(order(), "a1 a2 a3 a4");
  EXPECT_EQ(m_columnHandle.getColumnIndex(), 1);
  EXPECT_EQ(dropped, 1);
  redo();
  EXPECT_EQ(order(), "a3 a4 a1 a2");

  // not beyond the first one
  TColumnCmd::moveColumns({1, 3}, -5, m_ctx);
  EXPECT_EQ(order(), "a4 a3 a2 a1");
  EXPECT_EQ(m_columnHandle.getColumnIndex(), 2);
  undo();
  EXPECT_EQ(order(), "a3 a4 a1 a2");
  TColumnCmd::moveColumns({0}, -1, m_ctx);
  EXPECT_EQ(history(), "Move Columns");
  undo();
  EXPECT_EQ(history(), "");
}

// Undoing and redoing a move selects the columns where they are now, as
// before and after the move (known issue 156: the selection was dropped).
TEST_F(XsheetCmds, TheMovedColumnsSelectionComesBack) {
  put(0, "a1");
  put(1, "a2");
  put(2, "a3");
  put(3, "a4");
  int dropped = 0;
  std::string selected;
  m_ctx.dropSelection = [&]() { dropped++; };
  m_ctx.selectColumns = [&](const std::set<int> &columns) {
    selected.clear();
    for (int c : columns) selected += (selected.empty() ? "" : " ") +
                                      std::to_string(c);
  };

  TColumnCmd::moveColumns({0, 2}, 1, m_ctx);
  EXPECT_EQ(cells(1) + " " + cells(3), "a1 a3");
  EXPECT_EQ(selected, "");  // the drag selects them itself
  undo();
  EXPECT_EQ(selected, "0 2");
  redo();
  EXPECT_EQ(selected, "1 3");

  // not beyond the first one
  TColumnCmd::moveColumns({1, 3}, -5, m_ctx);
  undo();
  EXPECT_EQ(selected, "1 3");
  redo();
  EXPECT_EQ(selected, "0 2");
  EXPECT_EQ(dropped, 0);
}

TEST_F(XsheetCmds, ColumnsAreSwitched) {
  using namespace TColumnCmd;
  put(0, "a1");
  m_xsh->insertColumn(1);
  put(2, "a2");
  put(3, "a3");
  m_columnHandle.setColumnIndex(2);
  // locked, seen in the preview, in the viewer
  auto states = [this]() {
    std::string s;
    for (int c : {0, 2, 3}) {
      TXshColumn *column = m_xsh->getColumn(c);
      if (!s.empty()) s += ' ';
      s += column->isLocked() ? 'L' : '-';
      s += column->isPreviewVisible() ? 'P' : '-';
      s += column->isCamstandVisible() ? 'C' : '-';
    }
    return s;
  };
  auto run = [this](Switch what, SwitchTo to, SwitchTarget target) {
    return switchColumns(what, to, target, {0, 1}, m_ctx);
  };
  EXPECT_EQ(states(), "-PC -PC -PC");
  EXPECT_TRUE(run(Switch::Lock, SwitchTo::On, SwitchTarget::Selected));
  EXPECT_EQ(states(), "LPC -PC -PC");
  run(Switch::Lock, SwitchTo::Opposite, SwitchTarget::All);
  EXPECT_EQ(states(), "-PC LPC LPC");
  run(Switch::Lock, SwitchTo::Off, SwitchTarget::All);
  run(Switch::Camstand, SwitchTo::On, SwitchTarget::Current);
  EXPECT_EQ(states(), "-P- -PC -P-");
  run(Switch::Camstand, SwitchTo::On, SwitchTarget::All);
  run(Switch::Camstand, SwitchTo::Off, SwitchTarget::Upper);
  EXPECT_EQ(states(), "-PC -PC -P-");

  EXPECT_FALSE(m_xsh->getColumn(1) && !m_xsh->isColumnEmpty(1));
  m_xsh->clearCells(0, 0);
  EXPECT_FALSE(run(Switch::Lock, SwitchTo::On, SwitchTarget::Selected));
  EXPECT_EQ(history(), "");
}

//-----------------------------------------------------------------------------
// levels

TEST_F(XsheetCmds, OnlyUnusedLevelsAreRemoved) {
  put(0, "a1");
  TLevelSet *levels = scene()->getLevelSet();
  TCmdResult result = TLevelCmd::removeLevelFromCast(m_a, nullptr, m_ctx);
  EXPECT_FALSE(result);
  EXPECT_EQ(result.error, L"It is not possible to delete the used level a.");
  EXPECT_TRUE(TLevelCmd::removeLevelFromCast(m_b, nullptr, m_ctx));
  EXPECT_EQ(levels->getLevel(L"b"), nullptr);
  EXPECT_EQ(history(), "Delete Level  : b");
  undo();
  EXPECT_EQ(levels->getLevel(L"b"), m_b);

  EXPECT_TRUE(TLevelCmd::removeUnusedLevelsFromCast(m_ctx));
  EXPECT_EQ(levels->getLevelCount(), 1);
  result = TLevelCmd::removeUnusedLevelsFromCast(m_ctx);
  EXPECT_FALSE(result);
  EXPECT_EQ(result.error, L"No unused levels");
  undo();
  EXPECT_EQ(levels->getLevelCount(), 2);
}

//-----------------------------------------------------------------------------
// dragging cells

TEST_F(XsheetCmds, CellsAreMovedWhereThereIsRoom) {
  put(0, "a1 a2 b1 - - - b2");
  {
    TCellMoveDrag drag(0, 0, 1, 0, 0, false, m_ctx);
    EXPECT_TRUE(drag.moveTo(3, 0));
    EXPECT_EQ("- - b1 a1 a2 - b2", cells(0));
    EXPECT_FALSE(drag.moveTo(3, 0));  // the same place again
    // b2 is in the way: the block stays where it was
    EXPECT_TRUE(drag.moveTo(5, 0));
    EXPECT_FALSE(drag.canMoveToAim());
    EXPECT_EQ(5, drag.getAimedRow());
    EXPECT_EQ(3, drag.getRow());
    EXPECT_EQ("- - b1 a1 a2 - b2", cells(0));
    EXPECT_TRUE(drag.moveTo(8, 0));
    EXPECT_EQ("- - b1 - - - b2 - a1 a2", cells(0));
    EXPECT_EQ("", history());
    drag.end();
  }
  EXPECT_EQ("Move Level", history());
  undo();
  EXPECT_EQ("a1 a2 b1 - - - b2", cells(0));
  redo();
  EXPECT_EQ("- - b1 - - - b2 - a1 a2", cells(0));
}

TEST_F(XsheetCmds, ADragBackToTheStartIsNotInTheHistory) {
  put(0, "a1 a2");
  TCellMoveDrag drag(0, 0, 1, 0, 0, false, m_ctx);
  EXPECT_TRUE(drag.moveTo(3, 0));
  EXPECT_TRUE(drag.moveTo(-2, -1));  // out of the sheet: the first cell
  drag.end();
  EXPECT_EQ("a1 a2", cells(0));
  EXPECT_EQ("", history());
}

TEST_F(XsheetCmds, CellsAreInsertedAndHoldsFollowThem) {
  put(0, "a1 a2 a2 b1 b1 b1");
  TCellMoveDrag drag(1, 0, 2, 0, TCellMoveDrag::eInsertCells, false, m_ctx);
  EXPECT_TRUE(drag.moveTo(2, 0));
  EXPECT_TRUE(drag.moveTo(3, 0));
  // the rest of the hold it falls in becomes the inserted cell's
  EXPECT_EQ("a1 b1 b1 a2 a2 a2", cells(0));
  drag.end();
  undo();
  EXPECT_EQ("a1 a2 a2 b1 b1 b1", cells(0));
  redo();
  EXPECT_EQ("a1 b1 b1 a2 a2 a2", cells(0));
}

// Undoing selects the cells where they were before the drag, redoing where the
// drag left them: both left the selection where it was (known issue 155)
TEST_F(XsheetCmds, TheMovedCellsSelectionComesBack) {
  std::string selected;
  int dropped         = 0;
  m_ctx.dropSelection = [&]() { dropped++; };
  m_ctx.selectCells   = [&](int r0, int c0, int r1, int c1) {
    selected = std::to_string(r0) + "," + std::to_string(c0) + " " +
               std::to_string(r1) + "," + std::to_string(c1);
  };
  auto undoRedo = [&](const std::string &before, const std::string &after) {
    selected.clear();
    undo();
    EXPECT_EQ(before, selected);
    selected.clear();
    redo();
    EXPECT_EQ(after, selected);
  };
  put(0, "a1 a2 b1 - - - b2");
  {  // moved down
    TCellMoveDrag drag(0, 0, 1, 0, 0, false, m_ctx);
    EXPECT_TRUE(drag.moveTo(3, 0));
    drag.end();
  }
  EXPECT_EQ("- - b1 a1 a2 - b2", cells(0));
  undoRedo("0,0 1,0", "3,0 4,0");
  {  // to the next column, inserted
    TCellMoveDrag drag(3, 0, 4, 0, TCellMoveDrag::eInsertCells, false, m_ctx);
    EXPECT_TRUE(drag.moveTo(0, 1));
    drag.end();
  }
  EXPECT_EQ("a1 a2", cells(1));
  undoRedo("3,0 4,0", "0,1 1,1");
  {  // a copy
    TCellMoveDrag drag(0, 1, 1, 1, TCellMoveDrag::eCopyCells, false, m_ctx);
    EXPECT_TRUE(drag.moveTo(5, 2));
    drag.end();
  }
  EXPECT_EQ("a1 a2", cells(1));
  EXPECT_EQ("- - - - - a1 a2", cells(2));
  undoRedo("0,1 1,1", "5,2 6,2");
  {  // the last place it aims at is taken: the cells stay where they were
    TCellMoveDrag drag(5, 2, 6, 2, 0, false, m_ctx);
    EXPECT_TRUE(drag.moveTo(2, 2));
    EXPECT_EQ("- - b1 - b2", cells(0));  // the inserted cells left
    EXPECT_TRUE(drag.moveTo(1, 0));  // b1 is in the way
    EXPECT_FALSE(drag.canMoveToAim());
    drag.end();
  }
  EXPECT_EQ("- - a1 a2", cells(2));
  undoRedo("5,2 6,2", "2,2 3,2");
  EXPECT_EQ(0, dropped);
}

// Without the interface's selecting, the selection is not touched, as it was
TEST_F(XsheetCmds, TheMovedCellsLeaveTheSelectionWithoutTheInterface) {
  int dropped         = 0;
  m_ctx.dropSelection = [&]() { dropped++; };
  put(0, "a1 a2");
  {
    TCellMoveDrag drag(0, 0, 1, 0, 0, false, m_ctx);
    EXPECT_TRUE(drag.moveTo(3, 0));
    drag.end();
  }
  undo();
  redo();
  EXPECT_EQ(0, dropped);
}

// Known issue 132: a column with one frame of sound was taken for an empty one;
// a drag that takes the columns' properties along put a new column in its place.
TEST_F(XsheetCmds, TheLastCellOfASoundStays) {
  static std::once_flag soundIo;
  std::call_once(soundIo, initSoundIo);  // the wav reader
  TXshSoundLevel *sound = new TXshSoundLevel(L"s");
  sound->setType(SND_XSHLEVEL);
  scene()->getLevelSet()->insertLevel(sound);
  sound->loadSoundTrack(nexttoonz_test::fixturePath("extras/tone_440hz.wav"));
  sound->setName(L"s");
  sound->setFrameRate(
      scene()->getProperties()->getOutputProperties()->getFrameRate());
  ASSERT_GE(sound->getFrameCount(), 8);
  std::vector<TXshCell> block;
  for (int r = 0; r < 8; ++r) block.push_back(cell(sound, r));
  m_xsh->setCells(0, 0, 8, block.data());
  ASSERT_EQ("s0 s1 s2 s3 s4 s5 s6 s7", cells(0));
  ASSERT_TRUE(m_xsh->getColumn(0)->getSoundColumn());

  for (int kept : {7, 0}) {  // the last cell, then the first one
    TCellMoveDrag drag(kept ? 0 : 1, 0, kept ? 6 : 7, 0,
                       TCellMoveDrag::eMoveColumns, false, m_ctx);
    EXPECT_TRUE(drag.moveTo(12, 0));
    const std::string moved = cells(0);
    EXPECT_EQ(kept ? "- - - - - - - s7 - - - - s0 s1 s2 s3 s4 s5 s6"
                   : "s0 - - - - - - - - - - - s1 s2 s3 s4 s5 s6 s7",
              moved);
    EXPECT_TRUE(drag.moveTo(12, 1));
    EXPECT_EQ(kept ? "- - - - - - - s7" : "s0", cells(0));
    EXPECT_FALSE(m_xsh->isColumnEmpty(0));
    drag.end();
    undo();
    EXPECT_EQ("s0 s1 s2 s3 s4 s5 s6 s7", cells(0));
    redo();
    EXPECT_EQ(kept ? "- - - - - - - s7" : "s0", cells(0));
    undo();
    EXPECT_EQ("s0 s1 s2 s3 s4 s5 s6 s7", cells(0));
  }
  m_xsh->clearCells(0, 0, 8);
  EXPECT_TRUE(m_xsh->isColumnEmpty(0));
}

// Known issue 129: what was left of the hold the block was taken from was
// lost if the pointer stopped on the way, and came back with a redo. It is
// kept, the same whichever way the pointer goes.
TEST_F(XsheetCmds, AHoldFromTheFirstRowIsTheSameWhateverTheWay) {
  put(0, "a1 a1 a1 b1 b1 b1");
  {
    TCellMoveDrag drag(0, 0, 0, 0, TCellMoveDrag::eInsertCells, false, m_ctx);
    EXPECT_TRUE(drag.moveTo(3, 0));
    EXPECT_EQ("a1 a1 b1 a1 a1 a1", cells(0));
    drag.end();
  }
  undo();
  EXPECT_EQ("a1 a1 a1 b1 b1 b1", cells(0));
  TCellMoveDrag drag(0, 0, 0, 0, TCellMoveDrag::eInsertCells, false, m_ctx);
  EXPECT_TRUE(drag.moveTo(1, 0));
  EXPECT_TRUE(drag.moveTo(3, 0));
  EXPECT_EQ("a1 a1 b1 a1 a1 a1", cells(0));
  drag.end();
  undo();
  EXPECT_EQ("a1 a1 a1 b1 b1 b1", cells(0));
  redo();
  EXPECT_EQ("a1 a1 b1 a1 a1 a1", cells(0));
}

// The same away from the first row: the cell after the block repeats the
// block's last cell, and was not recorded where the block had been.
TEST_F(XsheetCmds, AHoldTheBlockWasTakenFromIsKept) {
  put(0, "b2 a1 a1 b1");
  {
    TCellMoveDrag drag(1, 0, 1, 0, TCellMoveDrag::eInsertCells, false, m_ctx);
    EXPECT_TRUE(drag.moveTo(3, 0));
    EXPECT_EQ("b2 a1 b1 a1", cells(0));
    drag.end();
  }
  undo();
  EXPECT_EQ("b2 a1 a1 b1", cells(0));
  TCellMoveDrag drag(1, 0, 1, 0, TCellMoveDrag::eInsertCells, false, m_ctx);
  EXPECT_TRUE(drag.moveTo(2, 0));
  EXPECT_TRUE(drag.moveTo(3, 0));
  EXPECT_EQ("b2 a1 b1 a1", cells(0));
  drag.end();
  undo();
  EXPECT_EQ("b2 a1 a1 b1", cells(0));
  redo();
  EXPECT_EQ("b2 a1 b1 a1", cells(0));
}

// Known issue 128: the type of the column i rows further was looked at, not
// of the i-th column of the block, so a column further on kept the block
// out though its own columns were free.
TEST_F(XsheetCmds, TheTypeOfTheColumnsOfTheBlockCounts) {
  auto putText = [this](int col) {
    TXshSoundTextColumn *column = new TXshSoundTextColumn();
    m_xsh->insertColumn(col, column);
    column->createSoundTextLevel(9, {L"a", L"b"});
  };
  put(0, "a1 a2");
  put(1, "b1 b2");
  putText(4);
  {
    TCellMoveDrag drag(0, 0, 1, 1, 0, false, m_ctx);
    drag.moveTo(0, 2);
    EXPECT_TRUE(drag.canMoveToAim());  // 2 and 3 are free
    EXPECT_EQ("", cells(1));
    EXPECT_EQ("b1 b2", cells(3));
    // where a column of the block would be the text column, it is kept out
    drag.moveTo(0, 3);
    EXPECT_FALSE(drag.canMoveToAim());
  }
}

// Known issue 131: a column of an fx without a drawing did not take the empty
// cells it was made shorter with; only a redo made it shorter. The drag
// clears the cells, as the redo does.
TEST_F(XsheetCmds, AnFxColumnIsMadeShorterAtOnce) {
  TFxP card = TFxUtil::makeColorCard(TPixel32::Red);
  TXshZeraryFxColumn *column = new TXshZeraryFxColumn(8);
  column->getZeraryColumnFx()->setZeraryFx(card.getPointer());
  m_xsh->insertColumn(0, column);
  auto rows = [column] {
    int r0, r1;
    return column->getRange(r0, r1);
  };
  ASSERT_EQ(8, rows());
  TCellExtendDrag drag(0, 0, 7, 0, false, false, m_ctx);
  EXPECT_TRUE(drag.dragTo(5));
  EXPECT_EQ(4, drag.getLastRow());
  EXPECT_EQ(5, rows());
  drag.end();
  undo();
  EXPECT_EQ(8, rows());
  redo();
  EXPECT_EQ(5, rows());
}

TEST_F(XsheetCmds, CellsAreOverwritten) {
  put(0, "a1 a2 b1 b2 b3");
  TCellMoveDrag drag(0, 0, 1, 0, TCellMoveDrag::eOverwriteCells, false, m_ctx);
  EXPECT_TRUE(drag.moveTo(2, 0));
  EXPECT_EQ("- - a1 a2 b3", cells(0));
  EXPECT_TRUE(drag.moveTo(3, 0));
  EXPECT_EQ("- - b1 a1 a2", cells(0));
  drag.end();
  undo();
  EXPECT_EQ("a1 a2 b1 b2 b3", cells(0));
  redo();
  EXPECT_EQ("- - b1 a1 a2", cells(0));
}

// Known issue 115: the column was not there when the drag began.
TEST_F(XsheetCmds, EmptyCellsOfNoColumnAreInserted) {
  put(1, "a1 a2 a3");
  TCellMoveDrag drag(2, 3, 3, 3, TCellMoveDrag::eInsertCells, false, m_ctx);
  EXPECT_TRUE(drag.moveTo(5, 3));
  EXPECT_TRUE(drag.moveTo(6, 3));
  drag.end();
  m_xsh->setCell(0, 3, cell(m_b, 1));
  m_xsh->setCell(9, 3, cell(m_b, 2));
  undo();
  EXPECT_EQ("a1 a2 a3", cells(1));
  // what came in the column after the drag is not lost
  ASSERT_FALSE(m_xsh->isColumnEmpty(3));
  EXPECT_EQ(cell(m_b, 1), m_xsh->getCell(0, 3));
  redo();
  EXPECT_EQ(cell(m_b, 1), m_xsh->getCell(0, 3));
}

TEST_F(XsheetCmds, HoldsOfTheRightColumnsComeBack) {
  // the first column of the block is locked: it has no arrangement kept
  put(0, "b1 b1 b1");
  put(1, "a1 a1 a2 a2");
  m_xsh->getColumn(0)->lock(true);
  TCellMoveDrag drag(1, 0, 1, 1, TCellMoveDrag::eInsertCells, false, m_ctx);
  EXPECT_TRUE(drag.moveTo(2, 0));
  EXPECT_TRUE(drag.moveTo(3, 0));
  drag.end();
  EXPECT_EQ("b1 b1 b1", cells(0));
  m_xsh->getColumn(0)->lock(false);
  undo();
  EXPECT_EQ("a1 a1 a2 a2", cells(1));
}

TEST_F(XsheetCmds, TheColumnGoesWithItsCells) {
  put(0, "a1 a2");
  m_xsh->getStageObject(TStageObjectId::ColumnId(0))->setName("walk");
  auto name = [this](int c) {
    return m_xsh->getStageObject(TStageObjectId::ColumnId(c))->getName();
  };
  TCellMoveDrag drag(0, 0, 1, 0, TCellMoveDrag::eMoveColumns, false, m_ctx);
  EXPECT_TRUE(drag.moveTo(0, 2));
  EXPECT_EQ("a1 a2", cells(2));
  EXPECT_EQ("walk", name(2));
  EXPECT_NE("walk", name(0));
  drag.end();
  undo();
  EXPECT_EQ("a1 a2", cells(0));
  EXPECT_EQ("", cells(2));
  EXPECT_EQ("walk", name(0));
  redo();
  EXPECT_EQ("a1 a2", cells(2));
  EXPECT_EQ("walk", name(2));
}

// Redoing leaves what dragging did (known issue 125): a copy leaves the cells
// it was made of, an insertion takes them out.
TEST_F(XsheetCmds, CellsAreCopiedOrTakenOut) {
  const struct {
    int qualifiers;
    const char *after;
  } cases[] = {
      {TCellMoveDrag::eCopyCells | TCellMoveDrag::eOverwriteCells,
       "a1 a2 - a1 a2"},
      {TCellMoveDrag::eInsertCells | TCellMoveDrag::eOverwriteCells,
       "- b1 b2 a1 a2"},
      {TCellMoveDrag::eOverwriteCells, "- - - a1 a2"},
  };
  for (const auto &c : cases) {
    SCOPED_TRACE(c.qualifiers);
    m_xsh->clearCells(0, 0, 10);
    put(0, "a1 a2 - b1 b2");
    TCellMoveDrag drag(0, 0, 1, 0, c.qualifiers, false, m_ctx);
    EXPECT_TRUE(drag.moveTo(3, 0));
    EXPECT_EQ(c.after, cells(0));
    drag.end();
    undo();
    EXPECT_EQ("a1 a2 - b1 b2", cells(0));
    redo();
    EXPECT_EQ(c.after, cells(0));
    undo();
    EXPECT_EQ("a1 a2 - b1 b2", cells(0));
  }
}

// Known issue 126: a redo took the rows for columns.
TEST_F(XsheetCmds, TheColumnGoesWithItsCellsInAHorizontalTimeline) {
  put(0, "a1 a2");
  put(1, "b1");
  m_xsh->getStageObject(TStageObjectId::ColumnId(0))->setName("walk");
  auto sheet = [this] {
    std::string s;
    for (int c = 0; c < m_xsh->getColumnCount(); ++c)
      s += m_xsh->getStageObject(TStageObjectId::ColumnId(c))->getName() +
           "[" + cells(c) + "]";
    return s;
  };
  TCellMoveDrag drag(0, 0, 1, 0, TCellMoveDrag::eMoveColumns, true, m_ctx);
  EXPECT_TRUE(drag.moveTo(5, 2));
  const std::string after = sheet();
  EXPECT_EQ("Col1[]Col2[b1]walk[- - - - - a1 a2]", after);
  drag.end();
  undo();  // and the column the drag made goes (known issue 134)
  EXPECT_EQ("walk[a1 a2]Col2[b1]", sheet());
  redo();
  EXPECT_EQ(after, sheet());
  undo();
  EXPECT_EQ("walk[a1 a2]Col2[b1]", sheet());
}

TEST_F(XsheetCmds, CellsStayInTheColumnsAndOneMore) {
  put(0, "a1");
  put(1, "b1");
  TCellMoveDrag drag(0, 0, 0, 0, 0, true, m_ctx);
  EXPECT_TRUE(drag.moveTo(0, 7));
  EXPECT_EQ(2, drag.getColumn());
  EXPECT_EQ("a1", cells(2));
  drag.end();
  EXPECT_EQ(3, m_xsh->getColumnCount());
  undo();
  EXPECT_EQ("a1", cells(0));
  EXPECT_EQ(2, m_xsh->getColumnCount());  // known issue 134
  redo();
  EXPECT_EQ("", cells(0));
  EXPECT_EQ("a1", cells(2));
  undo();
  EXPECT_EQ(2, m_xsh->getColumnCount());
}

TEST_F(XsheetCmds, TheInterfaceCanRefuseAPlace) {
  put(0, "a1");
  TCellMoveDrag drag(0, 0, 0, 0, 0, false, m_ctx);
  drag.setCanMove([](int row, int) { return row != 3; });
  EXPECT_TRUE(drag.moveTo(2, 0));
  EXPECT_TRUE(drag.moveTo(3, 0));
  EXPECT_FALSE(drag.canMoveToAim());
  EXPECT_EQ("- - a1", cells(0));
  drag.end();
}

//-----------------------------------------------------------------------------
// the smart tab

TEST_F(XsheetCmds, TheSmartTabGoesOnAsTheFramesDo) {
  const struct {
    const char *cells;
    int rows;
    const char *longer;  // up to row 9
  } cases[] = {
      {"a1", 1, "a1 a1 a1 a1 a1 a1 a1 a1 a1 a1"},
      {"a1 a2", 2, "a1 a2 a3 a4 a5 a6 a7 a8 a9 a10"},
      {"a1 a1 a3 a3", 4, "a1 a1 a3 a3 a5 a5 a7 a7 a9 a9"},
      {"a1 a2 a3 a1", 4, "a1 a2 a3 a1 a2 a3 a1 a2 a3 a1"},
      {"a1 b4 a2", 3, "a1 b4 a2 a1 b4 a2 a1 b4 a2 a1"},
  };
  for (const auto &c : cases) {
    SCOPED_TRACE(c.cells);
    m_xsh->clearCells(0, 0, 20);
    put(0, c.cells);
    TCellExtendDrag drag(0, 0, c.rows - 1, 0, true, false, m_ctx);
    EXPECT_FALSE(drag.takeHold(10));
    EXPECT_TRUE(drag.dragTo(6));
    EXPECT_TRUE(drag.dragTo(10));
    EXPECT_EQ(9, drag.getLastRow());
    EXPECT_EQ(c.longer, cells(0));
    drag.end();
    EXPECT_EQ("Use Level Extender", history());
    undo();
    EXPECT_EQ(c.cells, cells(0));
    redo();
    EXPECT_EQ(c.longer, cells(0));
  }
}

TEST_F(XsheetCmds, TheSmartTabMovesWhatFollows) {
  put(0, "a1 a2 b1 b2");
  TCellExtendDrag drag(0, 0, 1, 0, false, false, m_ctx);  // no room: inserts
  EXPECT_TRUE(drag.dragTo(4));
  EXPECT_EQ("a1 a2 a3 a4 b1 b2", cells(0));
  EXPECT_TRUE(drag.dragTo(1));
  EXPECT_EQ("a1 b1 b2", cells(0));
  drag.end();
  undo();
  EXPECT_EQ("a1 a2 b1 b2", cells(0));
  redo();
  EXPECT_EQ("a1 b1 b2", cells(0));
}

TEST_F(XsheetCmds, TheSmartTabFillsOnlyEmptyCells) {
  put(0, "a1 a2 - - b1");
  TCellExtendDrag drag(0, 0, 1, 0, false, false, m_ctx);
  EXPECT_TRUE(drag.dragTo(9));
  EXPECT_EQ("a1 a2 a3 a4 b1", cells(0));
  EXPECT_FALSE(drag.dragTo(9));
  drag.end();
  undo();
  EXPECT_EQ("a1 a2 - - b1", cells(0));
  redo();
  EXPECT_EQ("a1 a2 a3 a4 b1", cells(0));
}

// Undoing selects the cells as they were selected before the drag, redoing as
// after it: both dropped the selection (known issue 154)
TEST_F(XsheetCmds, TheSmartTabsSelectionComesBack) {
  std::string selected;
  int dropped         = 0;
  m_ctx.dropSelection = [&]() { dropped++; };
  m_ctx.selectCells   = [&](int r0, int c0, int r1, int c1) {
    selected = std::to_string(r0) + "," + std::to_string(c0) + " " +
               std::to_string(r1) + "," + std::to_string(c1);
  };
  auto drag = [&](int r0, int c0, int r1, int c1, bool insert, bool upwards,
                  int row) {
    TCellExtendDrag d(r0, c0, r1, c1, insert, upwards, m_ctx);
    d.takeHold(row);
    EXPECT_TRUE(d.dragTo(row));
    d.end();
  };
  put(0, "a1 a2 b1");
  put(1, "b1 b2");
  // longer, two columns, inserting
  drag(0, 0, 1, 1, true, false, 4);
  EXPECT_EQ("a1 a2 a3 a4 b1", cells(0));
  undo();
  EXPECT_EQ("0,0 1,1", selected);
  redo();
  EXPECT_EQ("0,0 3,1", selected);
  // shorter
  drag(0, 0, 3, 1, true, false, 2);
  undo();
  EXPECT_EQ("0,0 3,1", selected);
  redo();
  EXPECT_EQ("0,0 1,1", selected);
  // the empty cells of an empty column (drag_extend in tools/sidebyside)
  drag(3, 4, 4, 4, true, false, 8);
  undo();
  EXPECT_EQ("3,4 4,4", selected);
  redo();
  EXPECT_EQ("3,4 7,4", selected);
  // upwards
  put(2, "b1 - - - a4 a5 a6");
  drag(4, 2, 6, 2, false, true, -1);
  undo();
  EXPECT_EQ("4,2 6,2", selected);
  redo();
  EXPECT_EQ("1,2 6,2", selected);
  // the last cell of a hold, made shorter: the hold goes
  put(3, "b1 b1 b1 b2");
  drag(2, 3, 2, 3, true, false, 2);
  EXPECT_EQ("b1 b1 b2", cells(3));
  undo();
  EXPECT_EQ("2,3 2,3", selected);
  redo();
  EXPECT_EQ("0,3 1,3", selected);
  EXPECT_EQ(0, dropped);
}

// Without the interface's selecting, the selection is dropped as it was
TEST_F(XsheetCmds, TheSmartTabDropsTheSelectionWithoutTheInterface) {
  int dropped         = 0;
  m_ctx.dropSelection = [&]() { dropped++; };
  put(0, "a1 a2");
  {
    TCellExtendDrag d(0, 0, 1, 0, true, false, m_ctx);
    EXPECT_TRUE(d.dragTo(4));
    d.end();
  }
  undo();
  redo();
  EXPECT_EQ(2, dropped);
}

TEST_F(XsheetCmds, TheSmartTabGoesUpwards) {
  put(0, "b1 - - - a4 a5 a6");
  {
    TCellExtendDrag drag(4, 0, 6, 0, false, true, m_ctx);
    EXPECT_TRUE(drag.dragTo(-1));
    EXPECT_EQ(1, drag.getFirstRow());
    EXPECT_EQ("b1 a1 a2 a3 a4 a5 a6", cells(0));
    drag.end();
  }
  undo();
  EXPECT_EQ("b1 - - - a4 a5 a6", cells(0));
  redo();
  EXPECT_EQ("b1 a1 a2 a3 a4 a5 a6", cells(0));
  {
    TCellExtendDrag drag(1, 0, 6, 0, false, true, m_ctx);
    EXPECT_TRUE(drag.dragTo(4));
    EXPECT_EQ("b1 - - - - a5 a6", cells(0));
    drag.end();
  }
  undo();
  EXPECT_EQ("b1 a1 a2 a3 a4 a5 a6", cells(0));
}

// Known issue 127: the undo kept a cell too few, and read one before them.
TEST_F(XsheetCmds, AHoldIsMadeShorterFromItsLastCell) {
  const std::string before = "a1 a2 a2 a2 a2";
  const std::string after[] = {"a1 a2", "a1 a2 a2", "a1 a2 a2 a2"};
  for (bool insert : {true, false})
    for (int length = 1; length <= 3; ++length) {
      SCOPED_TRACE(std::to_string(length) + (insert ? " inserting" : ""));
      m_xsh->clearCells(0, 0, 20);
      put(0, before);
      TCellExtendDrag drag(4, 0, 4, 0, insert, false, m_ctx);
      EXPECT_TRUE(drag.takeHold(4));
      EXPECT_EQ(1, drag.getFirstRow());
      EXPECT_TRUE(drag.dragTo(1 + length));
      EXPECT_EQ(after[length - 1], cells(0));
      drag.end();
      undo();
      EXPECT_EQ(before, cells(0));
      redo();
      EXPECT_EQ(after[length - 1], cells(0));
      undo();
      EXPECT_EQ(before, cells(0));
    }
}
