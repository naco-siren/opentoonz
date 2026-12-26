#pragma once

#ifndef KEYFRAMEMOVER_H
#define KEYFRAMEMOVER_H

#include "xsheetdragtool.h"
#include "keyframeselection.h"
#include "toonz/tkeyframecmd.h"

//=============================================================================
// KeyframeMoverTool
//-----------------------------------------------------------------------------

class KeyframeMoverTool final : public XsheetGUI::DragTool {
  TKeyframeSelection m_startSelection;
  int m_firstRow, m_firstCol;
  bool m_selecting;
  bool m_justMovement;
  TPointD m_startPos, m_curPos;
  TKeyframeCmd::Mover m_mover;
  bool m_firstKeyframeMovement;

  //! Helper method: returns the current keyframe selection
  TKeyframeSelection *getSelection();

  void ctrlSelect(int row, int col);
  void shiftSelect(int row, int col);

  void rectSelect(int row, int col);

public:
  KeyframeMoverTool(XsheetViewer *viewer, bool justMovement = false);

  bool canMove(const TPoint &pos);

  void onClick(const QMouseEvent *event) override;
  void onDrag(const QMouseEvent *event) override;
  void onRelease(const CellPosition &pos) override;
  void drawCellsArea(QPainter &p) override;
};

#endif
