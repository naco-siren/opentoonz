#pragma once

#ifndef XSHCELLMOVER_H
#define XSHCELLMOVER_H

#include "xsheetdragtool.h"
#include "toonz/tcelldrag.h"

#include <memory>

// Moves the selected cells with the pointer: TCellMoveDrag does it.
class LevelMoverTool : public XsheetGUI::DragTool {
protected:
  std::unique_ptr<TCellMoveDrag> m_drag;
  // from the cell that was clicked to the first one of the selection
  int m_grabRow, m_grabColumn;

  virtual bool canMove(int row, int col);

public:
  LevelMoverTool(XsheetViewer *viewer);
  ~LevelMoverTool();

  void onClick(const QMouseEvent *e) override;
  void onDrag(const QMouseEvent *e) override;
  void onRelease(const CellPosition &pos) override;
  void drawCellsArea(QPainter &p) override;
};

#endif
