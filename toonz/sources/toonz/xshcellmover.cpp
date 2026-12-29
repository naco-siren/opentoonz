#include "xshcellmover.h"

// Tnz6 includes
#include "tapp.h"
#include "xsheetviewer.h"
#include "cellselection.h"

// TnzTools includes
#include "tools/cursors.h"
#include "tools/cursormanager.h"

// TnzLib includes
#include "toonz/preferences.h"
#include "toonz/txsheet.h"
#include "toonz/txsheethandle.h"
#include "toonz/txshcell.h"
#include "orientation.h"

// TnzCore includes
#include "tundo.h"

// Qt includes
#include <QMouseEvent>
#include <QPainter>

//=============================================================================

LevelMoverTool::LevelMoverTool(XsheetViewer *viewer)
    : XsheetGUI::DragTool(viewer), m_grabRow(0), m_grabColumn(0) {}

LevelMoverTool::~LevelMoverTool() {}

bool LevelMoverTool::canMove(int row, int col) { return true; }

//-----------------------------------------------------------------------------

void LevelMoverTool::onClick(const QMouseEvent *e) {
  const Orientation *o      = getViewer()->orientation();
  CellPosition cellPosition = getViewer()->xyToPosition(e->pos());
  int row                   = cellPosition.frame();
  int col                   = cellPosition.layer();
  TXsheet *xsh              = getViewer()->getXsheet();
  int r0, c0, r1, c1;
  getViewer()->getCellSelection()->getSelectedCells(r0, c0, r1, c1);

  int qualifiers = 0;
  if (Preferences::instance()->getDragCellsBehaviour() == 1)
    qualifiers |= TCellMoveDrag::eMoveColumns;
  if ((e->modifiers() == (Qt::ControlModifier | Qt::AltModifier)))
    qualifiers |= TCellMoveDrag::eCopyCells;
  if (e->modifiers() & Qt::ShiftModifier ||
      // Or Dragging the Frame Cell
      (Preferences::instance()->isAlwaysDragFrameCell() &&
       (r0 == r1 && c0 == c1) &&
       xsh->getCell(row, col) != xsh->getCell(row - 1, col) &&
       !(xsh->getCell(row + 1, col).isEmpty() &&
         xsh->getCell(row - 1, col).isEmpty())))
    qualifiers |= TCellMoveDrag::eInsertCells;
  if (e->modifiers() & Qt::AltModifier)
    qualifiers |= TCellMoveDrag::eOverwriteCells;

  setToolCursor(getViewer(), (qualifiers & TCellMoveDrag::eCopyCells)
                                 ? ToolCursor::SplineEditorCursorAdd
                                 : ToolCursor::CURSOR_ARROW);

  m_grabRow    = r0 - row;
  m_grabColumn = c0 - col;
  m_drag.reset(new TCellMoveDrag(r0, c0, r1, c1, qualifiers,
                                 !o->isVerticalTimeline(),
                                 TApp::instance()->getXsheetCmdContext()));
  m_drag->setCanMove([this](int r, int c) { return canMove(r, c); });

  if (!o->isVerticalTimeline()) TUndoManager::manager()->beginBlock();
}

//-----------------------------------------------------------------------------

void LevelMoverTool::onDrag(const QMouseEvent *e) {
  CellPosition pos = getViewer()->xyToPosition(e->pos());
  if (m_drag->moveTo(pos.frame() + m_grabRow, pos.layer() + m_grabColumn)) {
    const int row = m_drag->getAimedRow(), col = m_drag->getAimedColumn();
    getViewer()->getCellSelection()->selectCells(
        row, col, row + m_drag->getRowCount() - 1,
        col + m_drag->getColumnCount() - 1);
  }
  refreshCellsArea();
  refreshColumnsArea();
}

//-----------------------------------------------------------------------------

void LevelMoverTool::onRelease(const CellPosition &pos) {
  setToolCursor(getViewer(), ToolCursor::CURSOR_ARROW);
  // where it finds no room they stay: not what is there is selected then
  const int row = m_drag->getRow(), col = m_drag->getColumn();
  if (row != m_drag->getAimedRow() || col != m_drag->getAimedColumn())
    getViewer()->getCellSelection()->selectCells(
        row, col, row + m_drag->getRowCount() - 1,
        col + m_drag->getColumnCount() - 1);
  refreshCellsArea();
  m_drag->end();
  m_drag.reset();

  if (!getViewer()->orientation()->isVerticalTimeline())
    TUndoManager::manager()->endBlock();
}

//-----------------------------------------------------------------------------

void LevelMoverTool::drawCellsArea(QPainter &p) {
  if (!m_drag) return;
  // the rectangle where the cells are to go, red if they cannot
  const int r0 = m_drag->getAimedRow(), c0 = m_drag->getAimedColumn();
  const int r1 = r0 + m_drag->getRowCount() - 1;
  const int c1 = c0 + m_drag->getColumnCount() - 1;

  QRect screen;
  if (getViewer()->orientation()->isVerticalTimeline())
    screen = getViewer()->rangeToXYRect(
        CellRange(CellPosition(r0, c0), CellPosition(r1 + 1, c1 + 1)));
  else
    screen = getViewer()->rangeToXYRect(
        CellRange(CellPosition(r0, c1), CellPosition(r1 + 1, c0 - 1)));
  const bool there = m_drag->canMoveToAim() && m_drag->getRow() == r0 &&
                     m_drag->getColumn() == c0;
  p.setPen(there ? QColor(190, 220, 255) : QColor(255, 0, 0));
  for (int i = 0; i < 3; i++)  // thick border inside cell
    p.drawRect(QRect(screen.topLeft() + QPoint(i, i),
                     screen.size() - QSize(2 * i, 2 * i)));
}
