#pragma once

#ifndef TCELLDRAG_H
#define TCELLDRAG_H

#include "toonz/txsheetcmdcontext.h"

// TnzCore includes
#include "tcommon.h"

#include <functional>
#include <memory>
#include <vector>

#undef DVAPI
#undef DVVAR
#ifdef TOONZLIB_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

// Dragging in the xsheet, without Qt (step 21e of
// doc/nexttoonz_core_noqt.md). The interface makes one of these when the
// button goes down, tells it where the pointer is (rows and columns, whatever
// the direction of the sheet) and ends it when the button comes up: the
// sheet's cells follow the pointer, and the end puts the whole in the
// history. What is selected, and what is drawn, is the interface's.

//=============================================================================
// TCellMoveDrag
// Moving a block of cells.
//-----------------------------------------------------------------------------

class DVAPI TCellMoveDrag {
  class Cells;
  class Undo;

public:
  enum Qualifier {
    eCopyCells      = 0x1,  //!< leaves a copy of the block where it was
    eInsertCells    = 0x2,  //!< the cells that are there move on
    eOverwriteCells = 0x4,  //!< takes the place of the cells that are there
    eMoveColumns    = 0x8   //!< the columns' properties go along where the
                            //!< columns that get the cells are empty
  };

  //! \p keepInColumns: not beyond the columns there are now, and one more
  //! (horizontal timelines).
  TCellMoveDrag(int r0, int c0, int r1, int c1, int qualifiers,
                bool keepInColumns, const TXsheetCmdContext &ctx);
  ~TCellMoveDrag();

  TCellMoveDrag(const TCellMoveDrag &) = delete;
  TCellMoveDrag &operator=(const TCellMoveDrag &) = delete;

  //! Moves the block's first cell there, or near if that is out of the sheet.
  //! Returns whether the sheet's listeners were told; the block may be where
  //! it was nevertheless.
  bool moveTo(int row, int col);

  //! Puts the move in the history, if there is something to undo.
  void end();

  //! One more condition for moving the cells there.
  void setCanMove(const std::function<bool(int row, int col)> &canMove) {
    m_canMove = canMove;
  }

  //! Where the block was to go last.
  int getAimedRow() const { return m_aimedRow; }
  int getAimedColumn() const { return m_aimedCol; }
  //! Where the block is.
  int getRow() const { return m_lastRow; }
  int getColumn() const { return m_lastCol; }
  int getRowCount() const { return m_rowCount; }
  int getColumnCount() const { return m_colCount; }
  int getQualifiers() const { return m_qualifiers; }
  bool canMoveToAim() const { return m_validPos; }

private:
  bool canMoveColumns(int col) const;
  void moveColumns(int col);

  TXsheetCmdContext m_ctx;
  std::unique_ptr<Undo> m_undo;
  std::function<bool(int row, int col)> m_canMove;
  int m_startRow, m_startCol;
  int m_lastRow, m_lastCol;
  int m_aimedRow, m_aimedCol;
  int m_rowCount, m_colCount;
  int m_qualifiers;
  int m_columnLimit;  // -1: none
  bool m_validPos;
  bool m_moved;
};

//=============================================================================
// TCellExtendDrag
// The smart tab: makes a block of cells longer, going on as its frames do, or
// shorter.
//-----------------------------------------------------------------------------

class DVAPI TCellExtendDrag {
  class Sequence;
  class Undo;

public:
  //! \p insert: the cells after the block move; otherwise it only grows over
  //! empty cells (but \p insert is taken as true if there are none at all).
  //! \p upwards: from the block's top, over empty cells only.
  TCellExtendDrag(int r0, int c0, int r1, int c1, bool insert, bool upwards,
                  const TXsheetCmdContext &ctx);
  ~TCellExtendDrag();

  TCellExtendDrag(const TCellExtendDrag &) = delete;
  TCellExtendDrag &operator=(const TCellExtendDrag &) = delete;

  //! To be called before dragTo(), with the same row: when the block is only
  //! the last cell of a hold and the tab is dragged over it, the block becomes
  //! the hold, to make that shorter. Returns whether it did.
  bool takeHold(int row);

  //! The tab is at this row now: the one after the block's last (before its
  //! first: upwards). Returns whether the block changed; the sheet's listeners
  //! are not told.
  bool dragTo(int row);

  //! Puts the change in the history, if there is any.
  void end();

  // the block as it is now
  int getFirstRow() const { return m_r0; }
  int getLastRow() const { return m_r1; }
  int getFirstColumn() const { return m_c0; }
  int getLastColumn() const { return m_c0 + m_colCount - 1; }

private:
  bool dragDown(int row);
  bool dragUp(int row);

  TXsheetCmdContext m_ctx;
  std::vector<Sequence> m_columns;
  std::unique_ptr<Undo> m_undo;
  int m_colCount, m_rowCount;
  int m_c0, m_r0, m_r1;
  bool m_insert, m_upwards;
  bool m_hasSound = false;
};

#endif
