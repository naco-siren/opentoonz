

#include "toonz/tcellcmd.h"

// TnzLib includes
#include "toonz/celldatacore.h"
#include "toonz/preferences.h"
#include "toonz/tcolumncmd.h"
#include "toonz/tdrawingcmd.h"
#include "toonz/tframehandlecore.h"
#include "toonz/tlevelcmd.h"
#include "toonz/tscenehandlecore.h"
#include "toonz/tstageobject.h"
#include "toonz/tstageobjectcmd.h"
#include "toonz/tstageobjecttree.h"
#include "toonz/txsheet.h"
#include "toonz/txsheethandlecore.h"
#include "toonz/txshcell.h"
#include "toonz/txshchildlevel.h"
#include "toonz/txshcolumn.h"
#include "toonz/txshlevel.h"
#include "toonz/txshsimplelevel.h"
#include "toonz/txshsoundtextcolumn.h"
#include "toonz/txshsoundtextlevel.h"

// TnzCore includes
#include "cellposition.h"
#include "tmessage.h"
#include "trandom.h"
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

//-----------------------------------------------------------------------------
// Makes sure that the levels of pasted cells are registered in the scene cast.
// It may rename a level if there is another one with the same name.

void addMissingLevels(const TCellDataCore &data, const TXsheetCmdContext &ctx) {
  std::set<TXshLevel *> levels;
  for (int i = 0; i < data.getCellCount(); i++) {
    TXshCell cell = data.getCell(i);
    if (cell.isEmpty()) continue;
    TXshLevel *level = cell.m_level.getPointer();
    if (levels.insert(level).second && level->getChildLevel())
      level->getChildLevel()->getXsheet()->getUsedLevels(levels);
  }
  TLevelCmd::addMissingLevelsToCast(levels, ctx);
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

  // How many runs of equal cells, empty ones left out, the column has in the
  // range that are at least that long.
  int holdCount(int c, int minLength) const {
    int count = 0;
    for (int r = m_range.r0, next; r <= m_range.r1; r = next) {
      for (next = r + 1; next <= m_range.r1 && cell(next, c) == cell(r, c);)
        ++next;
      if (!cell(r, c).isEmpty() && next - r >= minLength) count++;
    }
    return count;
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
    // one cell more for each drawing
    for (int c = range.c0; c <= range.c1; ++c)
      m_newRowCounts.push_back(range.rowCount() + holdCount(c, 1));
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
    // one cell less for each drawing that has two or more
    for (int c = range.c0; c <= range.c1; ++c)
      m_newRowCounts.push_back(range.rowCount() - holdCount(c, 2));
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

//=============================================================================
//  SheetCellsUndo: the undo of commands that only put the cells in another
//  order or number, by what the xsheet itself does
//-----------------------------------------------------------------------------

class SheetCellsUndo : public CellsUndo {
public:
  using CellsUndo::CellsUndo;

protected:
  void notifyChange() const {
    m_ctx.xsheet->notifyXsheetChanged();
    m_ctx.scene->setDirtyFlag(true);
  }
};

//-----------------------------------------------------------------------------

class ReverseUndo final : public SheetCellsUndo {
public:
  using SheetCellsUndo::SheetCellsUndo;

  void redo() const override {
    xsheet()->reverseCells(m_range.r0, m_range.c0, m_range.r1, m_range.c1);
    notifyChange();
  }
  void undo() const override { redo(); }  // twice is as before

  std::wstring getHistoryString() override {
    return uiText("QObject", QT_TRANSLATE_NOOP("QObject", "Reverse"));
  }
};

//-----------------------------------------------------------------------------

class SwingUndo final : public SheetCellsUndo {
public:
  using SheetCellsUndo::SheetCellsUndo;

  void redo() const override {
    xsheet()->swingCells(m_range.r0, m_range.c0, m_range.r1, m_range.c1);
    notifyChange();
  }

  void undo() const override {
    for (int c = m_range.c0; c <= m_range.c1; ++c)
      xsheet()->removeCells(m_range.r1 + 1, c, m_range.r1 - m_range.r0);
    notifyChange();
  }

  std::wstring getHistoryString() override {
    return uiText("QObject", QT_TRANSLATE_NOOP("QObject", "Swing"));
  }
};

//-----------------------------------------------------------------------------

class RollUndo final : public SheetCellsUndo {
  bool m_up;

public:
  RollUndo(const CellRect &range, bool up, const TXsheetCmdContext &ctx)
      : SheetCellsUndo(range, ctx), m_up(up) {}

  void redo() const override { roll(m_up); }
  void undo() const override { roll(!m_up); }

  std::wstring getHistoryString() override {
    return m_up ? uiText("QObject", QT_TRANSLATE_NOOP("QObject", "Roll Up"))
                : uiText("QObject", QT_TRANSLATE_NOOP("QObject", "Roll Down"));
  }

private:
  void roll(bool up) const {
    if (up)
      xsheet()->rollupCells(m_range.r0, m_range.c0, m_range.r1, m_range.c1);
    else
      xsheet()->rolldownCells(m_range.r0, m_range.c0, m_range.r1, m_range.c1);
    notifyChange();
  }
};

//-----------------------------------------------------------------------------

class AutoexposeUndo final : public SheetCellsUndo {
  mutable std::vector<std::pair<TRect, TXshCell>> m_undoCells;
  mutable bool m_done = false;

public:
  using SheetCellsUndo::SheetCellsUndo;

  bool isDone() const { return m_done; }

  void redo() const override {
    m_undoCells.clear();
    m_done = xsheet()->incrementCells(m_range.r0, m_range.c0, m_range.r1,
                                      m_range.c1, m_undoCells);
    notifyChange();
  }

  void undo() const override {
    TXsheet *xsh = xsheet();
    for (int i = m_undoCells.size() - 1; i >= 0; --i) {
      const TRect &r = m_undoCells[i].first;  // x: rows, y: the column
      int size       = r.x1 - r.x0 + 1;

      if (m_undoCells[i].second.isEmpty())
        xsh->removeCells(r.x0, r.y0, size);
      else {
        xsh->insertCells(r.x0, r.y0, size);
        for (int j = 0; j < size; ++j)
          xsh->setCell(r.x0 + j, r.y0, m_undoCells[i].second);
      }
    }
    notifyChange();
  }

  std::wstring getHistoryString() override {
    return uiText("QObject", QT_TRANSLATE_NOOP("QObject", "Autoexpose"));
  }
};

//-----------------------------------------------------------------------------

class RandomUndo final : public SheetCellsUndo {
  std::vector<int> m_shuffle;    // where the cell of each row goes
  std::vector<int> m_unshuffle;  // and back

public:
  RandomUndo(const CellRect &range, unsigned int seed,
             const TXsheetCmdContext &ctx)
      : SheetCellsUndo(range, ctx)
      , m_shuffle(range.rowCount())
      , m_unshuffle(range.rowCount()) {
    TRandom rnd(seed);
    std::vector<std::pair<unsigned int, int>> table(range.rowCount());
    for (int r = 0; r < range.rowCount(); ++r) table[r] = {rnd.getUInt(), r};
    std::sort(table.begin(), table.end());

    for (int r = 0; r < range.rowCount(); ++r) {
      m_shuffle[r]                 = table[r].second;
      m_unshuffle[table[r].second] = r;
    }
  }

  void redo() const override { shuffle(m_shuffle); }
  void undo() const override { shuffle(m_unshuffle); }

  int getSize() const override {
    return sizeof(*this) + 2 * sizeof(int) * m_shuffle.size();
  }

  std::wstring getHistoryString() override {
    return uiText("QObject", QT_TRANSLATE_NOOP("QObject", "Random"));
  }

private:
  void shuffle(const std::vector<int> &to) const {
    const int count = m_range.rowCount();
    std::vector<TXshCell> before(count), after(count);
    for (int c = m_range.c0; c <= m_range.c1; ++c) {
      xsheet()->getCells(m_range.r0, c, count, &before[0]);
      for (int i = 0; i < count; ++i) after[to[i]] = before[i];
      xsheet()->setCells(m_range.r0, c, count, &after[0]);
    }
    notifyChange();
  }
};

//-----------------------------------------------------------------------------

class EachUndo final : public SheetCellsUndo {
  int m_each;
  std::vector<TXshCell> m_cells;  // by row

public:
  EachUndo(const CellRect &range, int each, const TXsheetCmdContext &ctx)
      : SheetCellsUndo(range, ctx), m_each(each) {
    assert(!range.isEmpty() && each > 0);
    for (int r = range.r0; r <= range.r1; ++r)
      for (int c = range.c0; c <= range.c1; ++c)
        m_cells.push_back(xsheet()->getCell(r, c));
  }

  int newRowCount() const { return (m_range.rowCount() + m_each - 1) / m_each; }

  void redo() const override {
    xsheet()->eachCells(m_range.r0, m_range.c0, m_range.r1, m_range.c1, m_each);
    notifyChange();
  }

  void undo() const override {
    TXsheet *xsh = xsheet();
    for (int c = m_range.c0; c <= m_range.c1; ++c)
      xsh->insertCells(m_range.r0 + newRowCount(), c,
                       m_range.rowCount() - newRowCount());

    int k = 0;
    for (int r = m_range.r0; r <= m_range.r1; ++r)
      for (int c = m_range.c0; c <= m_range.c1; ++c, ++k)
        if (m_cells[k].isEmpty())
          xsh->clearCells(r, c);
        else
          xsh->setCell(r, c, m_cells[k]);
    notifyChange();
  }

  std::wstring getHistoryString() override {
    return withArgs(uiText("QObject", QT_TRANSLATE_NOOP("QObject", "Each %1")),
                    {std::to_wstring(m_each)});
  }
};

//=============================================================================
//  OverwriteCellsUndo: the undo of pasting cells, or their numbers alone, in
//  place of the ones that are there
//-----------------------------------------------------------------------------

class OverwriteCellsUndo final : public CellsUndo {
  CellRect m_oldSelection;
  TCellDataCore m_before, m_after;
  std::set<int> m_newColumns;  // the ones that had no cells before
  bool m_onlyNumbers;

public:
  OverwriteCellsUndo(const CellRect &range, const CellRect &oldSelection,
                     const TCellDataCore &before,
                     const std::set<int> &newColumns, bool onlyNumbers,
                     const TXsheetCmdContext &ctx)
      : CellsUndo(range, ctx)
      , m_oldSelection(oldSelection)
      , m_before(before)
      , m_newColumns(newColumns)
      , m_onlyNumbers(onlyNumbers) {
    m_after.setCells(xsheet(), range.r0, range.c0, range.r1, range.c1);
    m_containsSoundColumn =
        !onlyNumbers && containsSoundColumn(xsheet(), range.c0, range.c1);
  }

  void undo() const override {
    TXsheet *xsh = xsheet();
    cutCellsWithoutUndo(m_ctx, m_range);

    for (int c : m_newColumns) {
      if (!xsh->getColumn(c)) continue;
      xsh->removeColumn(c);
      xsh->insertColumn(c);
    }

    int r1, c1;
    m_before.getCells(xsh, m_range.r0, m_range.c0, r1, c1, true, false, false);

    if (m_ctx.moveCellSelection && m_oldSelection.r0 != -1 &&
        m_oldSelection.c0 != -1)
      m_ctx.moveCellSelection(m_oldSelection.r0, m_oldSelection.c0,
                              m_oldSelection.r1, m_oldSelection.c1);
    notify();
  }

  void redo() const override {
    int r1, c1;
    if (m_after.getCells(xsheet(), m_range.r0, m_range.c0, r1, c1, false,
                         false) &&
        m_ctx.moveCellSelection)
      m_ctx.moveCellSelection(m_range.r0, m_range.c0, r1, c1);
    notify();
  }

  std::wstring getHistoryString() override {
    return m_onlyNumbers
               ? uiText("QObject",
                        QT_TRANSLATE_NOOP("QObject", "Paste Numbers"))
               : uiText("QObject",
                        QT_TRANSLATE_NOOP("QObject", "Overwrite Paste Cells"));
  }
};

//=============================================================================
//  RenameCellsUndo: all the cells of the range become the same
//-----------------------------------------------------------------------------

class RenameCellsUndo final : public CellsUndo {
  TCellDataCore m_before;
  TXshCell m_cell;

public:
  RenameCellsUndo(const CellRect &range, const TXshCell &cell,
                  const TXsheetCmdContext &ctx)
      : CellsUndo(range, ctx), m_cell(cell) {
    m_before.setCells(xsheet(), range.r0, range.c0, range.r1, range.c1);
  }

  void undo() const override {
    for (int c = m_range.c0; c <= m_range.c1; c++)
      xsheet()->clearCells(m_range.r0, c, m_range.rowCount());
    int r1, c1;
    pasteCellsWithoutUndo(xsheet(), m_before, m_range.r0, m_range.c0, r1, c1,
                          false, false);
    notify();
  }

  void redo() const override {
    TXsheet *xsh = xsheet();
    for (int c = m_range.c0; c <= m_range.c1; c++)
      for (int r = m_range.r0; r <= m_range.r1; r++) xsh->setCell(r, c, m_cell);
    notify();

    const int frame = m_ctx.frame->getFrame();
    if (m_range.r0 <= frame && frame <= m_range.r1) {
      if (m_ctx.currentImageChanged) m_ctx.currentImageChanged();
      xsh->getStageObjectTree()->invalidateAll();
    }
  }

  std::wstring getHistoryString() override {
    return withArgs(
        uiText("QObject",
               QT_TRANSLATE_NOOP("QObject",
                                 "Rename Cell  at Column %1  Frame %2")),
        {numbers(m_range.c0, m_range.c1), numbers(m_range.r0, m_range.r1)});
  }

private:
  static std::wstring numbers(int from, int to) {
    std::wstring s = std::to_wstring(from + 1);
    if (from != to) s += L" - " + std::to_wstring(to + 1);
    return s;
  }
};

//=============================================================================
//  FillEmptyCellsUndo: a run of empty cells of a column holds the one above
//-----------------------------------------------------------------------------

class FillEmptyCellsUndo final : public CellsUndo {
  TXshCell m_cell;

public:
  FillEmptyCellsUndo(int r0, int r1, int c, const TXshCell &cell,
                     const TXsheetCmdContext &ctx)
      : CellsUndo({r0, c, r1, c}, ctx), m_cell(cell) {}

  void undo() const override {
    xsheet()->clearCells(m_range.r0, m_range.c0, m_range.rowCount());
    notify();
  }

  void redo() const override {
    for (int r = m_range.r0; r <= m_range.r1; r++)
      xsheet()->setCell(r, m_range.c0, m_cell);
    notify();
  }

  std::wstring getHistoryString() override {
    return uiText("QObject",
                  QT_TRANSLATE_NOOP("QObject", "Fill In Empty Cells"));
  }
};

//=============================================================================
//  SheetChangedUndo: in a block of undos of a level, tells the sheet's
//  listeners at the end of undoing (it is the first), or redoing (the last)
//-----------------------------------------------------------------------------

class SheetChangedUndo final : public TUndo {
  TXsheetCmdContext m_ctx;
  bool m_first;

public:
  SheetChangedUndo(bool first, const TXsheetCmdContext &ctx)
      : m_ctx(ctx), m_first(first) {}

  void undo() const override {
    if (m_first) notify();
  }
  void redo() const override {
    if (!m_first) notify();
  }
  int getSize() const override { return sizeof(*this); }

private:
  void notify() const {
    m_ctx.xsheet->notifyXsheetChanged();
    m_ctx.scene->setDirtyFlag(true);
  }
};

//-----------------------------------------------------------------------------
// The drawings the cells of the column show get the numbers of the rows they
// begin at.

void renumberDrawings(int col, int r0, int r1, const TXsheetCmdContext &ctx) {
  // by the level's place in memory, then the frame, as it always was
  struct Less {
    bool operator()(const TXshCell &a, const TXshCell &b) const {
      if (a.getSimpleLevel() != b.getSimpleLevel())
        return a.getSimpleLevel() < b.getSimpleLevel();
      return a.m_frameId < b.m_frameId;
    }
  };
  std::map<TXshCell, TXshCell, Less> newCells;
  std::map<TXshSimpleLevel *, std::vector<std::pair<TFrameId, TFrameId>>>
      tables;

  TXsheet *xsh = ctx.xsheet->getXsheet();
  for (int r = r0; r <= r1; ++r) {
    const TXshCell cell = xsh->getCell(r, col);
    TXshSimpleLevel *sl = cell.isEmpty() ? nullptr : cell.getSimpleLevel();
    if (!sl || (r > 0 && xsh->getCell(r - 1, col) == cell)) continue;
    TXshCell &to = newCells[cell];
    if (!to.isEmpty()) continue;

    const TFrameId fid = cell.getFrameId();
    to                 = TXshCell(
        sl, TFrameId(r + 1, 0, fid.getZeroPadding(), fid.getStartSeqInd()));
    if (sl->isFid(fid)) tables[sl].push_back({fid, to.m_frameId});
  }

  // (this looks for a free letter where a number is taken)
  for (const auto &t : tables)
    TDrawingCmd::renumberFrames(t.first, t.second, ctx, true);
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

  addMissingLevels(data, ctx);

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

//=============================================================================

namespace {

// Puts a command that is its own redo in the history, and does it.
void addAndDo(TUndo *undo) {
  TUndoManager::manager()->add(undo);
  undo->redo();
}

}  // namespace

//-----------------------------------------------------------------------------

void TCellCmd::reverseCells(int r0, int c0, int r1, int c1,
                            const TXsheetCmdContext &ctx) {
  CellRect range = {r0, c0, r1, c1};
  if (!range.isEmpty()) addAndDo(new ReverseUndo(range, ctx));
}

//-----------------------------------------------------------------------------

void TCellCmd::swingCells(int r0, int c0, int r1, int c1,
                          const TXsheetCmdContext &ctx) {
  CellRect range = {r0, c0, r1, c1};
  if (!range.isEmpty()) addAndDo(new SwingUndo(range, ctx));
}

//-----------------------------------------------------------------------------

void TCellCmd::rollCells(int r0, int c0, int r1, int c1, bool up,
                         const TXsheetCmdContext &ctx) {
  CellRect range = {r0, c0, r1, c1};
  if (!range.isEmpty()) addAndDo(new RollUndo(range, up, ctx));
}

//-----------------------------------------------------------------------------

void TCellCmd::shuffleCells(int r0, int c0, int r1, int c1, unsigned int seed,
                            const TXsheetCmdContext &ctx) {
  CellRect range = {r0, c0, r1, c1};
  if (!range.isEmpty()) addAndDo(new RandomUndo(range, seed, ctx));
}

//-----------------------------------------------------------------------------

TCmdResult TCellCmd::autoexposeCells(int r0, int c0, int r1, int c1,
                                     const TXsheetCmdContext &ctx) {
  CellRect range = {r0, c0, r1, c1};
  if (range.isEmpty()) return TCmdResult::nothing();
  auto undo = std::make_unique<AutoexposeUndo>(range, ctx);
  undo->redo();
  if (!undo->isDone())
    return TCmdResult::failed(uiText(
        "QObject",
        QT_TRANSLATE_NOOP("QObject",
                          "Invalid selection: each selected column must "
                          "contain one single level with increasing frame "
                          "numbering.")));
  TUndoManager::manager()->add(undo.release());
  return TCmdResult::ok();
}

//-----------------------------------------------------------------------------

void TCellCmd::eachCells(int r0, int c0, int &r1, int c1, int each,
                         const TXsheetCmdContext &ctx) {
  CellRect range = {r0, c0, r1, c1};
  if (range.isEmpty()) return;
  auto undo = new EachUndo(range, each, ctx);
  addAndDo(undo);
  r1 = r0 + undo->newRowCount() - 1;
}

//-----------------------------------------------------------------------------

TCmdResult TCellCmd::overwriteCells(const TCellDataCore &data, int &r0, int &c0,
                                    int &r1, int &c1,
                                    const TXsheetCmdContext &ctx) {
  TCmdResult result = canPasteCells(data, r0, c0, ctx);
  if (!result) return result;

  TXsheet *xsh                = ctx.xsheet->getXsheet();
  const CellRect oldSelection = {r0, c0, r1, c1};

  TCellDataCore before;
  before.setCells(xsh, r0, c0, r0 + data.getRowCount() - 1,
                  c0 + data.getColCount() - 1);

  if (!data.getCells(xsh, r0, c0, r1, c1, false, true, true))
    return TCmdResult::nothing();
  if (ctx.moveCellSelection) ctx.moveCellSelection(r0, c0, r1, c1);

  // the columns that have no other cells than the pasted ones
  std::set<int> newColumns;
  for (int c = c0; c <= c1; c++) {
    TXshColumn *column = xsh->getColumn(c);
    if (!column) continue;
    int cr0, cr1;
    column->getRange(cr0, cr1);
    if (column->isEmpty() || (cr0 == r0 && cr1 == r1)) newColumns.insert(c);
  }

  {
    TUndoScopedBlock undoBlock;
    addMissingLevels(data, ctx);
    TUndoManager::manager()->add(new OverwriteCellsUndo(
        {r0, c0, r1, c1}, oldSelection, before, newColumns, false, ctx));
  }
  ctx.scene->setDirtyFlag(true);
  if (containsSoundColumn(xsh, c0, c1)) ctx.xsheet->notifyXsheetSoundChanged();
  ctx.xsheet->notifyXsheetChanged();
  return TCmdResult::ok();
}

//-----------------------------------------------------------------------------

TCmdResult TCellCmd::pasteNumbers(const TCellDataCore &data, int &r0, int &c0,
                                  int &r1, int &c1,
                                  const TXsheetCmdContext &ctx) {
  if (data.getCellCount() > 0 && !data.canChange(ctx.xsheet->getXsheet(), c0))
    return TCmdResult::failed(uiText(
        "QObject",
        QT_TRANSLATE_NOOP("QObject",
                          "It is not possible to paste the cells: Some column "
                          "is locked or column type is not match.")));
  TCmdResult result = canPasteCells(data, r0, c0, ctx);
  if (!result) return result;

  TXsheet *xsh                = ctx.xsheet->getXsheet();
  const CellRect oldSelection = {r0, c0, r1, c1};

  // one column's numbers go to every selected one
  r1 = r0 + data.getRowCount() - 1;
  if (data.getColCount() != 1 || c0 == c1) c1 = c0 + data.getColCount() - 1;
  TCellDataCore before;
  before.setCells(xsh, r0, c0, r1, c1);

  if (!data.getNumbers(xsh, ctx.scene->getScene(), r0, c0, r1, c1))
    return TCmdResult::nothing();
  if (ctx.moveCellSelection) ctx.moveCellSelection(r0, c0, r1, c1);

  TUndoManager::manager()->add(new OverwriteCellsUndo(
      {r0, c0, r1, c1}, oldSelection, before, std::set<int>(), true, ctx));
  ctx.scene->setDirtyFlag(true);
  ctx.xsheet->notifyXsheetChanged();
  return TCmdResult::ok();
}

//-----------------------------------------------------------------------------

bool TCellCmd::renameCells(int r0, int c0, int r1, int c1,
                           const std::vector<TXshCell> &cells,
                           const TXsheetCmdContext &ctx) {
  CellRect range = {r0, c0, r1, c1};
  if (range.isEmpty()) return false;
  const bool byColumn = cells.size() > 1;
  assert(!cells.empty() &&
         (!byColumn || (int)cells.size() == range.colCount()));

  TXsheet *xsh = ctx.xsheet->getXsheet();
  bool changes = false;
  for (int c = c0; c <= c1 && !changes; c++)
    for (int r = r0; r <= r1 && !changes; r++)
      changes = xsh->getCell(r, c) != cells[byColumn ? c - c0 : 0];
  if (!changes) return false;

  if (!byColumn) {
    TUndo *undo = new RenameCellsUndo(range, cells[0], ctx);
    undo->redo();
    TUndoManager::manager()->add(undo);
    return true;
  }
  TUndoScopedBlock undoBlock;
  for (int c = c0; c <= c1; c++) {
    TUndo *undo = new RenameCellsUndo({r0, c, r1, c}, cells[c - c0], ctx);
    undo->redo();
    TUndoManager::manager()->add(undo);
  }
  return true;
}

//-----------------------------------------------------------------------------

void TCellCmd::fillEmptyCells(int r0, int c0, int r1, int c1,
                              const TXsheetCmdContext &ctx) {
  if (CellRect{r0, c0, r1, c1}.isEmpty()) return;
  TXsheet *xsh = ctx.xsheet->getXsheet();

  bool found = false;
  for (int c = c0; c <= c1; c++) {
    TXshColumn *column = xsh->getColumn(c);
    if (!column || column->isEmpty() || column->isLocked() ||
        column->getSoundColumn())
      continue;

    for (int r = r1; r >= r0; r--) {
      // the last cell above that is not empty
      int from = r - 1;
      while (from >= 0 && xsh->getCell(from, c).isEmpty()) from--;
      if (from < 0) break;

      const int to = xsh->getCell(r, c).isEmpty() ? r : r - 1;
      if (from == to) continue;

      if (!found) TUndoManager::manager()->beginBlock();
      found = true;
      addAndDo(
          new FillEmptyCellsUndo(from + 1, to, c, xsh->getCell(from, c), ctx));
      r = from;
    }
  }
  if (found) TUndoManager::manager()->endBlock();
  ctx.xsheet->notifyXsheetChanged();
}

//-----------------------------------------------------------------------------

void TCellCmd::renumberDrawings(int r0, int c0, int r1, int c1,
                                const TXsheetCmdContext &ctx) {
  {
    TUndoScopedBlock undoBlock;
    TUndoManager::manager()->add(new SheetChangedUndo(true, ctx));
    for (int c = c1; c >= c0; --c) ::renumberDrawings(c, r0, r1, ctx);
    TUndoManager::manager()->add(new SheetChangedUndo(false, ctx));
  }
  ctx.xsheet->notifyXsheetChanged();
  ctx.scene->setDirtyFlag(true);
}

//=============================================================================
// replaceLevel, renameNotes
//-----------------------------------------------------------------------------
namespace {

class RenameCellUndo final : public CellsUndo {
  TXshCell m_oldCell, m_newCell;

public:
  RenameCellUndo(int row, int col, const TXshCell &oldCell,
                 const TXshCell &newCell, const TXsheetCmdContext &ctx)
      : CellsUndo({row, col, row, col}, ctx)
      , m_oldCell(oldCell)
      , m_newCell(newCell) {}

  void undo() const override { set(m_oldCell); }
  void redo() const override { set(m_newCell); }

  std::wstring getHistoryString() override {
    return withArgs(
        uiText("QObject",
               QT_TRANSLATE_NOOP("QObject",
                                 "Rename Cell  at Column %1  Frame %2")),
        {std::to_wstring(m_range.c0 + 1), std::to_wstring(m_range.r0 + 1)});
  }

private:
  void set(const TXshCell &cell) const {
    if (cell.isEmpty())
      xsheet()->clearCells(m_range.r0, m_range.c0);
    else
      xsheet()->setCell(m_range.r0, m_range.c0, cell);
    notify();
  }
};

//-----------------------------------------------------------------------------

// A cell of notes: its frame of the level, and the text of that.
struct Note {
  TXshCell cell;
  std::wstring text;

  int index() const { return cell.getFrameId().getNumber() - 1; }
};

class RenameNoteUndo final : public CellsUndo {
  Note m_before, m_after;

public:
  RenameNoteUndo(int row, int col, const Note &before, const Note &after,
                 const TXsheetCmdContext &ctx)
      : CellsUndo({row, col, row, col}, ctx)
      , m_before(before)
      , m_after(after) {}

  void undo() const override { set(m_before); }
  void redo() const override { set(m_after); }

  std::wstring getHistoryString() override {
    return withArgs(
        uiText("QObject", QT_TRANSLATE_NOOP(
                              "QObject", "Change Text at Column %1  Frame %2")),
        {std::to_wstring(m_range.c0 + 1), std::to_wstring(m_range.r0 + 1)});
  }

  void set(const Note &note) const {
    if (note.cell.isEmpty())
      xsheet()->clearCells(m_range.r0, m_range.c0);
    else {
      xsheet()->setCell(m_range.r0, m_range.c0, note.cell);
      note.cell.getSoundTextLevel()->setFrameTextW(note.index(), note.text);
    }
    notify();
  }
};

// A frame the column's level does not have yet, or the first one of a new
// level.
TXshCell newNote(TXsheet *xsh, int col) {
  const int last = xsh->getColumn(col)->getSoundTextColumn()->getMaxFrame();
  TXshSoundTextLevelP level =
      last < 0 ? nullptr : xsh->getCell(last, col).getSoundTextLevel();
  if (!level) {
    level = new TXshSoundTextLevel();
    level->setType(SND_TXT_XSHLEVEL);
  }
  return TXshCell(level.getPointer(),
                  TFrameId(int(level->m_framesText.size()) + 1));
}

}  // namespace

//-----------------------------------------------------------------------------

bool TCellCmd::replaceLevel(int r0, int c0, int r1, int c1, TXshLevel *level,
                            const TXsheetCmdContext &ctx) {
  TXsheet *xsh = ctx.xsheet->getXsheet();
  bool changed = false;
  TUndoScopedBlock undoBlock;
  for (int c = c0; c <= c1; c++)
    for (int r = r0; r <= r1; r++) {
      const TXshCell before = xsh->getCell(r, c);
      if (!before.m_level || before.m_level.getPointer() == level) continue;
      TXshCell after(before);
      after.m_level = level;
      xsh->setCell(r, c, after);
      TUndoManager::manager()->add(
          new RenameCellUndo(r, c, before, after, ctx));
      changed = true;
    }
  if (!changed) return false;
  ctx.scene->setDirtyFlag(true);
  ctx.xsheet->notifyXsheetChanged();
  return true;
}

//-----------------------------------------------------------------------------

bool TCellCmd::renameNotes(int r0, int r1, int col, const std::wstring &text,
                           const TXsheetCmdContext &ctx) {
  TXsheet *xsh       = ctx.xsheet->getXsheet();
  TXshColumn *column = xsh->getColumn(col);
  if (!column || !column->getSoundTextColumn() || column->isLocked())
    return false;

  TUndoScopedBlock undoBlock;
  for (int row = r0; row <= r1; row++) {
    Note before;
    before.cell = xsh->getCell(row, col);
    if (TXshSoundTextLevel *level = before.cell.getSoundTextLevel())
      before.text = level->getFrameTextW(before.index());

    Note after(before);
    after.text = text;

    Note above;
    if (row > 0) above.cell = xsh->getCell(row - 1, col);
    if (TXshSoundTextLevel *level = above.cell.getSoundTextLevel()) {
      above.text = level->getFrameTextW(above.index());
      if (above.text == text || text.empty())
        after = above;
      else if (before.text == above.text)
        after.cell = TXshCell();  // it does not go on with that one any more
    }
    if (after.cell.isEmpty()) after.cell = newNote(xsh, col);

    xsh->setCell(row, col, after.cell);
    after.cell.getSoundTextLevel()->setFrameTextW(after.index(), after.text);
    TUndoManager::manager()->add(
        new RenameNoteUndo(row, col, before, after, ctx));
  }
  ctx.scene->setDirtyFlag(true);
  ctx.xsheet->notifyXsheetChanged();
  return true;
}

//=============================================================================
// timeStretch
//-----------------------------------------------------------------------------

namespace {

class TimeStretchUndo final : public CellsUndo {
  int m_rows;
  int m_selectedC0, m_selectedC1;
  std::vector<TXshCell> m_cells;  // of the first column, then the next one

  void notify(int rows) const {
    if (m_selectedC0 <= m_selectedC1 && m_ctx.moveCellSelection)
      m_ctx.moveCellSelection(m_range.r0, m_selectedC0, m_range.r0 + rows - 1,
                              m_selectedC1);
    m_ctx.xsheet->notifyXsheetChanged();
    m_ctx.xsheet->notifyXsheetSoundChanged();
  }

public:
  TimeStretchUndo(const CellRect &range, int rows, int selectedC0,
                  int selectedC1, const TXsheetCmdContext &ctx)
      : CellsUndo(range, ctx)
      , m_rows(rows)
      , m_selectedC0(selectedC0)
      , m_selectedC1(selectedC1) {
    for (int c = range.c0; c <= range.c1; c++)
      for (int r = range.r0; r <= range.r1; r++)
        m_cells.push_back(xsheet()->getCell(r, c));
  }

  void undo() const override {
    const int rows = m_range.rowCount();
    size_t k       = 0;
    for (int c = m_range.c0; c <= m_range.c1; c++) {
      if (rows > m_rows)
        xsheet()->insertCells(m_range.r0, c, rows - m_rows);
      else
        xsheet()->removeCells(m_range.r1 + 1, c, m_rows - rows);
      for (int r = m_range.r0; r <= m_range.r1; r++)
        xsheet()->setCell(r, c, m_cells[k++]);
    }
    notify(rows);
  }

  void redo() const override {
    xsheet()->timeStretch(m_range.r0, m_range.c0, m_range.r1, m_range.c1,
                          m_rows);
    notify(m_rows);
  }

  int getSize() const override {
    return sizeof(*this) + m_cells.size() * sizeof(TXshCell);
  }

  std::wstring getHistoryString() override {
    return uiText("QObject", QT_TRANSLATE_NOOP("QObject", "Time Stretch"));
  }
};

}  // namespace

//-----------------------------------------------------------------------------

bool TCellCmd::timeStretch(int r0, int c0, int r1, int c1, int rows,
                           int selectedC0, int selectedC1,
                           const TXsheetCmdContext &ctx) {
  const CellRect range = {r0, c0, r1, c1};
  if (range.isEmpty() || rows < 1 || rows == range.rowCount()) return false;
  ctx.scene->setDirtyFlag(true);
  addAndDo(new TimeStretchUndo(range, rows, selectedC0, selectedC1, ctx));
  return true;
}

//=============================================================================
// repeatCells
//-----------------------------------------------------------------------------

namespace {

class RepeatUndo final : public CellsUndo {
  int m_upTo;

public:
  RepeatUndo(const CellRect &range, int upTo, const TXsheetCmdContext &ctx)
      : CellsUndo(range, ctx), m_upTo(upTo) {}

  void undo() const override {
    for (int c = m_range.c0; c <= m_range.c1; c++)
      xsheet()->removeCells(m_range.r1 + 1, c, m_upTo - m_range.r1);
    m_ctx.xsheet->notifyXsheetChanged();
  }

  void redo() const override {
    xsheet()->duplicateCells(m_range.r0, m_range.c0, m_range.r1, m_range.c1,
                             m_upTo);
    m_ctx.xsheet->notifyXsheetChanged();
  }

  std::wstring getHistoryString() override {
    return uiText("QObject", QT_TRANSLATE_NOOP("QObject", "Duplicate"));
  }
};

}  // namespace

//-----------------------------------------------------------------------------

bool TCellCmd::repeatCells(int r0, int c0, int r1, int c1, int upTo,
                           const TXsheetCmdContext &ctx) {
  const CellRect range = {r0, c0, r1, c1};
  if (range.isEmpty() || upTo <= r1) return false;
  ctx.scene->setDirtyFlag(true);
  addAndDo(new RepeatUndo(range, upTo, ctx));
  return true;
}

//=============================================================================
// autoInputNumbers
//-----------------------------------------------------------------------------

namespace {

class AutoInputUndo final : public TUndo {
  TXsheetCmdContext m_ctx;
  TCellCmd::AutoInput m_input;
  std::vector<int> m_columns;
  std::vector<TXshLevelP> m_levels;
  int m_r0, m_r1;
  bool m_overwrite;
  int m_rows;
  std::vector<TXshCell> m_before;  // when overwriting: the cells there were

  TXsheet *xsheet() const { return m_ctx.xsheet->getXsheet(); }

  int lastOverwritten() const {
    const int last = m_r0 + m_rows - 1;
    return m_r1 == -1 ? last : std::min(m_r1, last);
  }

public:
  AutoInputUndo(const TCellCmd::AutoInput &input,
                const std::vector<int> &columns,
                const std::vector<TXshLevelP> &levels, int r0, int r1,
                bool overwrite, int rows, const TXsheetCmdContext &ctx)
      : m_ctx(ctx)
      , m_input(input)
      , m_columns(columns)
      , m_levels(levels)
      , m_r0(r0)
      , m_r1(r1)
      , m_overwrite(overwrite)
      , m_rows(rows) {
    if (!m_overwrite) return;
    for (int c : m_columns)
      for (int r = m_r0; r <= lastOverwritten(); ++r)
        m_before.push_back(xsheet()->getCell(r, c));
  }

  void undo() const override {
    size_t k = 0;
    for (int c : m_columns) {
      if (!m_overwrite) {
        xsheet()->removeCells(m_r0, c, m_rows);
        continue;
      }
      for (int r = m_r0; r <= lastOverwritten(); ++r, ++k)
        if (m_before[k].isEmpty())
          xsheet()->clearCells(r, c);
        else
          xsheet()->setCell(r, c, m_before[k]);
    }
    m_ctx.xsheet->notifyXsheetChanged();
  }

  void redo() const override {
    xsheet()->autoInputCellNumbers(m_input.increment, m_input.interval,
                                   m_input.step, m_input.repeat, m_input.from,
                                   m_input.to, m_r0, m_r1, m_overwrite,
                                   m_columns, m_levels, m_rows);
    m_ctx.xsheet->notifyXsheetChanged();
  }

  int getSize() const override {
    return sizeof(*this) + m_before.size() * sizeof(TXshCell);
  }

  std::wstring getHistoryString() override {
    return withArgs(
        uiText("QObject",
               QT_TRANSLATE_NOOP("QObject", "Auto Input Cell Numbers : %1")),
        {m_overwrite
             ? uiText("QObject", QT_TRANSLATE_NOOP("QObject", "Overwrite"))
             : uiText("QObject", QT_TRANSLATE_NOOP("QObject", "Insert"))});
  }
  int getHistoryType() override { return HistoryType::Xsheet; }
};

//-----------------------------------------------------------------------------

// How many numbers autoInputNumbers() writes once, in the longest column.
int countNumbers(const TCellCmd::AutoInput &input,
                 const std::vector<TXshLevelP> &levels) {
  const int low  = std::min(input.from, input.to);
  const int high = std::max(input.from, input.to);
  if (input.increment != 0)
    return (high - low + input.increment) / input.increment;

  int count = 0;
  for (const TXshLevelP &level : levels) {
    std::vector<TFrameId> fids;
    level->getFids(fids);
    count = std::max(
        count,
        (int)std::count_if(fids.begin(), fids.end(), [=](const TFrameId &fid) {
          return low <= fid.getNumber() && fid.getNumber() <= high;
        }));
  }
  return count;
}

}  // namespace

//-----------------------------------------------------------------------------

int TCellCmd::autoInputNumbers(const AutoInput &asked,
                               const std::vector<int> &columns,
                               const std::vector<TXshLevelP> &levels, int r0,
                               int r1, bool overwrite,
                               const TXsheetCmdContext &ctx) {
  AutoInput input = asked;
  // the last digit is a letter then
  if (Preferences::instance()->isShowFrameNumberWithLettersEnabled())
    input.increment *= 10;

  const int count = countNumbers(input, levels) * input.repeat;
  if (count <= 0) return 0;
  const int rows = count * input.step + (count - 1) * input.interval;

  ctx.scene->setDirtyFlag(true);
  auto undo =
      new AutoInputUndo(input, columns, levels, r0, r1, overwrite, rows, ctx);
  undo->redo();
  TUndoManager::manager()->add(undo);
  return rows;
}
