#pragma once

#ifndef SHELLCELLSELECTION_H
#define SHELLCELLSELECTION_H

// The cells of the xsheet that are selected, a rectangle of them; the one of
// the Qt application (TCellSelection, toonz/sources/toonz/cellselection.h) is
// this and the commands on them, which are ShellTimeline's here.

#include "toonz/tselection.h"

#undef DVAPI
#undef DVVAR
#ifdef TNZSHELL_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

//! Rows r0..r1 of the columns c0..c1, r0 <= r1 and c0 <= c1.
struct ShellCells {
  int r0 = 0, c0 = 0, r1 = -1, c1 = -1;  // none

  bool isEmpty() const { return r0 > r1 || c0 > c1; }
  bool contains(int row, int column) const {
    return r0 <= row && row <= r1 && c0 <= column && column <= c1;
  }
  bool operator==(const ShellCells &c) const {
    return r0 == c.r0 && c0 == c.c0 && r1 == c.r1 && c1 == c.c1;
  }
};

class DVAPI ShellCellSelection final : public TSelection {
public:
  const ShellCells &cells() const { return m_cells; }
  //! From one corner to the other, whichever they are. Whoever follows the
  //! current selection is told, if it is this one.
  void select(int r0, int c0, int r1, int c1);

  bool isCurrent() const { return getCurrent() == this; }
  bool isEmpty() const override { return m_cells.isEmpty(); }
  void selectNone() override;

private:
  ShellCells m_cells;
  void set(const ShellCells &cells);
};

#endif
