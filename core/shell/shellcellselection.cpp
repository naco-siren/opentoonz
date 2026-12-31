#include "shell/shellcellselection.h"

#include "toonz/tselectionhandlecore.h"

#include <algorithm>

void ShellCellSelection::select(int r0, int c0, int r1, int c1) {
  if (r0 > r1) std::swap(r0, r1);
  if (c0 > c1) std::swap(c0, c1);
  ShellCells cells;
  cells.r0 = r0, cells.c0 = std::max(0, c0);  // not the camera's column
  cells.r1 = r1, cells.c1 = c1;
  set(cells);
}

void ShellCellSelection::selectNone() { set(ShellCells()); }

void ShellCellSelection::set(const ShellCells &cells) {
  if (m_cells == cells) return;
  m_cells = cells;
  if (isCurrent()) TSelectionHandleCore::getCurrent()->notifySelectionChanged();
}
