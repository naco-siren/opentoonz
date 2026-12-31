#include "shell/shelllayers.h"

#include "tools/tool.h"

#include "toonz/fxcommand.h"
#include "toonz/tcolumncmd.h"
#include "toonz/tcolumnfx.h"
#include "toonz/tlevelcmd.h"
#include "toonz/tstageobject.h"
#include "toonz/tstageobjectcmd.h"
#include "toonz/txshcolumn.h"
#include "toonz/txsheet.h"
#include "toonz/txshzeraryfxcolumn.h"

#include "tconvert.h"
#include "tundo.h"

#include <algorithm>
#include <iterator>
#include <numeric>
#include <vector>

namespace {

// Where another column is after TColumnCmd::moveColumns()
std::set<int> numbersThatMove(const std::set<int> &columns, int delta) {
  std::vector<int> order(
      std::max(*columns.rbegin(), *columns.rbegin() + delta) + 1);
  std::iota(order.begin(), order.end(), 0);
  const auto move = [&](int from) {
    const int column = order[from];
    order.erase(order.begin() + from);
    order.insert(order.begin() + from + delta, column);
  };
  if (delta > 0)
    std::for_each(columns.rbegin(), columns.rend(), move);
  else
    std::for_each(columns.begin(), columns.end(), move);
  std::set<int> moved;
  for (int c = 0; c < int(order.size()); ++c)
    if (order[c] != c) moved.insert(c);
  return moved;
}

}  // namespace

TXsheet *ShellLayers::xsheet() const {
  return m_app.getCurrentXsheet()->getXsheet();
}

std::set<int> ShellLayers::selection() const {
  const ShellColumnSelection *selection = m_app.getColumnSelection();
  return selection->isCurrent() ? selection->columns() : std::set<int>();
}

//-----------------------------------------------------------------------------
// The pointer

// ColumnArea::mousePressEvent() and ColumnMoveDragTool::onClick()
bool ShellLayers::press(int column, const Keys &keys) {
  release();
  if (!xsheet() || column < 0 || m_app.getCurrentTool()->isToolBusy())
    return false;
  std::set<int> columns = selection();
  if (columns.count(column))
    m_clicked = column, m_keys = keys;
  else {
    if (keys.shift && !columns.empty()) {
      // as far as the nearest one, on both sides
      const auto above   = columns.upper_bound(column);
      const bool isAbove = above != columns.end(),
                 isBelow = above != columns.begin();
      const int to       = isAbove ? *above : column,
                from     = isBelow ? *std::prev(above) : column;
      for (int c = from; c <= to; ++c) columns.insert(c);
    } else if (!keys.command)
      columns.clear();
    columns.insert(column);
  }
  // (a tool that gets another drawing may make its own selection the current
  // one: so that is first)
  m_app.setCurrentColumn(column);
  m_app.getColumnSelection()->makeCurrent();
  m_app.getColumnSelection()->select(columns);

  if (xsheet()->isColumnEmpty(column)) return true;
  m_first = m_at = *columns.begin();
  m_grabbed      = column - m_first;
  m_app.setCellsDragged(true);
  return true;
}

// ColumnMoveDragTool::onDrag(), but not one place beyond the last one, which
// would leave an empty column
void ShellLayers::drag(int column) {
  if (column != m_clicked) m_clicked = -1;
  if (!isDragging()) return;
  const std::set<int> columns = selection();
  if (columns.empty() || *columns.begin() != m_at) return release();
  const int last = xsheet()->getColumnCount() - 1;
  int delta      = std::max(0, std::min(column, last)) - m_grabbed - m_at;
  delta          = std::max(std::min(delta, last - *columns.rbegin()), -m_at);
  if (delta == 0) return;
  TColumnCmd::moveColumnsWithoutUndo(columns, delta,
                                     m_app.getXsheetCmdContext());
  std::set<int> moved;
  for (int c : columns) moved.insert(c + delta);
  m_at += delta;
  m_app.getColumnSelection()->select(moved);
  // the picture follows
  m_app.getCurrentXsheet()->notifyXsheetChanged();
}

// ColumnMoveDragTool::onRelease(); a click on one of several is as in the
// lists of the system
void ShellLayers::release() {
  std::set<int> clicked = selection();
  if (m_clicked >= 0 && clicked.count(m_clicked)) {
    if (!m_keys.shift && !m_keys.command)
      clicked = {m_clicked};
    else if (m_keys.command && clicked.size() > 1)
      clicked.erase(m_clicked);
    if (clicked != selection()) m_app.getColumnSelection()->select(clicked);
  }
  m_clicked = -1;
  if (!isDragging()) return;
  const int delta = m_at - m_first;
  m_first         = -1;
  m_app.setCellsDragged(false);
  const std::set<int> columns = selection();
  if (delta == 0 || columns.empty()) return;
  const TXsheetCmdContext &ctx = m_app.getXsheetCmdContext();
  std::set<int> before;
  for (int c : columns) before.insert(c - delta);
  if (m_app.canRenumberColumns(numbersThatMove(before, delta)))
    TColumnCmd::addMoveColumnsUndo(columns, delta, ctx);
  else {
    TColumnCmd::moveColumnsWithoutUndo(columns, -delta, ctx);
    m_app.getColumnSelection()->select(before);
    m_app.getCurrentXsheet()->notifyXsheetChanged();
  }
}

//-----------------------------------------------------------------------------
// The commands

TCmdResult ShellLayers::add(int levelType) {
  release();
  if (!xsheet() || m_app.getCurrentTool()->isToolBusy())
    return TCmdResult::nothing();
  const TXsheetCmdContext &ctx = m_app.getXsheetCmdContext();
  const TLevelCmd::TNewLevel level =
      TLevelCmd::getDefaultNewLevel(levelType, ctx);
  if (TLevelCmd::needsNewColumn(level, ctx)) {
    std::set<int> above;
    for (int c = ctx.column->getColumnIndex() + 1;
         c < xsheet()->getColumnCount(); ++c)
      above.insert(c);
    if (!m_app.canRenumberColumns(above)) return TCmdResult::nothing();
  }
  const TCmdResult result = TLevelCmd::createLevel(level, ctx);
  // (of the image of the current cell nobody has told the tool)
  if (result && ctx.currentImageChanged) ctx.currentImageChanged();
  return result;
}

// TColumnSelection::deleteColumns()
TCmdResult ShellLayers::remove() {
  release();
  if (!xsheet() || m_app.getCurrentTool()->isToolBusy())
    return TCmdResult::nothing();
  std::set<int> columns;
  for (int c : selection())
    if (c < xsheet()->getColumnCount()) columns.insert(c);
  if (columns.empty()) return TCmdResult::nothing();
  std::set<int> above;
  for (int c = *columns.begin() + 1; c < xsheet()->getColumnCount(); ++c)
    if (!columns.count(c)) above.insert(c);
  if (!m_app.canRenumberColumns(above, columns)) return TCmdResult::nothing();
  m_app.getColumnSelection()->selectNone();
  TColumnCmd::deleteColumns(columns, m_app.getXsheetCmdContext());
  return TCmdResult::ok();
}

// ColumnArea::mouseDoubleClickEvent()
bool ShellLayers::canRename(int column) const {
  return xsheet() && column >= 0 && column < xsheet()->getColumnCount() &&
         !xsheet()->isColumnEmpty(column);
}

// RenameColumnField::renameColumn()
TCmdResult ShellLayers::rename(int index, const std::wstring &name) {
  release();
  if (!canRename(index)) return TCmdResult::nothing();
  TXsheetHandleCore *handle = m_app.getCurrentXsheet();
  if (TXshZeraryFxColumn *column =
          xsheet()->getColumn(index)->getZeraryFxColumn()) {
    if (name.empty()) return TCmdResult::nothing();
    TFxCommand::renameFx(column->getZeraryColumnFx(), name, handle);
  } else {
    const TStageObjectId id = TStageObjectId::ColumnId(index);
    if (name.empty() && !xsheet()->getStageObject(id)->hasSpecifiedName())
      return TCmdResult::nothing();
    TStageObjectCmd::rename(id, ::to_string(name), handle);
  }
  m_app.getCurrentScene()->setDirtyFlag(true);
  handle->notifyXsheetChanged();
  return TCmdResult::ok();
}
