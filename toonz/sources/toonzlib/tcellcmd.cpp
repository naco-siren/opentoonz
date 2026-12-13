

#include "toonz/tcellcmd.h"

// TnzLib includes
#include "toonz/celldatacore.h"
#include "toonz/preferences.h"
#include "toonz/tcolumncmd.h"
#include "toonz/tlevelcmd.h"
#include "toonz/tscenehandlecore.h"
#include "toonz/tstageobject.h"
#include "toonz/tstageobjectcmd.h"
#include "toonz/txsheet.h"
#include "toonz/txsheethandlecore.h"
#include "toonz/txshcell.h"
#include "toonz/txshchildlevel.h"
#include "toonz/txshcolumn.h"
#include "toonz/txshlevel.h"

// TnzCore includes
#include "cellposition.h"
#include "tmessage.h"
#include "ttranslatabletext.h"
#include "tundo.h"

#include "historytypes.h"

#include <algorithm>
#include <map>
#include <memory>

namespace {

struct CellRect {
  int r0, c0, r1, c1;

  int rowCount() const { return r1 - r0 + 1; }
  int colCount() const { return c1 - c0 + 1; }
  bool isEmpty() const { return r0 > r1 || c0 > c1; }
};

//-----------------------------------------------------------------------------

bool containsSoundColumn(TXsheet *xsh, int c0, int c1) {
  for (int c = c0; c <= c1; c++) {
    TXshColumn *column = xsh->getColumn(c);
    if (column && column->getSoundColumn()) return true;
  }
  return false;
}

//-----------------------------------------------------------------------------

bool pasteCellsWithoutUndo(TXsheet *xsh, const TCellDataCore &data, int r0,
                           int c0, int &r1, int &c1, bool insert = true,
                           bool doZeraryClone = true) {
  if (r0 < 0 || c0 < 0) return false;
  return data.getCells(xsh, r0, c0, r1, c1, insert, doZeraryClone, false);
}

//-----------------------------------------------------------------------------
// When the column becomes empty after deletion, TColumnCmd::deleteColumns()
// takes care of column related operations like disconnecting from fx nodes
// etc.

void deleteCellsWithoutUndo(TXsheet *xsh, const CellRect &range,
                            bool doShift) {
  try {
    for (int c = range.c0; c <= range.c1; c++) {
      if (xsh->isColumnEmpty(c)) continue;

      if (doShift)
        xsh->removeCells(range.r0, c, range.rowCount());
      else
        xsh->clearCells(range.r0, c, range.rowCount());
    }
  } catch (...) {
    reportError(TTranslatableText(
        "QObject",
        QT_TRANSLATE_NOOP("QObject",
                          "It is not possible to delete the selection.")));
  }
}

//-----------------------------------------------------------------------------

void cutCellsWithoutUndo(const TXsheetCmdContext &ctx, const CellRect &range) {
  TXsheet *xsh = ctx.xsheet->getXsheet();
  for (int c = range.c0; c <= range.c1; c++)
    xsh->removeCells(range.r0, c, range.rowCount());
  if (ctx.dropCellSelection) ctx.dropCellSelection();
}

//=============================================================================
//  CellsUndo: the undo of a command on a range of cells
//-----------------------------------------------------------------------------

class CellsUndo : public TUndo {
protected:
  TXsheetCmdContext m_ctx;
  CellRect m_range;
  bool m_containsSoundColumn = false;

public:
  CellsUndo(const CellRect &range, const TXsheetCmdContext &ctx)
      : m_ctx(ctx), m_range(range) {}

  int getSize() const override { return sizeof(*this); }
  int getHistoryType() override { return HistoryType::Xsheet; }

protected:
  TXsheet *xsheet() const { return m_ctx.xsheet->getXsheet(); }

  void notify() const {
    m_ctx.xsheet->notifyXsheetChanged();
    if (m_containsSoundColumn) m_ctx.xsheet->notifyXsheetSoundChanged();
  }
};

//=============================================================================
//  PasteCellsUndo
//-----------------------------------------------------------------------------

class PasteCellsUndo final : public CellsUndo {
  TCellDataCore m_data;
  std::map<int, std::string> m_oldEmptyColumnNames;

public:
  PasteCellsUndo(const CellRect &range, const TXsheetCmdContext &ctx,
                 const std::map<int, std::string> &oldEmptyColumnNames)
      : CellsUndo(range, ctx), m_oldEmptyColumnNames(oldEmptyColumnNames) {
    m_data.setCells(xsheet(), range.r0, range.c0, range.r1, range.c1);
    m_containsSoundColumn = containsSoundColumn(xsheet(), range.c0, range.c1);
  }

  void undo() const override {
    TXsheet *xsh = xsheet();
    for (const auto &item : m_oldEmptyColumnNames)
      xsh->getStageObject(TStageObjectId::ColumnId(item.first))
          ->setName(item.second);

    cutCellsWithoutUndo(m_ctx, m_range);
    notify();
  }

  void redo() const override {
    int r1, c1;
    pasteCellsWithoutUndo(xsheet(), m_data, m_range.r0, m_range.c0, r1, c1,
                          true, false);
    notify();
  }

  std::wstring getHistoryString() override {
    return uiText("QObject", QT_TRANSLATE_NOOP("QObject", "Paste Cells"));
  }
};

//=============================================================================
//  DeleteCellsUndo
//  Recovering the column information (such as reconnecting nodes) when
//  undoing deletion of entire column will be done by DeleteColumnsUndo which
//  will be called in the same undo block. So here we only need to recover the
//  cell arrangement.
//-----------------------------------------------------------------------------

class DeleteCellsUndo final : public CellsUndo {
  TCellDataCore m_data;
  bool m_doShift;  // whether clear cell or remove and shift cells up

public:
  DeleteCellsUndo(const CellRect &range, const TCellDataCore &data,
                  bool doShift, const TXsheetCmdContext &ctx)
      : CellsUndo(range, ctx), m_data(data), m_doShift(doShift) {
    m_containsSoundColumn = containsSoundColumn(xsheet(), range.c0, range.c1);
  }

  void undo() const override {
    int r1, c1;
    // insert cells if the delete operation had shifted cells up
    pasteCellsWithoutUndo(xsheet(), m_data, m_range.r0, m_range.c0, r1, c1,
                          m_doShift, false);
    notify();
  }

  void redo() const override {
    deleteCellsWithoutUndo(xsheet(), m_range, m_doShift);
    notify();
  }

  std::wstring getHistoryString() override {
    return uiText("QObject", QT_TRANSLATE_NOOP("QObject", "Delete Cells"));
  }
};

//=============================================================================
//  CutCellsUndo
//  Just like DeleteCellsUndo, recovering the column information (such as
//  reconnecting nodes) when undoing deletion of entire column will be done
//  by DeleteColumnsUndo which will be called in the same undo block.
//-----------------------------------------------------------------------------

class CutCellsUndo final : public CellsUndo {
  TCellDataCore m_data;

public:
  CutCellsUndo(const CellRect &range, const TXsheetCmdContext &ctx)
      : CellsUndo(range, ctx) {
    m_data.setCells(xsheet(), range.r0, range.c0, range.r1, range.c1);
    m_containsSoundColumn = containsSoundColumn(xsheet(), range.c0, range.c1);
  }

  void undo() const override {
    int r1, c1;
    pasteCellsWithoutUndo(xsheet(), m_data, m_range.r0, m_range.c0, r1, c1);
    notify();
  }

  void redo() const override {
    cutCellsWithoutUndo(m_ctx, m_range);
    notify();
  }

  std::wstring getHistoryString() override {
    return uiText("QObject", QT_TRANSLATE_NOOP("QObject", "Cut Cells"));
  }
};

//=============================================================================
//  InsertUndo
//-----------------------------------------------------------------------------

class InsertUndo final : public CellsUndo {
public:
  InsertUndo(const CellRect &range, const TXsheetCmdContext &ctx)
      : CellsUndo(range, ctx) {
    m_containsSoundColumn = containsSoundColumn(xsheet(), range.c0, range.c1);
  }

  void undo() const override {
    for (int c = m_range.c0; c <= m_range.c1; c++)
      xsheet()->removeCells(m_range.r0, c, m_range.rowCount());
    notify();
  }

  void redo() const override {
    for (int c = m_range.c0; c <= m_range.c1; c++)
      xsheet()->insertCells(m_range.r0, c, m_range.rowCount());
    notify();
  }

  std::wstring getHistoryString() override {
    return uiText("QObject", QT_TRANSLATE_NOOP("QObject", "Insert Cells"));
  }
};

//=============================================================================
//  StepUndo
//-----------------------------------------------------------------------------

class StepUndo final : public CellsUndo {
  int m_step;
  std::vector<TXshCell> m_cells;

public:
  StepUndo(const CellRect &range, int step, const TXsheetCmdContext &ctx)
      : CellsUndo(range, ctx), m_step(step) {
    assert(!range.isEmpty() && step > 0);
    for (int r = range.r0; r <= range.r1; ++r)
      for (int c = range.c0; c <= range.c1; ++c)
        m_cells.push_back(xsheet()->getCell(r, c));
  }

  void redo() const override {
    xsheet()->stepCells(m_range.r0, m_range.c0, m_range.r1, m_range.c1, m_step);
    notifyStep();
  }

  void undo() const override {
    TXsheet *xsh = xsheet();
    for (int c = m_range.c0; c <= m_range.c1; ++c)
      xsh->removeCells(m_range.r1 + 1, c, m_range.rowCount() * (m_step - 1));

    int k = 0;
    for (int r = m_range.r0; r <= m_range.r1; ++r)
      for (int c = m_range.c0; c <= m_range.c1; ++c) {
        if (m_cells[k].isEmpty())
          xsh->clearCells(r, c);
        else
          xsh->setCell(r, c, m_cells[k]);
        k++;
      }
    notifyStep();
  }

  std::wstring getHistoryString() override {
    return withArgs(uiText("QObject", QT_TRANSLATE_NOOP("QObject", "Step %1")),
                    {std::to_wstring(m_step)});
  }

private:
  void notifyStep() const {
    m_ctx.xsheet->notifyXsheetChanged();
    m_ctx.scene->setDirtyFlag(true);
  }
};

//=============================================================================
//  ChangeStepUndo: the undo of reset, increase and decrease step. It puts the
//  cells back in place of the ones the command left.
//-----------------------------------------------------------------------------

class ChangeStepUndo : public CellsUndo {
  std::vector<TXshCell> m_cells;  // by column

protected:
  std::vector<int> m_newRowCounts;  // how many rows the command leaves, by
                                    // column

public:
  ChangeStepUndo(const CellRect &range, const TXsheetCmdContext &ctx)
      : CellsUndo(range, ctx) {
    assert(!range.isEmpty());
    for (int c = range.c0; c <= range.c1; ++c)
      for (int r = range.r0; r <= range.r1; ++r)
        m_cells.push_back(xsheet()->getCell(r, c));
  }

  void undo() const override {
    TXsheet *xsh = xsheet();
    int k        = 0;
    for (int c = m_range.c0; c <= m_range.c1; ++c) {
      xsh->removeCells(m_range.r0, c, m_newRowCounts[c - m_range.c0]);

      xsh->insertCells(m_range.r0, c, m_range.rowCount());
      for (int r = m_range.r0; r <= m_range.r1; ++r)
        xsh->setCell(r, c, m_cells[k++]);
    }
    notifyStep();
  }

  int getHistoryType() override { return TUndo::getHistoryType(); }

protected:
  const TXshCell &cell(int r, int c) const {
    return m_cells[(c - m_range.c0) * m_range.rowCount() + r - m_range.r0];
  }

  void notifyStep() const {
    m_ctx.xsheet->notifyXsheetChanged();
    m_ctx.scene->setDirtyFlag(true);
  }
};

//-----------------------------------------------------------------------------

class ResetStepUndo final : public ChangeStepUndo {
public:
  ResetStepUndo(const CellRect &range, const TXsheetCmdContext &ctx)
      : ChangeStepUndo(range, ctx) {
    // one row for each run of equal cells, empty ones too
    for (int c = range.c0; c <= range.c1; ++c) {
      int runs = 1;
      for (int r = range.r0 + 1; r <= range.r1; ++r)
        if (cell(r, c) != cell(r - 1, c)) runs++;
      m_newRowCounts.push_back(runs);
    }
  }

  void redo() const override {
    xsheet()->resetStepCells(m_range.r0, m_range.c0, m_range.r1, m_range.c1);
    notifyStep();
  }
};

//-----------------------------------------------------------------------------

class IncreaseStepUndo final : public ChangeStepUndo {
public:
  mutable int m_newR1;  //!< r1 updated by TXsheet::increaseStepCells()

  IncreaseStepUndo(const CellRect &range, const TXsheetCmdContext &ctx)
      : ChangeStepUndo(range, ctx), m_newR1(range.r1) {
    for (int c = range.c0; c <= range.c1; ++c) {
      TXshCell prevCell;
      int inserted = 0;
      for (int r = range.r0; r <= range.r1; ++r)
        if (prevCell != cell(r, c)) {
          prevCell = cell(r, c);
          inserted++;
        }
      m_newRowCounts.push_back(range.rowCount() + inserted);
    }
  }

  void redo() const override {
    m_newR1 = m_range.r1;
    xsheet()->increaseStepCells(m_range.r0, m_range.c0, m_newR1, m_range.c1);
    notifyStep();
  }
};

//-----------------------------------------------------------------------------

class DecreaseStepUndo final : public ChangeStepUndo {
public:
  mutable int m_newR1;  //!< r1 updated by TXsheet::decreaseStepCells()

  DecreaseStepUndo(const CellRect &range, const TXsheetCmdContext &ctx)
      : ChangeStepUndo(range, ctx), m_newR1(range.r1) {
    for (int c = range.c0; c <= range.c1; ++c) {
      TXshCell prevCell = cell(range.r0, c);
      int removedCount  = 0;
      bool removed      = false;
      for (int r = range.r0 + 1; r <= range.r1; ++r)
        if (prevCell == cell(r, c)) {
          if (!removed) {
            removed = true;
            removedCount++;
          }
        } else {
          removed  = false;
          prevCell = cell(r, c);
        }
      m_newRowCounts.push_back(range.rowCount() - removedCount);
    }
  }

  void redo() const override {
    m_newR1 = m_range.r1;
    xsheet()->decreaseStepCells(m_range.r0, m_range.c0, m_newR1, m_range.c1);
    notifyStep();
  }
};

//=============================================================================
//  ReframeUndo
//-----------------------------------------------------------------------------

class ReframeUndo final : public TUndo {
  TXsheetCmdContext m_ctx;
  int m_r0, m_r1;
  int m_step;
  int m_withBlank;
  std::vector<int> m_columns;

  std::vector<int> m_orgRows;
  std::vector<int> m_newRows;
  std::vector<TXshCell> m_cells;

public:
  ReframeUndo(int r0, int r1, const std::vector<int> &columns, int step,
              int withBlank, const TXsheetCmdContext &ctx)
      : m_ctx(ctx), m_r0(r0), m_r1(r1), m_step(step), m_withBlank(withBlank) {
    TXsheet *xsh = m_ctx.xsheet->getXsheet();

    // only the cell columns that are not empty
    for (int c : columns)
      if (!xsh->isColumnEmpty(c) && xsh->getColumn(c)->getCellColumn())
        m_columns.push_back(c);

    // if the bottom cells are followed by hold cells, include them as target
    // rows for each column
    for (int c : m_columns) {
      int rTo                = m_r1;
      TXshCellColumn *column = xsh->getColumn(c)->getCellColumn();
      int colLen0, colLen1;
      column->getRange(colLen0, colLen1);
      TXshCell tmpCell = column->getCell(m_r1);
      while (rTo < colLen1) {
        if (column->getCell(rTo + 1) != tmpCell) break;
        rTo++;
      }
      m_orgRows.push_back(rTo - m_r0 + 1);
    }
    for (int i = 0; i < (int)m_columns.size(); i++)
      for (int r = m_r0; r < m_r0 + m_orgRows[i]; r++)
        m_cells.push_back(xsh->getCell(r, m_columns[i]));
  }

  bool isValid() const { return !m_columns.empty(); }

  int maximumRows() const {
    return m_newRows.empty()
               ? 0
               : *std::max_element(m_newRows.begin(), m_newRows.end());
  }

  void undo() const override {
    if (m_r1 < m_r0 || m_columns.empty()) return;
    TXsheet *xsh = m_ctx.xsheet->getXsheet();

    for (int i = 0; i < (int)m_columns.size(); i++) {
      // the columns the command made shorter get their rows back
      if (m_newRows[i] < m_orgRows[i])
        xsh->insertCells(m_r0 + m_newRows[i], m_columns[i],
                         m_orgRows[i] - m_newRows[i]);
      // the ones it made longer lose the new rows
      else if (m_newRows[i] > m_orgRows[i])
        xsh->removeCells(m_r0 + m_orgRows[i], m_columns[i],
                         m_newRows[i] - m_orgRows[i]);
    }

    int k = 0;
    for (int i = 0; i < (int)m_columns.size(); i++)
      for (int r = m_r0; r < m_r0 + m_orgRows[i]; r++) {
        if (m_cells[k].isEmpty())
          xsh->clearCells(r, m_columns[i]);
        else
          xsh->setCell(r, m_columns[i], m_cells[k]);
        k++;
      }
    m_ctx.xsheet->notifyXsheetChanged();
  }

  void redo() const override {
    if (m_r1 < m_r0 || m_columns.empty()) return;
    for (int i = 0; i < (int)m_columns.size(); i++) reframe(i);
    m_ctx.xsheet->notifyXsheetChanged();
  }

  // the first time
  void onAdd() override {
    if (m_r1 < m_r0 || m_columns.empty()) return;
    for (int i = 0; i < (int)m_columns.size(); i++)
      m_newRows.push_back(reframe(i));

    m_ctx.scene->setDirtyFlag(true);
    m_ctx.xsheet->notifyXsheetChanged();
  }

  int getSize() const override { return sizeof(*this); }

  std::wstring getHistoryString() override {
    if (m_withBlank == -1)
      return withArgs(
          uiText("QObject", QT_TRANSLATE_NOOP("QObject", "Reframe to %1's")),
          {std::to_wstring(m_step)});
    return withArgs(
        uiText("QObject",
               QT_TRANSLATE_NOOP("QObject", "Reframe to %1's with %2 blanks")),
        {std::to_wstring(m_step), std::to_wstring(m_withBlank)});
  }
  int getHistoryType() override { return HistoryType::Xsheet; }

private:
  int reframe(int i) const {
    return m_ctx.xsheet->getXsheet()->reframeCells(
        m_r0, m_r0 + m_orgRows[i] - 1, m_columns[i], m_step, m_withBlank);
  }
};

//-----------------------------------------------------------------------------
// The columns a command empties when it takes the range away, if it may
// (deleting them may break references in expressions).

bool findColumnsToEmpty(const CellRect &range, const TXsheetCmdContext &ctx,
                        std::set<int> &columns) {
  TXsheet *xsh = ctx.xsheet->getXsheet();
  for (int c = range.c0; c <= range.c1; c++) {
    TXshColumnP column = xsh->getColumn(c);
    if (!column || column->isEmpty() || column->isLocked()) continue;
    int r0, r1;
    xsh->getCellRange(c, r0, r1);
    if (range.r0 <= r0 && range.r1 >= r1) columns.insert(c);
  }
  return columns.empty() || !ctx.canDeleteColumns ||
         ctx.canDeleteColumns(columns);
}

//-----------------------------------------------------------------------------

void replaceByEmptyColumn(int c, const TXsheetCmdContext &ctx) {
  std::set<int> columns = {c};
  TColumnCmd::deleteColumns(columns, ctx, true);
  TColumnCmd::insertEmptyColumns({c}, ctx);
}

}  // namespace

//=============================================================================

bool TCellCmd::areColumnsLocked(TXsheet *xsh, int c0, int c1) {
  for (int c = c0; c <= c1; c++) {
    TXshColumn *column = xsh->getColumn(c);
    if (column && !column->isLocked()) return false;
  }
  return true;
}

//-----------------------------------------------------------------------------

TCmdResult TCellCmd::canPasteCells(const TCellDataCore &data, int r0, int c0,
                                   const TXsheetCmdContext &ctx) {
  if (data.getCellCount() == 0)
    return TCmdResult::failed(
        uiText("QObject", QT_TRANSLATE_NOOP("QObject", "No data to paste.")));

  TXsheet *xsh = ctx.xsheet->getXsheet();
  if (!data.canChange(xsh, c0)) return TCmdResult::nothing();

  for (int i = 0; i < data.getCellCount(); i++)
    if (xsh->checkCircularReferences(data.getCell(i)))
      return TCmdResult::failed(uiText(
          "QObject",
          QT_TRANSLATE_NOOP("QObject",
                            "It is not possible to paste the cells: there is a "
                            "circular reference.")));

  return r0 < 0 || c0 < 0 ? TCmdResult::nothing() : TCmdResult::ok();
}

//-----------------------------------------------------------------------------

TCmdResult TCellCmd::pasteCells(const TCellDataCore &data, int &r0, int &c0,
                                int &r1, int &c1,
                                const TXsheetCmdContext &ctx) {
  TCmdResult result = canPasteCells(data, r0, c0, ctx);
  if (!result) return result;

  TXsheet *xsh = ctx.xsheet->getXsheet();

  // pasting cells may change empty column names. So keep old column names for
  // undo
  std::map<int, std::string> emptyColumnNames;
  if (Preferences::instance()->isLinkColumnNameWithLevelEnabled()) {
    for (int c = c0; c < c0 + data.getColCount(); c++) {
      TXshColumn *column = xsh->getColumn(c);
      if (column && !column->isEmpty()) continue;
      TStageObject *object = xsh->getStageObject(TStageObjectId::ColumnId(c));
      emptyColumnNames[c] = object->hasSpecifiedName() ? object->getName() : "";
    }
  }

  if (!pasteCellsWithoutUndo(xsh, data, r0, c0, r1, c1))
    return TCmdResult::nothing();

  TUndoScopedBlock undoBlock;

  // make sure that the pasting levels are registered in the scene cast
  // it may rename the level if there is another level with the same name
  std::set<TXshLevel *> pastedLevels;
  for (int i = 0; i < data.getCellCount(); i++) {
    TXshCell cell = data.getCell(i);
    if (cell.isEmpty()) continue;
    TXshLevel *level = cell.m_level.getPointer();
    if (pastedLevels.insert(level).second && level->getChildLevel())
      level->getChildLevel()->getXsheet()->getUsedLevels(pastedLevels);
  }
  TLevelCmd::addMissingLevelsToCast(pastedLevels, ctx);

  TUndoManager::manager()->add(
      new PasteCellsUndo({r0, c0, r1, c1}, ctx, emptyColumnNames));
  ctx.scene->setDirtyFlag(true);
  if (containsSoundColumn(xsh, c0, c1)) ctx.xsheet->notifyXsheetSoundChanged();
  return TCmdResult::ok();
}

//-----------------------------------------------------------------------------

bool TCellCmd::deleteCells(int r0, int c0, int r1, int c1, bool shift,
                           const TXsheetCmdContext &ctx) {
  if (c0 < 0) c0 = 0;  // Ignore camera column
  CellRect range = {r0, c0, r1, c1};
  if (range.isEmpty()) return false;
  TXsheet *xsh = ctx.xsheet->getXsheet();
  // if with "Clear Cell" behavior and all the selected cells are already
  // empty, then do nothing
  if (!shift && xsh->isRectEmpty(CellPosition(r0, c0), CellPosition(r1, c1)))
    return false;

  std::set<int> columnsToEmpty;
  if (!findColumnsToEmpty(range, ctx, columnsToEmpty)) return false;

  // Remove implicate cells for the last Frame
  CellRect wholeRange = range;
  if (c0 == c1 && xsh->getCell(r1, c0).getFrameId() != TFrameId::EMPTY_FRAME &&
      xsh->getCell(r1 - 1, c0) != xsh->getCell(r1, c0))
    while (xsh->getCell(wholeRange.r1, c0) ==
           xsh->getCell(wholeRange.r1 + 1, c0))
      ++wholeRange.r1;

  TCellDataCore data;
  data.setCells(xsh, r0, c0, wholeRange.r1, c1);

  TUndoManager *um = TUndoManager::manager();
  if (!columnsToEmpty.empty()) {
    um->beginBlock();
    for (int c : columnsToEmpty) {
      // keep column name if specified
      std::string columnName;
      TStageObjectId id = TStageObjectId::ColumnId(c);
      if (Preferences::instance()->isLinkColumnNameWithLevelEnabled() &&
          xsh->getStageObject(id)->hasSpecifiedName())
        columnName = xsh->getStageObject(id)->getName();

      replaceByEmptyColumn(c, ctx);

      if (!columnName.empty())
        TStageObjectCmd::rename(id, columnName, ctx.xsheet);
    }
  }

  DeleteCellsUndo *undo = new DeleteCellsUndo(wholeRange, data, shift, ctx);
  deleteCellsWithoutUndo(xsh, wholeRange, shift);
  um->add(undo);

  if (!columnsToEmpty.empty()) um->endBlock();

  ctx.scene->setDirtyFlag(true);
  ctx.xsheet->notifyXsheetChanged();
  ctx.xsheet->notifyXsheetSoundChanged();
  return true;
}

//-----------------------------------------------------------------------------

bool TCellCmd::cutCells(int r0, int c0, int r1, int c1,
                        const TXsheetCmdContext &ctx) {
  if (c0 < 0) c0 = 0;  // Ignore camera column
  CellRect range = {r0, c0, r1, c1};
  if (range.isEmpty()) return false;

  std::set<int> columnsToEmpty;
  if (!findColumnsToEmpty(range, ctx, columnsToEmpty)) return false;

  CutCellsUndo *undo = new CutCellsUndo(range, ctx);

  TUndoManager *um = TUndoManager::manager();
  if (!columnsToEmpty.empty()) {
    um->beginBlock();
    for (int c : columnsToEmpty) replaceByEmptyColumn(c, ctx);
  }

  cutCellsWithoutUndo(ctx, range);
  um->add(undo);

  if (!columnsToEmpty.empty()) um->endBlock();

  ctx.scene->setDirtyFlag(true);
  ctx.xsheet->notifyXsheetChanged();
  ctx.xsheet->notifyXsheetSoundChanged();
  return true;
}

//-----------------------------------------------------------------------------

void TCellCmd::insertCells(int r0, int c0, int r1, int c1,
                           const TXsheetCmdContext &ctx) {
  CellRect range = {r0, c0, r1, c1};
  if (range.isEmpty()) return;
  TUndo *undo = new InsertUndo(range, ctx);
  undo->redo();
  TUndoManager::manager()->add(undo);
  ctx.scene->setDirtyFlag(true);
}

//-----------------------------------------------------------------------------

TUndo *TCellCmd::newPasteCellsUndo(int r0, int c0, int r1, int c1,
                                   const TXsheetCmdContext &ctx) {
  return new PasteCellsUndo({r0, c0, r1, c1}, ctx,
                            std::map<int, std::string>());
}

//-----------------------------------------------------------------------------

TUndo *TCellCmd::newInsertCellsUndo(int r0, int c0, int r1, int c1,
                                    const TXsheetCmdContext &ctx) {
  return new InsertUndo({r0, c0, r1, c1}, ctx);
}

//-----------------------------------------------------------------------------

void TCellCmd::stepCells(int r0, int c0, int &r1, int c1, int step,
                         const TXsheetCmdContext &ctx) {
  CellRect range = {r0, c0, r1, c1};
  if (range.isEmpty() || areColumnsLocked(ctx.xsheet->getXsheet(), c0, c1))
    return;
  TUndo *undo = new StepUndo(range, step, ctx);
  TUndoManager::manager()->add(undo);
  undo->redo();
  r1 += (step - 1) * range.rowCount();
}

//-----------------------------------------------------------------------------

void TCellCmd::resetStepCells(int r0, int c0, int r1, int c1,
                              const TXsheetCmdContext &ctx) {
  CellRect range = {r0, c0, r1, c1};
  if (range.isEmpty() || areColumnsLocked(ctx.xsheet->getXsheet(), c0, c1))
    return;
  TUndo *undo = new ResetStepUndo(range, ctx);
  TUndoManager::manager()->add(undo);
  undo->redo();
}

//-----------------------------------------------------------------------------

void TCellCmd::increaseStepCells(int r0, int c0, int &r1, int c1,
                                 const TXsheetCmdContext &ctx) {
  CellRect range = {r0, c0, r1, c1};
  if (range.isEmpty() || areColumnsLocked(ctx.xsheet->getXsheet(), c0, c1))
    return;
  IncreaseStepUndo *undo = new IncreaseStepUndo(range, ctx);
  TUndoManager::manager()->add(undo);
  undo->redo();
  r1 = undo->m_newR1;
}

//-----------------------------------------------------------------------------

void TCellCmd::decreaseStepCells(int r0, int c0, int &r1, int c1,
                                 const TXsheetCmdContext &ctx) {
  CellRect range = {r0, c0, r1, c1};
  if (range.isEmpty()) return;
  DecreaseStepUndo *undo = new DecreaseStepUndo(range, ctx);
  TUndoManager::manager()->add(undo);
  undo->redo();
  r1 = undo->m_newR1;
}

//-----------------------------------------------------------------------------

int TCellCmd::reframeCells(int r0, int r1, const std::vector<int> &columns,
                           int step, const TXsheetCmdContext &ctx,
                           int withBlank) {
  ReframeUndo *undo = new ReframeUndo(r0, r1, columns, step, withBlank, ctx);
  if (!undo->isValid()) {
    delete undo;
    return -1;
  }
  // reframing executed on adding undo
  TUndoManager::manager()->add(undo);
  return undo->maximumRows();
}
