#include "toonz/tcelldrag.h"

// TnzLib includes
#include "toonz/stageobjectsdatacore.h"
#include "toonz/tcolumncmd.h"
#include "toonz/toonzscene.h"
#include "toonz/tscenehandlecore.h"
#include "toonz/txshcell.h"
#include "toonz/txshcolumn.h"
#include "toonz/txsheet.h"
#include "toonz/txsheethandlecore.h"
#include "toonz/txshleveltypes.h"
#include "toonz/txshsoundcolumn.h"

// TnzBase includes
#include "tfx.h"

// TnzCore includes
#include "historytypes.h"
#include "ttranslatabletext.h"
#include "tundo.h"

#include <algorithm>
#include <cstdlib>
#include <iterator>
#include <list>
#include <map>
#include <set>

namespace {

std::set<int> columnsFrom(int c, int count) {
  std::set<int> indices;
  for (int i = 0; i < count; i++) indices.insert(c + i);
  return indices;
}

}  // namespace

//=============================================================================
//  TCellMoveDrag::Cells
//  The block: puts its cells in the sheet and takes them back.
//-----------------------------------------------------------------------------

class TCellMoveDrag::Cells {
public:
  TXsheetCmdContext m_ctx;
  int m_startRow, m_startCol;
  int m_row, m_col;
  int m_rowCount, m_colCount;
  int m_qualifiers;

  // Whether the columns where the block was have become empty ones, and
  // whether their properties were put where the block is.
  bool m_startEmptied   = false;
  bool m_columnsPlaced = false;
  // the columns there were before the drag: the drag makes those it goes to
  int m_startColumnCount = 0;

  Cells(int r0, int c0, int r1, int c1, int qualifiers,
        const TXsheetCmdContext &ctx)
      : m_ctx(ctx)
      , m_startRow(r0)
      , m_startCol(c0)
      , m_row(r0)
      , m_col(c0)
      , m_rowCount(r1 - r0 + 1)
      , m_colCount(c1 - c0 + 1)
      , m_qualifiers(qualifiers)
      , m_startColumnCount(ctx.xsheet->getXsheet()->getColumnCount()) {
    assert(m_rowCount > 0);
    assert(m_colCount > 0);
    getCells(m_cells, r0, c0);
    m_oldCells.resize(m_cells.size());

    const int flags = StageObjectsDataCore::eDoClone |
                      StageObjectsDataCore::eResetFxDagPositions;
    const std::set<int> indices = columnsFrom(c0, m_colCount);
    m_columnsData.storeColumns(indices, getXsheet(), flags);
    m_columnsData.storeColumnFxs(indices, getXsheet(), flags);

    if (keepsHolds()) storeHolds();
  }

  TXsheet *getXsheet() const { return m_ctx.xsheet->getXsheet(); }

  // the cells that are where the block goes
  void saveCells() { getCells(m_oldCells, m_row, m_col); }

  void moveCells() const { moveCells(m_row, m_col); }
  void undoMoveCells() const { undoMoveCells(m_row, m_col); }

  void moveCells(int r, int c) const;
  void undoMoveCells(int r, int c) const;
  bool canMoveCells(int r, int c, bool keepInColumns) const;

  void restoreColumns(int c) const;
  void emptyColumns(int c) const;
  void removeNewColumns() const;
  void makeColumns(int c) const;

  TXshColumn::ColumnType getColumnType(int i) const {
    const TXshLevelP &xl = m_cells[i * m_rowCount].m_level;
    return xl ? TXshColumn::toColumnType(xl->getType())
              : TXshColumn::eLevelType;
  }

private:
  std::vector<TXshCell> m_cells;     // column by column
  std::vector<TXshCell> m_oldCells;  // where the block is
  StageObjectsDataCore m_columnsData;

  // The arrangement the inserted block leaves and finds: for each column of
  // the block the rows where the cells change, without the block's own cells
  // (unless it is a copy); known only if the column was there and not locked.
  struct Holds {
    bool known = false;
    std::map<int, TXshCell> changes;
  };
  std::vector<Holds> m_holds;

  bool keepsHolds() const {
    return (m_qualifiers & eInsertCells) && !(m_qualifiers & eOverwriteCells);
  }
  void storeHolds();

  void getCells(std::vector<TXshCell> &cells, int r, int c) const;
  void setCells(const std::vector<TXshCell> &cells, int r, int c) const;
};

//-----------------------------------------------------------------------------

void TCellMoveDrag::Cells::storeHolds() {
  m_holds.resize(m_colCount);
  TXsheet *xsh = getXsheet();
  for (int i = 0; i < m_colCount; i++) {
    TXshColumn *column = xsh->getColumn(m_startCol + i);
    if (!column || !column->getCellColumn() || column->isLocked()) continue;
    m_holds[i].known = true;
    if (column->isEmpty()) continue;

    std::map<int, TXshCell> &changes = m_holds[i].changes;
    int r0, r1;
    column->getRange(r0, r1);
    TXshCell currentCell;
    for (int r = r0; r <= r1 + 1; r++) {
      TXshCell cell = column->getCellColumn()->getCell(r);
      // The cell after the block starts where the block was, even when it
      // repeats the block's last cell (known issue 129: it was not recorded
      // then, and putting the arrangement back lost what was left of the
      // hold, so the result depended on where the pointer had stopped).
      const bool afterBlock =
          !(m_qualifiers & eCopyCells) && r == m_startRow + m_rowCount;
      if (cell == currentCell && !afterBlock) continue;
      if (m_qualifiers & eCopyCells)
        changes[r] = cell;
      else if (r < m_startRow)
        changes[r] = cell;
      else if (r >= m_startRow + m_rowCount)
        changes[r - m_rowCount] = cell;
      currentCell = cell;
    }
  }
}

//-----------------------------------------------------------------------------

void TCellMoveDrag::Cells::getCells(std::vector<TXshCell> &cells, int r,
                                    int c) const {
  cells.assign(m_rowCount * m_colCount, TXshCell());
  TXsheet *xsh = getXsheet();
  for (int i = 0; i < m_colCount; i++) {
    TXshColumn *column = xsh->getColumn(c + i);
    if (column && column->isLocked()) continue;
    xsh->getCells(r, c + i, m_rowCount, &cells[m_rowCount * i]);
  }
}

//-----------------------------------------------------------------------------

void TCellMoveDrag::Cells::setCells(const std::vector<TXshCell> &cells, int r,
                                    int c) const {
  TXsheet *xsh = getXsheet();
  for (int i = 0; i < m_colCount; i++) {
    TXshColumn *column = xsh->getColumn(c + i);
    // skip if columns is locked or doesn't support cells operation
    if (column && (!column->getCellColumn() || column->isLocked())) continue;
    xsh->setCells(r, c + i, m_rowCount, &cells[m_rowCount * i]);
  }
}

//-----------------------------------------------------------------------------

void TCellMoveDrag::Cells::moveCells(int r, int c) const {
  TXsheet *xsh = getXsheet();
  if (m_qualifiers & eInsertCells) {
    for (int i = 0; i < m_colCount; i++) {
      TXshColumn *column = xsh->getColumn(c + i);
      if (!column || !column->getCellColumn() || column->isLocked()) continue;
      xsh->insertCells(r, c + i, m_rowCount);
    }
  }
  setCells(m_cells, r, c);

  // Act like implicit hold when dragging cells with pressing Shift key
  // or dragging Frame cell
  // ( and WITHOUT Alt key ) and dragging within the same column.
  if (!keepsHolds() || c != m_startCol) return;
  for (int i = 0; i < m_colCount; i++) {
    TXshColumn *column = xsh->getColumn(c + i);
    if (!column || !column->getCellColumn() || column->isLocked()) continue;
    if (!m_holds[i].known) continue;

    auto it = m_holds[i].changes.lower_bound(r);
    if (it == m_holds[i].changes.end() || it->first == r) continue;
    // a cell at the bottom of the inserted cells
    TXshCell bottomCell = xsh->getCell(r + m_rowCount - 1, c + i);
    for (int row = r + m_rowCount; row < it->first + m_rowCount; row++)
      xsh->setCell(row, c + i, bottomCell);
  }
}

//-----------------------------------------------------------------------------

void TCellMoveDrag::Cells::undoMoveCells(int r, int c) const {
  TXsheet *xsh = getXsheet();

  if (!(m_qualifiers & eInsertCells)) {
    for (int i = 0; i < m_colCount; i++) xsh->clearCells(r, c + i, m_rowCount);
    if (m_qualifiers & eOverwriteCells) setCells(m_oldCells, r, c);
    return;
  }

  if (!keepsHolds() || r <= 0 || c != m_startCol) {
    for (int i = 0; i < m_colCount; i++) xsh->removeCells(r, c + i, m_rowCount);
    return;
  }

  for (int i = 0; i < m_colCount; i++) {
    TXshColumn *column = xsh->getColumn(c + i);
    if (!column || !column->getCellColumn() || column->isLocked()) continue;
    if (!m_holds[i].known) {
      // there was no column, or a locked one: only the block to take away
      xsh->removeCells(r, c + i, m_rowCount);
      continue;
    }

    // clear the cells and restore original arrangement
    TXshCellColumn *cellColumn = column->getCellColumn();
    int r0, r1;
    cellColumn->getRange(r0, r1);
    cellColumn->clearCells(r0, r1 - r0 + 1);
    const std::map<int, TXshCell> &changes = m_holds[i].changes;
    for (auto it = changes.begin(); it != changes.end(); ++it) {
      auto next = std::next(it);
      if (next == changes.end()) break;
      for (int row = it->first; row < next->first; row++)
        cellColumn->setCell(row, it->second);
    }
  }
}

//-----------------------------------------------------------------------------

bool TCellMoveDrag::Cells::canMoveCells(int r, int c,
                                        bool keepInColumns) const {
  TXsheet *xsh = getXsheet();
  if (c < 0 || (keepInColumns && c > xsh->getColumnCount())) return false;
  if (c != m_startCol) {
    int count = 0;
    for (int i = 0; i < m_colCount; i++) {
      const TXshColumn::ColumnType srcType = getColumnType(i);
      TXshColumn *dstColumn = xsh->getColumn(c + i);
      if (srcType == TXshColumn::eZeraryFxType ||
          srcType == TXshColumn::eSoundTextType)
        return false;
      if (dstColumn && !dstColumn->isEmpty() &&
          dstColumn->getColumnType() != srcType)
        return false;
      if (!dstColumn || !dstColumn->isLocked()) count++;
    }
    if (count == 0) return false;
  }
  if (m_qualifiers & (eInsertCells | eOverwriteCells)) return true;
  for (int i = 0; i < m_colCount; i++)
    for (int j = 0; j < m_rowCount; j++)
      if (!xsh->getCell(r + j, c + i).isEmpty()) return false;
  return true;
}

//-----------------------------------------------------------------------------

// The columns get the properties the block's columns had, but no cells.
void TCellMoveDrag::Cells::restoreColumns(int c) const {
  TXsheet *xsh = getXsheet();
  for (int i = 0; i < m_colCount; i++) xsh->removeColumn(c);
  std::set<int> indices = columnsFrom(c, m_colCount);
  std::list<int> restoredSplineIds;
  m_columnsData.restoreObjects(indices, restoredSplineIds, xsh,
                               StageObjectsDataCore::eDoClone |
                                   StageObjectsDataCore::eResetFxDagPositions);
  for (int i = 0; i < m_colCount; i++) {
    TXshColumn *column = xsh->getColumn(c + i);
    if (!column) continue;
    TXshCellColumn *cellColumn = column->getCellColumn();
    if (!cellColumn) continue;
    int r0 = 0, r1 = -1;
    cellColumn->getRange(r0, r1);
    if (r0 <= r1) cellColumn->clearCells(r0, r1 - r0 + 1);
  }
}

//-----------------------------------------------------------------------------

// The empty columns at the end that the drag made go again (known issue 134:
// an undo left them).
void TCellMoveDrag::Cells::removeNewColumns() const {
  TXsheet *xsh = getXsheet();
  for (int c = xsh->getColumnCount() - 1; c >= m_startColumnCount; c--) {
    TXshColumn *column = xsh->getColumn(c);
    if (column && !column->isEmpty()) break;
    xsh->removeColumn(c);
  }
}

// Columns up to these, for a redo after removeNewColumns().
void TCellMoveDrag::Cells::makeColumns(int c) const {
  TXsheet *xsh = getXsheet();
  while (xsh->getColumnCount() < c + m_colCount)
    xsh->insertColumn(xsh->getColumnCount());
}

//-----------------------------------------------------------------------------

// New empty columns take the place of these.
void TCellMoveDrag::Cells::emptyColumns(int c) const {
  std::set<int> indices = columnsFrom(c, m_colCount);
  TColumnCmd::deleteColumns(indices, m_ctx, false, true);
  TXsheet *xsh = getXsheet();
  for (int i = 0; i < m_colCount; i++) xsh->insertColumn(c);
}

//=============================================================================
//  TCellMoveDrag::Undo
//-----------------------------------------------------------------------------

class TCellMoveDrag::Undo final : public TUndo {
public:
  Cells m_cells;

  Undo(int r0, int c0, int r1, int c1, int qualifiers,
       const TXsheetCmdContext &ctx)
      : m_cells(r0, c0, r1, c1, qualifiers, ctx) {}

  void undo() const override {
    m_cells.undoMoveCells();
    if (m_cells.m_startCol != m_cells.m_col) {
      if (m_cells.m_columnsPlaced) m_cells.emptyColumns(m_cells.m_col);
      if (m_cells.m_startEmptied) m_cells.restoreColumns(m_cells.m_startCol);
    }
    // Undo of moving cells with copy qualifiers does not need to restore the
    // cells at start pos
    if (!(m_cells.m_qualifiers & eCopyCells))
      m_cells.moveCells(m_cells.m_startRow, m_cells.m_startCol);
    m_cells.removeNewColumns();
    select(m_cells.m_startRow, m_cells.m_startCol);
    notify();
  }

  void redo() const override {
    if (m_cells.m_startCol != m_cells.m_col) {
      if (m_cells.m_startEmptied) m_cells.emptyColumns(m_cells.m_startCol);
      if (m_cells.m_columnsPlaced) {
        m_cells.makeColumns(m_cells.m_col);
        m_cells.restoreColumns(m_cells.m_col);
      }
    }

    if (!(m_cells.m_qualifiers & eCopyCells)) {
      if ((m_cells.m_qualifiers & eOverwriteCells) &&
          !(m_cells.m_qualifiers & eInsertCells)) {
        TXsheet *xsh = m_cells.getXsheet();
        for (int i = 0; i < m_cells.m_colCount; i++)
          xsh->clearCells(m_cells.m_startRow, m_cells.m_startCol + i,
                          m_cells.m_rowCount);
      } else
        m_cells.undoMoveCells(m_cells.m_startRow, m_cells.m_startCol);
    }
    m_cells.moveCells();
    select(m_cells.m_row, m_cells.m_col);
    notify();
  }

  // The block where it is now (known issue 155: the selection stayed where it
  // was, on other cells)
  void select(int r, int c) const {
    if (m_cells.m_ctx.selectCells)
      m_cells.m_ctx.selectCells(r, c, r + m_cells.m_rowCount - 1,
                                c + m_cells.m_colCount - 1);
  }

  void notify() const {
    TXsheetHandleCore *xsheet = m_cells.m_ctx.xsheet;
    xsheet->getXsheet()->updateFrameCount();
    xsheet->notifyXsheetChanged();
    if (m_cells.getColumnType(0) == TXshColumn::eSoundType)
      xsheet->notifyXsheetSoundChanged();
  }

  int getSize() const override { return sizeof(*this); }

  std::wstring getHistoryString() override {
    return uiText("QObject", QT_TRANSLATE_NOOP("QObject", "Move Level"));
  }
  int getHistoryType() override { return HistoryType::Xsheet; }
};

//=============================================================================
//  TCellMoveDrag
//-----------------------------------------------------------------------------

TCellMoveDrag::TCellMoveDrag(int r0, int c0, int r1, int c1, int qualifiers,
                             bool keepInColumns, const TXsheetCmdContext &ctx)
    : m_ctx(ctx)
    , m_undo(new Undo(r0, c0, r1, c1, qualifiers, ctx))
    , m_startRow(r0)
    , m_startCol(c0)
    , m_lastRow(r0)
    , m_lastCol(c0)
    , m_aimedRow(r0)
    , m_aimedCol(c0)
    , m_rowCount(r1 - r0 + 1)
    , m_colCount(c1 - c0 + 1)
    , m_qualifiers(qualifiers)
    // Filling the free column must not extend this drag into another one.
    , m_columnLimit(keepInColumns ? ctx.xsheet->getXsheet()->getColumnCount()
                                  : -1)
    , m_validPos(true)
    , m_moved(true) {
  if (qualifiers & eCopyCells) {
    if (qualifiers & eInsertCells)
      m_undo->m_cells.moveCells();
    else
      m_moved = false;
  }
}

//-----------------------------------------------------------------------------

TCellMoveDrag::~TCellMoveDrag() {}

//-----------------------------------------------------------------------------

bool TCellMoveDrag::canMoveColumns(int c) const {
  TXsheet *xsh             = m_ctx.xsheet->getXsheet();
  const bool keepInColumns = m_columnLimit >= 0;
  if (c < 0 || (keepInColumns && c > xsh->getColumnCount())) return false;
  if (c == m_lastCol) return true;

  int count = 0;
  for (int i = 0; i < m_colCount; i++) {
    const int dstIndex = c + i;
    if (keepInColumns && dstIndex > xsh->getColumnCount()) return false;
    TXshColumn *srcColumn = xsh->getColumn(m_lastCol + i);
    if (srcColumn && srcColumn->isLocked()) continue;
    TXshColumn *dstColumn = xsh->getColumn(dstIndex);
    const TXshColumn::ColumnType srcType =
        srcColumn ? srcColumn->getColumnType() : TXshColumn::eLevelType;
    if (srcType == TXshColumn::eZeraryFxType) return false;
    if (dstColumn && !dstColumn->isEmpty() &&
        dstColumn->getColumnType() != srcType)
      return false;
    if (!dstColumn || !dstColumn->isLocked()) count++;
  }
  return count > 0;
}

//-----------------------------------------------------------------------------

// The columns' properties go along: the columns the block leaves empty become
// new ones, the ones where it goes get the properties, if nothing is there.
void TCellMoveDrag::moveColumns(int col) {
  TXsheet *xsh = m_ctx.xsheet->getXsheet();
  Cells &cells = m_undo->m_cells;

  // column empty, no fx
  auto isTotallyEmpty = [xsh](int c) {
    if (c < 0) return false;
    TXshColumn *column = xsh->getColumn(c);
    if (!column) return true;
    if (!column->isEmpty()) return false;
    TFx *fx = column->getFx();
    return !fx || fx->getOutputConnectionCount() == 0;
  };

  bool emptySrc = true, emptyDst = true, lockedDst = false;
  for (int i = 0; i < m_colCount; i++) {
    TXshColumn *src = xsh->getColumn(m_lastCol + i);
    if (src && !src->isEmpty()) emptySrc = false;
    if (!isTotallyEmpty(col + i)) emptyDst = false;
    TXshColumn *dst = xsh->getColumn(col + i);
    if (dst && dst->isLocked()) lockedDst = true;
  }

  if (emptySrc) {
    if (m_lastCol == m_startCol) cells.m_startEmptied = true;
    cells.emptyColumns(m_lastCol);
  }

  if (emptyDst && !lockedDst) {
    if (col == m_startCol)
      cells.m_startEmptied = false;
    else
      cells.m_columnsPlaced = true;
    cells.restoreColumns(col);
  } else
    cells.m_columnsPlaced = false;
}

//-----------------------------------------------------------------------------

bool TCellMoveDrag::moveTo(int row, int col) {
  if (!m_undo) return false;
  if (row < 0) row = 0;
  if (col < 0) col = 0;
  if (m_columnLimit >= 0) {
    if (col > m_columnLimit) col = m_columnLimit;
    if (col + m_colCount - 1 > m_columnLimit) return false;
  }
  if (row == m_aimedRow && col == m_aimedCol) return false;

  const bool otherColumn = col != m_aimedCol;
  m_aimedRow             = row;
  m_aimedCol             = col;

  m_validPos = canMoveColumns(col);
  if (!m_validPos) return false;

  Cells &cells = m_undo->m_cells;
  if (m_moved) cells.undoMoveCells();
  m_validPos = (!m_canMove || m_canMove(row, col)) &&
               cells.canMoveCells(row, col, m_columnLimit >= 0);
  if (m_validPos) {
    if (otherColumn && (m_qualifiers & eMoveColumns)) moveColumns(col);
    m_lastRow   = row;
    m_lastCol   = col;
    cells.m_row = row;
    cells.m_col = col;
    cells.saveCells();
    cells.moveCells();
    m_moved = true;
  } else
    cells.moveCells();

  m_undo->notify();
  return true;
}

//-----------------------------------------------------------------------------

void TCellMoveDrag::end() {
  if (!m_undo) return;
  const bool copyInserted =
      (m_qualifiers & eCopyCells) && (m_qualifiers & eInsertCells);
  if (m_lastRow != m_startRow || m_lastCol != m_startCol || copyInserted)
    TUndoManager::manager()->add(m_undo.release());
  else
    m_undo.reset();
}

//=============================================================================
//  TCellExtendDrag::Sequence
//  What comes after the cells of a column: looks for a rule in the numbers of
//  their frames.
//-----------------------------------------------------------------------------

class TCellExtendDrag::Sequence {
  std::vector<TXshCell> m_sourceCells;
  bool m_sequenceFound = false;
  int m_base = 0, m_inc = 0, m_step = 0, m_offset = 0, m_count = 0;
  int m_firstRow;

  bool m_upwards;

public:
  // row : top row in the selection,   col : current column,  rowCount :
  // selected row count
  Sequence(TXsheet *xsh, int row, int col, int rowCount, bool upwards)
      : m_sourceCells(rowCount, TXshCell())
      , m_firstRow(row)
      , m_upwards(upwards) {
    xsh->getCells(row, col, rowCount, &m_sourceCells[0]);
    if (m_upwards) {
      std::reverse(m_sourceCells.begin(), m_sourceCells.end());
      // the "first row" becomes the bottom-most row for the upper-directional
      // smart tab
      m_firstRow = row + rowCount - 1;
    }
    analyzeCells();
  }

  TFrameId computeFrame(int i) const {
    assert(i >= 0);
    int k = i + m_offset;
    // if there is a large cycle
    if (m_count > 0) k = k % m_count;
    k = m_base + (k / m_step) * m_inc;
    if (m_inc < 0)
      while (k < 1) k += m_base;
    return TFrameId(k);
  }

  void analyzeCells() {
    // se e' vuoto non c'e' sequenza
    if (m_sourceCells.empty()) return;
    TXshCell cell = m_sourceCells[0];
    if (!cell.m_level) return;

    // controllo che tutte le celle appartengano allo stesso livello
    // e che i frameId non abbiano suffissi (es. 0012b)
    // there is no rule if there are different levels in the selection or
    // letters in the frame numbers
    int count = m_sourceCells.size();
    int i;
    for (i = 1; i < count; i++)
      if (m_sourceCells[i].m_level != cell.m_level ||
          !m_sourceCells[i].m_frameId.getLetterW().empty())
        return;

    // check if all the selected cells have the same frame number
    // 'm_base' e' il primo frame number
    m_base = cell.m_frameId.getNumber();
    // cerco il primo cambiamento di frame
    for (i = 1; i < count; i++)
      if (m_sourceCells[i].m_frameId != cell.m_frameId) break;

    // there is no rule if all the selected cells are the same.
    // se sono tutti uguali la sequenza e' banale (e la tratto come
    // se non ci fosse)
    if (i == count) return;

    // check if there is a incremental rule.
    // 'm_inc' e' l'incremento di frame number
    m_inc = m_sourceCells[i].m_frameId.getNumber() - m_base;
    assert(m_inc != 0);
    // 'm_step' e' il numero di volte che viene ripetuto un frame
    m_step = i;
    // se 'm_offset'>0 vuol dire che m_step>1 e la selezione e' partita m_offset
    // celle dopo un cambio di frame
    m_offset = 0;
    if (m_step > 1) {
      // 先頭と異なるセルを仮にループ終端とする
      TFrameId fid(m_sourceCells[m_step].m_frameId);
      // 次にループ終端と異なるセルがくるまでセルを送る
      for (i++; i < count && m_sourceCells[i].m_frameId == fid; i++) {
      }
      // 次のループ終端候補が見つかった
      int step = i - m_step;
      // ループ距離が縮んでいたら規則なし
      if (step < m_step) return;
      m_offset = step - m_step;
      m_step   = step;
    }

    // la sequenza potrebbe essere ciclica. cerco di trovare
    // l'ultimo elemento
    for (; i < count; i++)
      if (m_sourceCells[i].m_frameId != computeFrame(i)) break;
    // check if there are the double loops
    if (i < count) {
      TFrameId first(m_base);
      if (m_sourceCells[i].m_frameId != first) return;
      if (m_step > 1 && ((i + m_offset) % m_step) != 0) return;
      m_count = i + m_offset;

      // controllo che le celle restanti verifichino la sequenza
      for (; i < count; i++)
        if (m_sourceCells[i].m_frameId != computeFrame(i)) return;
    }

    // eureka!
    m_sequenceFound = true;
  }

  TXshCell generate(int row) const {
    int i = row - m_firstRow;

    if (m_upwards) i = -i;

    if (i < 0 || m_sourceCells.empty())
      return TXshCell();
    else if (i < (int)m_sourceCells.size())
      return m_sourceCells[i];
    else if (m_sequenceFound) {
      TXshCell cell;
      cell.m_level   = m_sourceCells[0].m_level;
      cell.m_frameId = computeFrame(i);
      return cell;
    } else {
      i = i % m_sourceCells.size();
      return m_sourceCells[i];
    }
  }
};

//=============================================================================
//  TCellExtendDrag::Undo
//-----------------------------------------------------------------------------

class TCellExtendDrag::Undo final : public TUndo {
  TXsheetCmdContext m_ctx;
  int m_colCount = 0;
  int m_rowCount = 0;
  int m_col = 0, m_row = 0, m_deltaRow = 0;
  std::vector<TXshCell> m_cells;  // row by row
  // the selected cells, r0 c0 r1 c1, before the drag and after it
  int m_before[4] = {0, 0, -1, -1}, m_after[4] = {0, 0, -1, -1};

  bool m_insert;
  bool m_upwards;
  bool m_hasSound;

public:
  Undo(bool insert, bool upwards, bool hasSound, const TXsheetCmdContext &ctx)
      : m_ctx(ctx)
      , m_insert(insert)
      , m_upwards(upwards)
      , m_hasSound(hasSound) {}

  void setCells(int row, int col, int rowCount, int colCount) {
    assert(rowCount > 0 && colCount > 0);
    TXsheet *xsh = m_ctx.xsheet->getXsheet();
    m_row        = row;
    m_col        = col;
    m_rowCount   = rowCount;
    m_colCount   = colCount;
    m_cells.resize(rowCount * colCount, TXshCell());
    int k = 0;
    for (int r = row; r < row + rowCount; r++)
      for (int c = col; c < col + colCount; c++)
        m_cells[k++] = xsh->getCell(r, c);
  }

  void setDeltaRow(int drow) {
    assert(drow != 0);
    m_deltaRow = drow;
  }

  void setSelectedBefore(int r0, int c0, int r1, int c1) {
    m_before[0] = r0, m_before[1] = c0, m_before[2] = r1, m_before[3] = c1;
  }
  void setSelectedAfter(int r0, int c0, int r1, int c1) {
    m_after[0] = r0, m_after[1] = c0, m_after[2] = r1, m_after[3] = c1;
  }

  void undo() const override {
    // undo for shrinking operation -> revert cells
    if (m_deltaRow < 0)
      m_insert ? insertCells() : setCells();
    // undo for stretching operation -> remove cells
    else
      m_insert ? removeCells() : clearCells();
    select(m_before);
    notify();
  }

  void redo() const override {
    // redo for shrinking operation -> remove cells
    if (m_deltaRow < 0)
      m_insert ? removeCells() : clearCells();
    // redo for stretching operation -> revert cells
    else
      m_insert ? insertCells() : setCells();
    select(m_after);
    notify();
  }

  // As the command left them (known issue 154: both dropped the selection)
  void select(const int (&cells)[4]) const {
    if (m_ctx.selectCells)
      m_ctx.selectCells(cells[0], cells[1], cells[2], cells[3]);
    else if (m_ctx.dropSelection)
      m_ctx.dropSelection();
  }

  void notify() const {
    m_ctx.xsheet->notifyXsheetChanged();
    if (m_hasSound) m_ctx.xsheet->notifyXsheetSoundChanged();
  }

  int getSize() const override {
    return sizeof(*this) + sizeof(TXshCell) * m_cells.size();
  }

  std::wstring getHistoryString() override {
    return uiText("QObject",
                  QT_TRANSLATE_NOOP("QObject", "Use Level Extender"));
  }
  int getHistoryType() override { return HistoryType::Xsheet; }

private:
  void removeCells() const {
    const int count = std::abs(m_deltaRow);
    for (int c = m_col; c < m_col + m_colCount; c++)
      m_ctx.xsheet->getXsheet()->removeCells(m_row + m_rowCount - count, c,
                                             count);
  }

  void insertCells() const {
    const int count = std::abs(m_deltaRow);
    const int r0    = m_row + m_rowCount - count;
    for (int c = 0; c < m_colCount; c++) {
      m_ctx.xsheet->getXsheet()->insertCells(r0, m_col + c, count);
      // sound columns too: they put their cells back by the same call
      putCells(r0, m_row + m_rowCount - 1, c);
    }
  }

  // upwards, and without inserting
  void clearCells() const {
    const int count = std::abs(m_deltaRow);
    const int r0    = m_upwards ? m_row : m_row + m_rowCount - count;
    for (int c = m_col; c < m_col + m_colCount; c++)
      m_ctx.xsheet->getXsheet()->clearCells(r0, c, count);
  }

  // upwards, and without inserting
  void setCells() const {
    const int count = std::abs(m_deltaRow);
    for (int c = 0; c < m_colCount; c++) {
      if (m_upwards)
        putCells(m_row, m_row + count - 1, c);
      else
        putCells(m_row + m_rowCount - count, m_row + m_rowCount - 1, c);
    }
  }

  void putCells(int r0, int r1, int c) const {
    TXsheet *xsh = m_ctx.xsheet->getXsheet();
    for (int r = r0; r <= r1; r++)
      xsh->setCell(r, m_col + c, m_cells[(r - m_row) * m_colCount + c]);
  }
};

//=============================================================================
//  TCellExtendDrag
//-----------------------------------------------------------------------------

TCellExtendDrag::TCellExtendDrag(int r0, int c0, int r1, int c1, bool insert,
                                 bool upwards, const TXsheetCmdContext &ctx)
    : m_ctx(ctx)
    , m_colCount(c1 - c0 + 1)
    , m_rowCount(r1 - r0 + 1)
    , m_c0(c0)
    , m_r0(r0)
    , m_r1(r1)
    , m_insert(insert)
    , m_upwards(upwards) {
  if (m_colCount <= 0 || m_rowCount <= 0) return;
  TXsheet *xsh = ctx.xsheet->getXsheet();
  for (int c = c0; c <= c1; c++) {
    TXshColumn *column = xsh->getColumn(c);
    // if insert is false but there are no empty rows under the tab,
    // then switch insert to true so that the operation works anyway
    if (!m_upwards && column && !column->isCellEmpty(r1 + 1)) m_insert = true;
    if (column && column->getSoundColumn()) m_hasSound = true;
    m_columns.push_back(Sequence(xsh, r0, c, m_rowCount, m_upwards));
  }
  m_undo.reset(new Undo(m_insert, m_upwards, m_hasSound, ctx));
  m_undo->setCells(r0, c0, m_rowCount, m_colCount);
  m_undo->setSelectedBefore(r0, c0, r1, c1);
}

//-----------------------------------------------------------------------------

TCellExtendDrag::~TCellExtendDrag() {}

//-----------------------------------------------------------------------------

bool TCellExtendDrag::takeHold(int row) {
  if (!m_undo || m_upwards || row != m_r0 || m_colCount != 1 ||
      m_rowCount != 1)
    return false;
  TXsheet *xsh = m_ctx.xsheet->getXsheet();
  if (!xsh->getCell(m_r0, m_c0).isEmpty())
    while (xsh->getCell(m_r0 - 1, m_c0) == xsh->getCell(m_r0, m_c0)) {
      ++m_rowCount;
      --m_r0;
    }
  m_columns.clear();
  m_columns.push_back(Sequence(xsh, m_r0, m_c0, m_rowCount, false));
  m_undo->setCells(m_r0, m_c0, m_rowCount, m_colCount);
  return true;
}

//-----------------------------------------------------------------------------

bool TCellExtendDrag::dragTo(int row) {
  if (!m_undo) return false;
  return m_upwards ? dragUp(row) : dragDown(row);
}

//-----------------------------------------------------------------------------

bool TCellExtendDrag::dragDown(int row) {
  if (row <= m_r0) row = m_r0 + 1;
  int r1 = row - 1;  // the new last row
  int dr = r1 - m_r1;
  if (dr == 0) return false;
  TXsheet *xsh = m_ctx.xsheet->getXsheet();
  // shrink
  if (dr < 0) {
    for (int c = m_c0; c < m_c0 + m_colCount; c++) {
      // cleared as dragUp() and the redo clear them (known issue 131:
      // they were set empty one by one, which the column of an fx refuses,
      // so only the redo made it shorter)
      if (m_insert)
        xsh->removeCells(row, c, -dr);
      else
        xsh->clearCells(row, c, -dr);
    }
  }
  // extend
  else {
    if (!m_insert) {
      // only over the vacant rows
      int vacant = 0;
      for (bool found = false; vacant < dr; vacant++) {
        for (int c = m_c0; c < m_c0 + m_colCount && !found; c++) {
          TXshColumn *column = xsh->getColumn(c);
          found = column && !column->isCellEmpty(m_r1 + vacant + 1);
        }
        if (found) break;
      }
      if (vacant == 0) return false;
      dr = vacant;
      r1 = m_r1 + dr;
    }

    for (int c = 0; c < m_colCount; c++) {
      TXshColumn *column = xsh->getColumn(m_c0 + c);
      const bool isSound = column && column->getSoundColumn();
      if (m_insert) xsh->insertCells(m_r1 + 1, m_c0 + c, dr);
      for (int r = m_r1 + 1; r <= r1; r++)
        xsh->setCell(r, m_c0 + c,
                     isSound ? TXshCell() : m_columns[c].generate(r));
    }
  }
  m_r1 = r1;
  return true;
}

//-----------------------------------------------------------------------------

bool TCellExtendDrag::dragUp(int row) {
  if (row >= m_r1) row = m_r1 - 1;
  int r0 = std::max(row + 1, 0);

  // only over the vacant rows
  TXsheet *xsh = m_ctx.xsheet->getXsheet();
  int emptyRow = m_r0;
  for (bool found = false; emptyRow > 0; emptyRow--) {
    for (int c = m_c0; c < m_c0 + m_colCount && !found; c++) {
      TXshColumn *column = xsh->getColumn(c);
      found              = column && !column->isCellEmpty(emptyRow - 1);
    }
    if (found) break;
  }
  if (r0 < emptyRow) r0 = emptyRow;

  const int dr = r0 - m_r0;
  if (dr == 0) return false;

  for (int c = 0; c < m_colCount; c++) {
    TXshColumn *column = xsh->getColumn(m_c0 + c);
    if (dr > 0) {  // shrink
      if (column) xsh->clearCells(m_r0, m_c0 + c, dr);
    } else {  // extend
      const bool isSound = column && column->getSoundColumn();
      for (int r = r0; r < m_r0; r++)
        xsh->setCell(r, m_c0 + c,
                     isSound ? TXshCell() : m_columns[c].generate(r));
    }
  }
  m_r0 = r0;
  return true;
}

//-----------------------------------------------------------------------------

void TCellExtendDrag::end() {
  if (!m_undo) return;
  const int delta = m_r1 - (m_r0 + m_rowCount - 1);
  if (delta == 0) {
    m_undo.reset();
    return;
  }
  if (delta > 0) m_undo->setCells(m_r0, m_c0, m_r1 - m_r0 + 1, m_colCount);
  m_undo->setDeltaRow(delta);
  m_undo->setSelectedAfter(getFirstRow(), getFirstColumn(), getLastRow(),
                           getLastColumn());
  Undo *undo = m_undo.release();
  TUndoManager::manager()->add(undo);
  m_ctx.scene->setDirtyFlag(true);
  undo->notify();
}
