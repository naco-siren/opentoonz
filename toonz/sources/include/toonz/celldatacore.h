#pragma once

#ifndef CELLDATACORE_INCLUDED
#define CELLDATACORE_INCLUDED

#include "toonz/txshcell.h"
#include "tcommon.h"
#include "tsmartpointer.h"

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

//=============================================================================
// forward declarations
class ToonzScene;
class TXsheet;
class TXshColumn;

//=============================================================================
// TCellDataCore
// A rectangle of cells, as the commands copy it, keep it for their undo and
// put it back; without Qt (step 21a of doc/nexttoonz_core_noqt.md). What the
// application puts on the clipboard is a TCellData (toonz/celldata.h), which
// is one of these.
//-----------------------------------------------------------------------------

class DVAPI TCellDataCore {
  std::vector<TXshCell> m_cells;
  int m_rowCount, m_colCount;
  //! The zerary fx columns whose cells are among m_cells: their levels
  //! point back at them without a reference (known issue 22), and pasting
  //! takes the fx from there, even once the columns are no longer anyone
  //! else's.
  std::vector<TSmartObjectP> m_zeraryColumns;

  void keepZeraryColumns();

public:
  TCellDataCore();
  TCellDataCore(const TCellDataCore *src);
  ~TCellDataCore();

  int getRowCount() const { return m_rowCount; }
  int getColCount() const { return m_colCount; }
  int getCellCount() const { return m_cells.size(); }

  const TXshCell getCell(int index) const { return m_cells[index]; }
  const TXshCell getCell(int row, int col) const;

  // data <- xsh
  void setCells(TXsheet *xsh, int r0, int c0, int r1, int c1);

  // data -> xsh;
  /*! If insert == true insert cells and shift old one.
If column type don't match (sound vs not sound) don't set column cells.
If doZeraryClone == true clone zerary cells fx.
If skipEmptyCells == false do not skip setting empty cells in data*/
  bool getCells(TXsheet *xsh, int r0, int c0, int &r1, int &c1,
                bool insert = true, bool doZeraryClone = true,
                bool skipEmptyCells = true) const;

  // Paste only cell numbers.
  // As a special behavior, enable to copy one column and paste into
  // multiple columns.
  // scene: where a column's name is looked up as a level's (the preference
  // "link column name with level")
  bool getNumbers(TXsheet *xsh, ToonzScene *scene, int r0, int c0, int &r1,
                  int &c1) const;

  //! Return true if the cells can be set in \b xsh xsheet.
  bool canChange(TXsheet *xsh, int c0) const;

  // This is used when pasting duplicate frames
  void replaceCells(std::vector<TXshCell> newCells) {
    m_cells = newCells;
    keepZeraryColumns();
  }

protected:
  bool canChange(TXshColumn *column, int index) const;
  void cloneZeraryFx(TXsheet *xsh, int index,
                     std::vector<TXshCell> &cells) const;
};

#endif
