#include "shell/shelltimeline.h"

#include "tools/tool.h"

#include "toonz/celldatacore.h"
#include "toonz/preferences.h"
#include "toonz/tcellcmd.h"
#include "toonz/tcelldrag.h"
#include "toonz/tclipboard.h"
#include "toonz/tcolumnfx.h"
#include "toonz/tdrawingcmd.h"
#include "toonz/tstageobject.h"
#include "toonz/tstageobjecttree.h"
#include "toonz/txshcolumn.h"
#include "toonz/txsheet.h"
#include "toonz/txshzeraryfxcolumn.h"

#include "tfx.h"
#include "ttranslatabletext.h"
#include "tundo.h"

#include <algorithm>
#include <set>

#define TEXT_OF(text) uiText("QObject", QT_TRANSLATE_NOOP("QObject", text))

namespace {

typedef ShellTimelineLayer::Kind Kind;

class CellsOnClipboard final : public TClipboardData {
public:
  TCellDataCore cells;
  TClipboardData *clone() const override { return new CellsOnClipboard(*this); }
};

Kind kindOf(TXshColumn *column) {
  if (!column || column->isEmpty()) return Kind::Empty;
  switch (column->getColumnType()) {
  case TXshColumn::eLevelType:
    return Kind::Drawings;
  case TXshColumn::eSoundType:
    return Kind::Sound;
  case TXshColumn::eSoundTextType:
    return Kind::Text;
  case TXshColumn::eZeraryFxType:
    return Kind::Fx;
  case TXshColumn::ePaletteType:
    return Kind::Palette;
  case TXshColumn::eMeshType:
    return Kind::Mesh;
  }
  return Kind::Fx;
}

// The cells of these are numbered on, and there is one thing in them
bool isInOnePiece(TXshColumn *column) {
  const Kind kind = kindOf(column);
  return kind == Kind::Sound || kind == Kind::Fx;
}

// Those of its cells that are not drawings are what counts for the whole
Kind kindByCells(TXshColumn *column, std::set<TXshLevel *> *levels) {
  const Kind kind       = kindOf(column);
  TXshCellColumn *cells = column ? column->getCellColumn() : nullptr;
  if (kind == Kind::Empty || !cells) return kind;
  bool hasSubsheet = false;
  int r0, r1;
  cells->getRange(r0, r1);
  TXshLevel *last = nullptr;
  for (int r = r0; r <= r1; ++r) {
    const TXshCell cell = cells->getCell(r);
    TXshLevel *level    = cell.isEmpty() ? nullptr : cell.m_level.getPointer();
    if (!level || level == last) continue;
    last = level;
    if (levels) levels->insert(level);
    if (!level->getSimpleLevel()) hasSubsheet = true;
  }
  return kind == Kind::Drawings && hasSubsheet ? Kind::Subsheet : kind;
}

}  // namespace

//-----------------------------------------------------------------------------

ShellTimeline::ShellTimeline(ShellApplication &app,
                             std::function<void(Change)> changed)
    : m_app(app), m_changed(std::move(changed)) {
  m_xsheetListener = m_app.getCurrentXsheet()->addListener(
      [this](TXsheetHandleCore::Event, int) { tell(Change::Cells); });
  m_sceneListener = m_app.getCurrentScene()->addListener(
      [this](const TSceneHandleCore::Notification &n) {
        if (n.event == TSceneHandleCore::Event::SceneSwitched ||
            n.event == TSceneHandleCore::Event::CastChanged)
          tell(Change::Cells);
      });
  m_levelListener = m_app.getCurrentLevel()->addListener(
      [this](TXshLevelHandleCore::Event e, TXshLevel *) {
        if (e == TXshLevelHandleCore::Event::XshLevelTitleChanged)
          tell(Change::Cells);
      });
  m_columnListener = m_app.getCurrentColumn()->addListener(
      [this](TColumnHandleCore::Event) { tell(Change::Current); });
  m_frameListener =
      m_app.getCurrentFrame()->addListener([this](TFrameHandleCore::Event e) {
        if (e == TFrameHandleCore::Event::FrameSwitched ||
            e == TFrameHandleCore::Event::FrameTypeChanged)
          tell(Change::Current);
      });
  m_selectionListener = m_app.getCurrentSelection()->addListener(
      [this](TSelectionHandleCore::Event e, TSelection *, TSelection *) {
        // what was dragged is not selected any more: a scene that closes,
        // before its history goes
        if (e == TSelectionHandleCore::Event::SelectionSwitched &&
            !m_app.getCellSelection()->isCurrent() && !m_isGoing)
          release();
        tell(Change::Selection);
      });
}

ShellTimeline::~ShellTimeline() {
  release();
  m_app.getCurrentSelection()->removeListener(m_selectionListener);
  m_app.getCurrentFrame()->removeListener(m_frameListener);
  m_app.getCurrentColumn()->removeListener(m_columnListener);
  m_app.getCurrentLevel()->removeListener(m_levelListener);
  m_app.getCurrentScene()->removeListener(m_sceneListener);
  m_app.getCurrentXsheet()->removeListener(m_xsheetListener);
}

void ShellTimeline::tell(Change change) {
  if (m_changed) m_changed(change);
}

void ShellTimeline::setHorizontal(bool isHorizontal) {
  release();
  m_isHorizontal = isHorizontal;
}

//-----------------------------------------------------------------------------

TXsheet *ShellTimeline::xsheet() const {
  return m_app.getCurrentXsheet()->getXsheet();
}

int ShellTimeline::rowCount() const {
  return xsheet() ? xsheet()->getFrameCount() : 0;
}

int ShellTimeline::columnCount() const {
  return xsheet() ? xsheet()->getColumnCount() : 0;
}

int ShellTimeline::currentRow() const {
  return m_app.getCurrentFrame()->getFrame();
}

int ShellTimeline::currentColumn() const {
  return m_app.getCurrentColumn()->getColumnIndex();
}

//-----------------------------------------------------------------------------

// ColumnArea::DrawHeader::drawColumnName()
ShellTimelineLayer ShellTimeline::layer(int index) const {
  ShellTimelineLayer layer;
  TXsheet *xsh = xsheet();
  if (!xsh || index < 0) return layer;
  const TStageObjectId id = TStageObjectId::ColumnId(index);
  // (to look at a column does not make its object)
  const TStageObject *object =
      xsh->getStageObjectTree()->getStageObject(id, false);
  layer.name = object ? ::to_wstring(object->getName())
                      : L"Col" + std::to_wstring(index + 1);

  TXshColumn *column = xsh->getColumn(index);
  if (!column) return layer;
  std::set<TXshLevel *> levels;
  layer.kind      = kindByCells(column, &levels);
  layer.isVisible = column->isCamstandVisible();
  layer.isLocked  = column->isLocked();
  if (levels.size() == 1 && !(object && object->hasSpecifiedName()) &&
      Preferences::instance()->getLevelNameDisplayType() ==
          Preferences::ShowLevelNameOnColumnHeader)
    layer.name = (*levels.begin())->getName();
  if (TXshZeraryFxColumn *fx = column->getZeraryFxColumn())
    if (layer.kind != Kind::Empty)
      layer.name = fx->getZeraryColumnFx()->getZeraryFx()->getName();
  return layer;
}

std::vector<ShellTimelineSpan> ShellTimeline::spans(int index, int from,
                                                    int to) const {
  std::vector<ShellTimelineSpan> spans;
  TXshColumn *column =
      xsheet() && index >= 0 ? xsheet()->getColumn(index) : nullptr;
  TXshCellColumn *cells = column ? column->getCellColumn() : nullptr;
  if (!cells || column->isEmpty()) return spans;
  int r0, r1;
  cells->getRange(r0, r1);
  from = std::max(from, r0);
  to   = std::min(to, r1);

  const bool inOnePiece = isInOnePiece(column);
  const auto isSame     = [&](const TXshCell &a, const TXshCell &b) {
    return inOnePiece ? a.m_level == b.m_level : a == b;
  };
  // (a thousand of them are asked for at once, and each is a copy)
  if (from > to) return spans;
  spans.reserve(to - from + 1);
  TXshCell before = from > r0 ? cells->getCell(from - 1) : TXshCell(),
           cell   = cells->getCell(from);
  for (int r = from; r <= to;) {
    ShellTimelineSpan span;
    span.from = r;
    TXshCell next;
    while (++r <= r1) {
      next           = cells->getCell(r);
      span.isGoingOn = isSame(next, cell);
      if (!span.isGoingOn || r > to) break;
      span.isGoingOn = false;
    }
    span.to             = r - 1;
    span.isBegun        = isSame(before, cell);
    span.isFirstOfLevel = before.m_level != cell.m_level;
    before              = cell;
    if (!cell.isEmpty()) {
      span.cell = std::move(cell);
      spans.push_back(std::move(span));
    }
    cell = std::move(next);
  }
  return spans;
}

std::vector<int> ShellTimeline::keyframes(int column, int from, int to) const {
  std::vector<int> rows;
  if (!xsheet() || column < 0) return rows;
  const TStageObject *object = xsheet()->getStageObjectTree()->getStageObject(
      TStageObjectId::ColumnId(column), false);
  int r0, r1;
  if (!object || !object->getKeyframeRange(r0, r1)) return rows;
  for (int r = std::max(from, r0); r <= std::min(to, r1); ++r)
    if (object->isKeyframe(r)) rows.push_back(r);
  return rows;
}

//-----------------------------------------------------------------------------

void ShellTimeline::setCurrentRow(int row) {
  m_app.getCurrentFrame()->setFrame(std::max(0, row));
}

// XsheetViewer::setCurrentColumn(), without the fxs' settings
void ShellTimeline::setCurrentColumn(int column) {
  column                    = std::max(0, column);
  TColumnHandleCore *handle = m_app.getCurrentColumn();
  if (column == handle->getColumnIndex() && handle->getColumn()) return;
  handle->setColumnIndex(column);
  TObjectHandleCore *object = m_app.getCurrentObject();
  if (object->isSpline()) object->setIsSpline(false);
  object->setObjectId(TStageObjectId::ColumnId(column));
}

//-----------------------------------------------------------------------------

// ColumnArea::mousePressEvent() and mouseReleaseEvent()

bool ShellTimeline::setVisible(int index, bool isVisible) {
  TXshColumn *column =
      xsheet() && index >= 0 ? xsheet()->getColumn(index) : nullptr;
  if (!column || column->isEmpty() || column->getPaletteColumn() ||
      column->getSoundTextColumn())
    return false;
  if (column->isCamstandVisible() == isVisible) return true;
  const bool isUnified =
      Preferences::instance()->isUnifyColumnVisibilityTogglesEnabled();
  column->setCamstandVisible(isVisible);
  if (isUnified) column->setPreviewVisible(isVisible);
  if (column->getSoundColumn())
    m_app.getCurrentXsheet()->notifyXsheetSoundChanged();
  m_app.getCurrentScene()->notifySceneChanged();
  // (that one is not told of what is only seen in the viewer: this is)
  tell(Change::Cells);
  return true;
}

bool ShellTimeline::setLocked(int index, bool isLocked) {
  TXshColumn *column =
      xsheet() && index >= 0 ? xsheet()->getColumn(index) : nullptr;
  if (!column || column->isEmpty()) return false;
  if (column->isLocked() == isLocked) return true;
  column->lock(isLocked);
  m_app.getCurrentScene()->notifySceneChanged();
  m_app.getCurrentXsheet()->notifyXsheetChanged();
  return true;
}

//-----------------------------------------------------------------------------

ShellCells ShellTimeline::selection() const {
  const ShellCellSelection *selection = m_app.getCellSelection();
  return selection->isCurrent() ? selection->cells() : ShellCells();
}

bool ShellTimeline::isForeign(int c0, int c1) const {
  for (int c = std::max(0, c0); c <= std::min(c1, columnCount() - 1); ++c) {
    const Kind kind = kindByCells(xsheet()->getColumn(c), nullptr);
    if (kind != Kind::Empty && kind != Kind::Drawings) return true;
  }
  return false;
}

//-----------------------------------------------------------------------------
// The pointer

bool ShellTimeline::press(Grip grip, int row, int column, const Keys &keys) {
  release();
  if (!xsheet() || row < 0 || column < 0 ||
      m_app.getCurrentTool()->isToolBusy())
    return false;
  switch (grip) {
  case Grip::Cell:
    pressCell(row, column, keys);
    break;
  case Grip::Block:
    if (!pressBlock(row, column, keys)) return false;
    break;
  case Grip::End:
  case Grip::Start:
    if (!pressEnd(grip == Grip::Start, keys)) return false;
    break;
  }
  m_app.setCellsDragged(m_press != Press::Select);
  return true;
}

// XsheetSelectionDragTool::onClick()
void ShellTimeline::pressCell(int row, int column, const Keys &keys) {
  ShellCellSelection *selection = m_app.getCellSelection();
  selection->makeCurrent();
  m_press       = Press::Select;
  m_pressRow    = row;
  m_pressColumn = column;

  ShellCells cells = selection->cells();
  if (keys.shift && !cells.isEmpty()) {
    // the nearer edge comes here, the other one stays
    if (std::abs(row - cells.r0) < std::abs(row - cells.r1))
      m_pressRow = cells.r1, cells.r0 = row;
    else
      m_pressRow = cells.r0, cells.r1 = row;
    if (std::abs(column - cells.c0) < std::abs(column - cells.c1))
      m_pressColumn = cells.c1, cells.c0 = column;
    else
      m_pressColumn = cells.c0, cells.c1 = column;
    selection->select(cells.r0, cells.c0, cells.r1, cells.c1);
    return;
  }
  cells.r0 = cells.r1 = row;
  cells.c0 = cells.c1 = column;
  goAndSelect(Preferences::instance()->isMoveCurrentEnabled() ? row : -1,
              column, cells);
}

// The selection tool makes its own selection the current one when it gets a
// drawing: that is not somebody who selects something else. -1: stays there
void ShellTimeline::goAndSelect(int row, int column, ShellCells cells) {
  m_isGoing = true;
  if (column >= 0) setCurrentColumn(column);
  if (row >= 0) setCurrentRow(row);
  m_isGoing                     = false;
  ShellCellSelection *selection = m_app.getCellSelection();
  selection->makeCurrent();
  selection->select(cells.r0, cells.c0, cells.r1, cells.c1);
}

// CellArea::mousePressEvent() and LevelMoverTool::onClick()
bool ShellTimeline::pressBlock(int row, int column, const Keys &keys) {
  TXsheet *xsh = xsheet();
  // an empty cell has no handle
  if (xsh->getCell(row, column).isEmpty()) {
    pressCell(row, column, keys);
    return true;
  }
  const int behaviour = Preferences::instance()->getDragCellsBehaviour();
  ShellCellSelection *selection = m_app.getCellSelection();
  if (!selection->isCurrent() || !selection->cells().contains(row, column)) {
    int r0 = row, r1 = row;
    xsh->getColumn(column)->getLevelRange(row, r0, r1);
    selection->makeCurrent();
    selection->select(r0, column, r1, column);
  }
  const ShellCells cells = selection->cells();
  if (behaviour == 2 || isForeign(cells.c0, cells.c1)) return false;

  int qualifiers = 0;
  if (behaviour == 1) qualifiers |= TCellMoveDrag::eMoveColumns;
  if (keys.command && keys.option && !keys.shift)
    qualifiers |= TCellMoveDrag::eCopyCells;
  if (keys.shift) qualifiers |= TCellMoveDrag::eInsertCells;
  if (keys.option) qualifiers |= TCellMoveDrag::eOverwriteCells;
  m_pressRow    = cells.r0 - row;
  m_pressColumn = cells.c0 - column;
  m_move.reset(new TCellMoveDrag(cells.r0, cells.c0, cells.r1, cells.c1,
                                 qualifiers, m_isHorizontal,
                                 m_app.getXsheetCmdContext()));
  const int columns = cells.c1 - cells.c0;
  m_move->setCanMove(
      [this, columns](int, int c) { return !isForeign(c, c + columns); });
  if (m_isHorizontal) {
    TUndoManager::manager()->beginBlock();
    m_isBlockOpen = true;
  }
  m_press = Press::Move;
  return true;
}

// LevelExtenderTool::onClick()
bool ShellTimeline::pressEnd(bool isStart, const Keys &keys) {
  const ShellCells cells = selection();
  if (cells.isEmpty() || isForeign(cells.c0, cells.c1)) return false;
  m_extend.reset(new TCellExtendDrag(cells.r0, cells.c0, cells.r1, cells.c1,
                                     !isStart && !keys.command, isStart,
                                     m_app.getXsheetCmdContext()));
  m_press = Press::Extend;
  return true;
}

void ShellTimeline::drag(int row, int column) {
  ShellCellSelection *selection = m_app.getCellSelection();
  switch (m_press) {
  case Press::None:
    break;
  case Press::Select:
    if (column < 0 || (m_isHorizontal && column > columnCount())) return;
    selection->select(m_pressRow, m_pressColumn, std::max(0, row), column);
    break;
  case Press::Move:
    if (m_move->moveTo(row + m_pressRow, column + m_pressColumn)) {
      const int r = m_move->getAimedRow(), c = m_move->getAimedColumn();
      selection->select(r, c, r + m_move->getRowCount() - 1,
                        c + m_move->getColumnCount() - 1);
    }
    break;
  case Press::Extend:
    if (m_extend->takeHold(row))
      goAndSelect(m_extend->getFirstRow(), -1, selection->cells());
    if (m_extend->dragTo(row)) {
      selection->select(m_extend->getFirstRow(), m_extend->getFirstColumn(),
                        m_extend->getLastRow(), m_extend->getLastColumn());
      // (whose listeners are not told until the end)
      tell(Change::Cells);
    }
    break;
  }
}

void ShellTimeline::release() {
  if (m_press == Press::None) return;
  // (what is told on the way finds nothing dragged any more)
  m_press = Press::None;
  const std::unique_ptr<TCellMoveDrag> move(std::move(m_move));
  const std::unique_ptr<TCellExtendDrag> extend(std::move(m_extend));
  if (move) {
    // where it finds no room they stay: not what is there is selected then
    ShellCellSelection *selection = m_app.getCellSelection();
    const int r = move->getRow(), c = move->getColumn();
    if (selection->isCurrent() &&
        (r != move->getAimedRow() || c != move->getAimedColumn()))
      selection->select(r, c, r + move->getRowCount() - 1,
                        c + move->getColumnCount() - 1);
    move->end();
  }
  if (extend) extend->end();
  if (m_isBlockOpen) TUndoManager::manager()->endBlock();
  m_isBlockOpen = false;
  m_app.setCellsDragged(false);
}

bool ShellTimeline::aim(ShellCells &cells, bool &isThere) const {
  if (!m_move) return false;
  cells.r0 = m_move->getAimedRow();
  cells.c0 = m_move->getAimedColumn();
  cells.r1 = cells.r0 + m_move->getRowCount() - 1;
  cells.c1 = cells.c0 + m_move->getColumnCount() - 1;
  isThere  = m_move->canMoveToAim() && m_move->getRow() == cells.r0 &&
             m_move->getColumn() == cells.c0;
  return true;
}

//-----------------------------------------------------------------------------
// The commands

TCmdResult ShellTimeline::begin(const ShellCells &cells) {
  release();
  if (cells.isEmpty() || !xsheet() || m_app.getCurrentTool()->isToolBusy())
    return TCmdResult::nothing();
  if (isForeign(cells.c0, cells.c1))
    return TCmdResult::failed(
        TEXT_OF("Only columns of drawings can be changed here."));
  return TCmdResult::ok();
}

TCmdResult ShellTimeline::copy() {
  const ShellCells c      = selection();
  const TCmdResult result = begin(c);
  if (!result) return result;
  std::unique_ptr<CellsOnClipboard> data(new CellsOnClipboard);
  data->cells.setCells(xsheet(), c.r0, c.c0, c.r1, c.c1);
  TClipboard::instance()->setData(std::move(data));
  return result;
}

// TCellSelection::cutCells()
TCmdResult ShellTimeline::cut() {
  const ShellCells c      = selection();
  const TCmdResult result = begin(c);
  if (!result) return result;
  std::unique_ptr<CellsOnClipboard> data(new CellsOnClipboard);
  data->cells.setCells(xsheet(), c.r0, c.c0, c.r1, c.c1);
  if (!TCellCmd::cutCells(c.r0, c.c0, c.r1, c.c1, m_app.getXsheetCmdContext()))
    return TCmdResult::nothing();
  TClipboard::instance()->setData(std::move(data));
  if (Preferences::instance()->isUseArrowKeyToShiftCellSelectionEnabled())
    m_app.getCellSelection()->select(c.r0, c.c0, c.r1, c.c1);
  else
    m_app.getCellSelection()->selectNone();
  return result;
}

// TCellSelection::doPaste()
TCmdResult ShellTimeline::paste() {
  ShellCells c      = selection();
  TCmdResult result = begin(c);
  if (!result) return result;
  const auto *data =
      dynamic_cast<const CellsOnClipboard *>(TClipboard::instance()->data());
  if (!data)
    return TCmdResult::failed(TEXT_OF(
        "It is not possible to paste data: there is nothing to paste."));
  // (kept: the commands tell others, who may put something else there)
  const TCellDataCore cells(data->cells);
  const int columns = cells.getColCount();
  if (m_isHorizontal) c.c0 -= columns - 1, c.c1 -= columns - 1;

  const bool isWide = columns == 1 && c.c0 < c.c1;
  const int last    = isWide ? c.c1 : c.c0 + columns - 1;
  if (isForeign(c.c0, last)) return begin({c.r0, c.c0, c.r1, last});

  const TXsheetCmdContext &ctx = m_app.getXsheetCmdContext();
  if (Preferences::instance()->getPasteCellsBehavior() != 0) {
    bool areAllThere = true;
    for (int i = c.c0; i <= last; ++i) {
      TXshColumn *column = xsheet()->getColumn(i);
      areAllThere        = areAllThere && column && !column->isEmpty();
    }
    if (areAllThere)
      return TCellCmd::pasteNumbers(cells, c.r0, c.c0, c.r1, c.c1, ctx);
  }

  result = TCellCmd::canPasteCells(cells, c.r0, c.c0, ctx);
  if (!result) return result;
  TUndoManager::manager()->beginBlock();
  TCellCmd::pasteCells(cells, c.r0, c.c0, c.r1, c.c1, ctx);
  if (m_app.getCellSelection()->isCurrent())
    m_app.getCellSelection()->select(c.r0, c.c0, c.r1, c.c1);
  m_app.getCurrentXsheet()->notifyXsheetChanged();
  TUndoManager::manager()->endBlock();
  return result;
}

// TCellSelection::deleteCells()
TCmdResult ShellTimeline::remove() {
  const ShellCells c      = selection();
  const TCmdResult result = begin(c);
  if (!result) return result;
  const bool isToShift =
      Preferences::instance()->getDeleteCommandBehaviour() == 1;
  if (!TCellCmd::deleteCells(c.r0, c.c0, c.r1, c.c1, isToShift,
                             m_app.getXsheetCmdContext()))
    return TCmdResult::nothing();
  if (!Preferences::instance()->isUseArrowKeyToShiftCellSelectionEnabled())
    m_app.getCellSelection()->selectNone();
  return result;
}

TCmdResult ShellTimeline::insertEmpty() {
  const ShellCells c      = selection();
  const TCmdResult result = begin(c);
  if (result)
    TCellCmd::insertCells(c.r0, c.c0, c.r1, c.c1, m_app.getXsheetCmdContext());
  return result;
}

//-----------------------------------------------------------------------------

// TCellSelection::duplicateFrames(), createBlankDrawings(); of several cells
// nobody is told which could not
template <class Command>
TCmdResult ShellTimeline::onEachCell(const Command &command,
                                     bool returnsAlways) {
  const ShellCells c = selection();
  TCmdResult result  = begin(c);
  if (!result) return result;
  const int row         = m_app.getCurrentFrame()->getFrameIndex(),
            column      = currentColumn();
  const bool areSeveral = c.r1 - c.r0 > 1 || c.c1 - c.c0 > 1;

  TUndoManager::manager()->beginBlock();
  for (int i = c.c0; i <= c.c1; ++i)
    for (int r = c.r0; r <= c.r1; ++r) {
      // (each time: the last cell may have made another tool the current one)
      TTool *tool = m_app.getCurrentTool()->getTool();
      const TCmdResult one =
          command(r, i, tool ? tool->getNewLevelTypes() : std::vector<int>(),
                  m_app.getXsheetCmdContext());
      if (!areSeveral && !one.error.empty()) result = one;
    }
  TUndoManager::manager()->endBlock();

  if (returnsAlways || areSeveral) {
    m_app.getCurrentColumn()->setColumnIndex(column);
    m_app.getCurrentFrame()->setCurrentFrame(row + 1);
  }
  // (a tool that got a drawing may have made its own selection the current one)
  ShellCellSelection *selection = m_app.getCellSelection();
  if (!c.isEmpty() && !selection->isCurrent()) {
    selection->makeCurrent();
    selection->select(c.r0, c.c0, c.r1, c.c1);
  }
  return result;
}

TCmdResult ShellTimeline::duplicate() {
  return onEachCell(TDrawingCmd::duplicateDrawing, false);
}

TCmdResult ShellTimeline::addBlank() {
  return onEachCell(
      [](int row, int column, const std::vector<int> &types,
         const TXsheetCmdContext &ctx) {
        return TDrawingCmd::createBlankDrawing(row, column, false, types, ctx);
      },
      true);
}

//-----------------------------------------------------------------------------

// TCellSelection::reframeCells()
TCmdResult ShellTimeline::hold(int frames) {
  const ShellCells c      = selection();
  const TCmdResult result = begin(c);
  if (!result) return result;
  if (frames < 1 || TCellCmd::areColumnsLocked(xsheet(), c.c0, c.c1))
    return TCmdResult::nothing();
  std::vector<int> columns;
  for (int i = c.c0; i <= c.c1; ++i) columns.push_back(i);
  TCellCmd::reframeCells(c.r0, c.r1, columns, frames,
                         m_app.getXsheetCmdContext());
  return result;
}

// TCellSelection::increaseStepCells(), decreaseStepCells()

TCmdResult ShellTimeline::holdLonger() {
  ShellCells c            = selection();
  const TCmdResult result = begin(c);
  if (!result) return result;
  TCellCmd::increaseStepCells(c.r0, c.c0, c.r1, c.c1,
                              m_app.getXsheetCmdContext());
  m_app.getCellSelection()->select(c.r0, c.c0, c.r1, c.c1);
  return result;
}

TCmdResult ShellTimeline::holdShorter() {
  ShellCells c            = selection();
  const TCmdResult result = begin(c);
  if (!result) return result;
  TCellCmd::decreaseStepCells(c.r0, c.c0, c.r1, c.c1,
                              m_app.getXsheetCmdContext());
  m_app.getCellSelection()->select(c.r0, c.c0, c.r1, c.c1);
  return result;
}

//-----------------------------------------------------------------------------

void ShellTimeline::forgetCopiedCells() {
  TClipboard *clipboard = TClipboard::instance();
  if (dynamic_cast<const CellsOnClipboard *>(clipboard->data()))
    clipboard->setData(nullptr);
}
