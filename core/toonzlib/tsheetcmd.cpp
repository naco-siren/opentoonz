#include "toonz/tsheetcmd.h"

// TnzLib includes
#include "toonz/navigationtags.h"
#include "toonz/sceneproperties.h"
#include "toonz/stageobjectutil.h"
#include "toonz/tcamera.h"
#include "toonz/tcolumncmd.h"
#include "toonz/tcolumnhandlecore.h"
#include "toonz/tkeyframecmd.h"
#include "toonz/tobjecthandlecore.h"
#include "toonz/toonzscene.h"
#include "toonz/tscenehandlecore.h"
#include "toonz/tstageobjecttree.h"
#include "toonz/txshcell.h"
#include "toonz/txshchildlevel.h"
#include "toonz/txshcolumn.h"
#include "toonz/txsheet.h"
#include "toonz/txsheethandlecore.h"
#include "toonz/txshsimplelevel.h"
#include "toonz/txshsoundcolumn.h"
#include "toonz/txshsoundtextcolumn.h"
#include "toonz/txshsoundtextlevel.h"

// TnzBase includes
#include "toutputproperties.h"

// TnzCore includes
#include "tconvert.h"
#include "ttranslatabletext.h"
#include "tundo.h"

#include "historytypes.h"

#include <algorithm>
#include <cassert>
#include <memory>
#include <vector>

using TKeyframeCmd::getObjectId;

//-----------------------------------------------------------------------------
namespace {

class SheetUndo : public TUndo {
protected:
  TXsheetCmdContext m_ctx;

public:
  explicit SheetUndo(const TXsheetCmdContext &ctx) : m_ctx(ctx) {}

  int getSize() const override { return sizeof(*this); }
  int getHistoryType() override { return HistoryType::Xsheet; }

protected:
  TXsheet *xsheet() const { return m_ctx.xsheet->getXsheet(); }
  ToonzScene *scene() const { return m_ctx.scene->getScene(); }

  void notify() const {
    m_ctx.scene->setDirtyFlag(true);
    m_ctx.xsheet->notifyXsheetChanged();
  }
};

// Does what redo() does and puts it in the history.
void addAndDo(TUndo *undo) {
  TUndoManager::manager()->add(undo);
  undo->redo();
}

std::wstring number(int i) { return std::to_wstring(i); }

//=============================================================================
// FrameUndo
//-----------------------------------------------------------------------------

class FrameUndo : public SheetUndo {
protected:
  int m_row;

public:
  FrameUndo(int row, const TXsheetCmdContext &ctx)
      : SheetUndo(ctx), m_row(row) {}

protected:
  bool areKeyframesMoved(int col) const {
    TXshColumn *column = xsheet()->getColumn(col);
    return column && !column->isLocked();
  }

  void insert() const {
    TXsheet *xsh  = xsheet();
    int colsCount = xsh->getColumnCount();
    for (int c = -1; c < colsCount; ++c) {
      if (c >= 0) {
        xsh->insertCells(m_row, c);
        xsh->setCell(m_row, c, xsh->getCell(m_row + 1, c));
      }
      if (!areKeyframesMoved(c)) continue;
      if (TStageObject *obj = xsh->getStageObject(getObjectId(xsh, c)))
        ::insertFrame(obj, m_row);
    }
    xsh->getNavigationTags()->shiftTags(m_row, 1);
  }

  void remove() const {
    TXsheet *xsh = xsheet();
    for (int c = -1; c < xsh->getColumnCount(); ++c) {
      if (c >= 0) xsh->removeCells(m_row, c);
      if (!areKeyframesMoved(c)) continue;
      if (TStageObject *obj = xsh->getStageObject(getObjectId(xsh, c)))
        ::removeFrame(obj, m_row);
    }
    NavigationTags *tags = xsh->getNavigationTags();
    tags->removeTag(m_row);
    tags->shiftTags(m_row, -1);
  }
};

//-----------------------------------------------------------------------------

class InsertFrameUndo final : public FrameUndo {
public:
  using FrameUndo::FrameUndo;

  void undo() const override {
    remove();
    notify();
  }
  void redo() const override {
    insert();
    notify();
  }

  std::wstring getHistoryString() override {
    return withArgs(
        uiText("QObject",
               QT_TRANSLATE_NOOP("QObject", "Insert Frame  at Frame %1")),
        {number(m_row + 1)});
  }
};

//-----------------------------------------------------------------------------

class RemoveFrameUndo final : public FrameUndo {
  std::vector<TXshCell> m_cells;                    // by column
  std::vector<TStageObject::Keyframe> m_keyframes;  // by column + 1
  NavigationTags::Tag m_tag;

public:
  RemoveFrameUndo(int row, const TXsheetCmdContext &ctx) : FrameUndo(row, ctx) {
    TXsheet *xsh  = xsheet();
    int colsCount = xsh->getColumnCount();
    for (int c = -1; c < colsCount; ++c) {
      if (c >= 0) m_cells.push_back(xsh->getCell(m_row, c));
      m_keyframes.push_back(TStageObject::Keyframe());
      TStageObject *obj = xsh->getStageObject(getObjectId(xsh, c));
      if (obj->isKeyframe(m_row)) m_keyframes.back() = obj->getKeyframe(m_row);
    }
    m_tag = xsh->getNavigationTags()->getTag(m_row);
  }

  void redo() const override {
    remove();
    notify();
  }

  void undo() const override {
    insert();

    TXsheet *xsh = xsheet();
    for (int c = -1; c < int(m_cells.size()); ++c) {
      if (c >= 0) xsh->setCell(m_row, c, m_cells[c]);
      const TStageObject::Keyframe &key = m_keyframes[c + 1];
      if (key.m_isKeyframe)
        xsh->getStageObject(getObjectId(xsh, c))
            ->setKeyframeWithoutUndo(m_row, key);
    }
    if (m_tag.m_frame != -1) {
      NavigationTags *tags = xsh->getNavigationTags();
      tags->addTag(m_tag.m_frame, m_tag.m_label);
      tags->setTagColor(m_tag.m_frame, m_tag.m_color);
    }
    notify();
  }

  int getSize() const override {
    return int(sizeof(*this) + m_cells.size() * sizeof(TXshCell) +
               m_keyframes.size() * sizeof(TStageObject::Keyframe));
  }

  std::wstring getHistoryString() override {
    return withArgs(
        uiText("QObject",
               QT_TRANSLATE_NOOP("QObject", "Remove Frame  at Frame %1")),
        {number(m_row + 1)});
  }
};

//=============================================================================
// ChangeDrawingsUndo
//-----------------------------------------------------------------------------

class ChangeDrawingsUndo final : public SheetUndo {
  struct Change {
    int row, col;
    TXshCell before, after;
  };
  std::vector<Change> m_changes;
  int m_delta;

public:
  ChangeDrawingsUndo(int delta, const TXsheetCmdContext &ctx)
      : SheetUndo(ctx), m_delta(delta) {}

  bool isEmpty() const { return m_changes.empty(); }

  // Changes the cell now.
  void change(int row, int col) {
    TXsheet *xsh = xsheet();
    Change c;
    c.row    = row;
    c.col    = col;
    c.before = xsh->getCell(row, col);
    if (!getNextDrawing(c.after, xsh, row, col)) return;
    set(c, c.after);
    m_changes.push_back(c);
  }

  void undo() const override {
    for (const Change &c : m_changes) set(c, c.before);
    tell();
  }
  void redo() const override {
    for (const Change &c : m_changes) set(c, c.after);
    tell();
  }
  void tell() const {
    m_ctx.xsheet->notifyXsheetChanged();
    m_ctx.scene->setDirtyFlag(true);
  }

  int getSize() const override {
    return int(sizeof(*this) + m_changes.size() * sizeof(Change));
  }

  std::wstring getHistoryString() override {
    return withArgs(
        uiText("QObject",
               QT_TRANSLATE_NOOP("QObject", "Change current drawing %1")),
        {number(m_delta)});
  }

private:
  void set(const Change &c, const TXshCell &cell) const {
    TXsheet *xsh = xsheet();
    if (cell.isEmpty())
      xsh->clearCells(c.row, c.col);
    else
      xsh->setCell(c.row, c.col, cell);
    // so that the column is placed anew
    TStageObject *obj = xsh->getStageObject(TStageObjectId::ColumnId(c.col));
    obj->setOffset(obj->getOffset());
  }

  static bool hasDrawings(const TXshCell &cell) {
    return cell.m_level &&
           (cell.m_level->getSimpleLevel() || cell.m_level->getChildLevel() ||
            cell.m_level->getSoundTextLevel());
  }

  bool getNextDrawing(TXshCell &next, TXsheet *xsh, int row, int col) const {
    next      = xsh->getCell(row, col);
    int delta = m_delta;
    if (next.isEmpty()) {
      // the drawing of the cell above, which has been changed before
      if (row == 0) return false;
      next  = xsh->getCell(row - 1, col);
      delta = 0;
    }
    if (next.isEmpty() || !hasDrawings(next)) return false;

    if (TXshSoundTextLevel *text = next.m_level->getSoundTextLevel()) {
      // its frames are 1, 2, ...
      const int count = int(text->m_framesText.size());
      if (count < 2) return false;
      const int index = (next.m_frameId.getNumber() - 1 + delta) % count;
      next.m_frameId  = TFrameId((index + count) % count + 1);
      return true;
    }

    std::vector<TFrameId> fids;
    next.m_level->getFids(fids);
    const int count = int(fids.size());
    if (count < 2) return false;
    auto it = std::find(fids.begin(), fids.end(), next.m_frameId);
    if (it == fids.end()) return false;
    const int index = (int(it - fids.begin()) + delta) % count;
    next.m_frameId  = fids[(index + count) % count];
    return true;
  }
};

bool addChangeDrawingsUndo(std::unique_ptr<ChangeDrawingsUndo> undo) {
  if (undo->isEmpty()) return false;
  ChangeDrawingsUndo *added = undo.release();
  TUndoManager::manager()->add(added);
  added->tell();
  return true;
}

//=============================================================================
// NewNoteLevelUndo
//-----------------------------------------------------------------------------

class NewNoteLevelUndo final : public SheetUndo {
  TXshSoundTextColumnP m_column;
  int m_col;
  std::string m_name;

public:
  NewNoteLevelUndo(TXshSoundTextColumn *column, int col,
                   const std::string &name, const TXsheetCmdContext &ctx)
      : SheetUndo(ctx), m_column(column), m_col(col), m_name(name) {}

  void undo() const override {
    xsheet()->removeColumn(m_col);
    notify();
  }
  void redo() const override {
    TXsheet *xsh = xsheet();
    xsh->insertColumn(m_col, m_column.getPointer());
    xsh->getStageObject(TStageObjectId::ColumnId(m_col))->setName(m_name);
    notify();
  }

  std::wstring getHistoryString() override {
    return uiText("QObject", QT_TRANSLATE_NOOP("QObject", "New Note Level"));
  }
};

//-----------------------------------------------------------------------------
// The number in "NoteLevel<number>", 0 if it is another name.

int noteLevelNumber(const std::string &name) {
  const std::string prefix("NoteLevel");
  if (name.compare(0, prefix.size(), prefix) != 0) return 0;
  const std::string digits = name.substr(prefix.size());
  if (digits.empty() || digits.size() > 9 ||
      digits.find_first_not_of("0123456789") != std::string::npos)
    return 0;
  return std::stoi(digits);
}

//=============================================================================
// SetCellMarkUndo
//-----------------------------------------------------------------------------

class SetCellMarkUndo final : public SheetUndo {
  int m_row, m_col;
  int m_before, m_after;

public:
  SetCellMarkUndo(int row, int col, int before, int after,
                  const TXsheetCmdContext &ctx)
      : SheetUndo(ctx)
      , m_row(row)
      , m_col(col)
      , m_before(before)
      , m_after(after) {}

  void undo() const override { set(m_before); }
  void redo() const override { set(m_after); }

  std::wstring getHistoryString() override {
    const std::wstring name =
        m_after < 0 ? uiText("QObject", QT_TRANSLATE_NOOP("QObject", "None"),
                             "Cell Mark")
                    : scene()->getProperties()->getCellMark(m_after).name;
    return withArgs(
        uiText("QObject",
               QT_TRANSLATE_NOOP("QObject",
                                 "Set Cell Mark at Column %1  Frame %2 to %3")),
        {number(m_col + 1), number(m_row + 1), name});
  }

private:
  void set(int mark) const {
    TXshColumn *column = xsheet()->getColumn(m_col);
    if (TXshCellColumn *cells = column ? column->getCellColumn() : nullptr)
      cells->setCellMark(m_row, mark);
    notify();
  }
};

//=============================================================================
// PlayRangeUndo
//-----------------------------------------------------------------------------

class PlayRangeUndo final : public SheetUndo {
  TSheetCmd::PlayRange m_before, m_after;

public:
  PlayRangeUndo(const TSheetCmd::PlayRange &before,
                const TSheetCmd::PlayRange &after, const TXsheetCmdContext &ctx)
      : SheetUndo(ctx), m_before(before), m_after(after) {}

  void undo() const override { set(m_before); }
  void redo() const override { set(m_after); }

  std::wstring getHistoryString() override {
    if (m_before.r0 > m_before.r1)
      return withArgs(
          uiText("QObject",
                 QT_TRANSLATE_NOOP("QObject", "Modify Play Range  : %1 - %2")),
          {number(m_after.r0 + 1), number(m_after.r1 + 1)});
    return withArgs(
        uiText("QObject",
               QT_TRANSLATE_NOOP("QObject",
                                 "Modify Play Range  : %1 - %2  >  %3 - %4")),
        {number(m_before.r0 + 1), number(m_before.r1 + 1),
         number(m_after.r0 + 1), number(m_after.r1 + 1)});
  }

private:
  void set(const TSheetCmd::PlayRange &range) const {
    TSheetCmd::setPlayRangeWithoutUndo(range, m_ctx);
    m_ctx.xsheet->notifyXsheetChanged();
  }
};

//=============================================================================
// SoundLevelsUndo
//-----------------------------------------------------------------------------

class SoundLevelsUndo final : public SheetUndo {
  int m_col;
  TXshSoundColumnP m_before, m_after;

public:
  SoundLevelsUndo(int col, TXshSoundColumn *before, TXshSoundColumn *after,
                  const TXsheetCmdContext &ctx)
      : SheetUndo(ctx), m_col(col), m_before(before), m_after(after) {}

  void undo() const override { set(m_before); }
  void redo() const override { set(m_after); }

  std::wstring getHistoryString() override {
    return uiText("QObject",
                  QT_TRANSLATE_NOOP("QObject", "Modify Sound Level"));
  }

private:
  void set(const TXshSoundColumnP &levels) const {
    TXshColumn *column = xsheet()->getColumn(m_col);
    if (TXshSoundColumn *sound = column ? column->getSoundColumn() : nullptr)
      sound->assignLevels(levels.getPointer());
    notify();
  }
};

//=============================================================================
// CameraResUndo, FrameRateUndo
//-----------------------------------------------------------------------------

class CameraResUndo final : public SheetUndo {
  TStageObjectId m_id;
  TCamera m_before, m_after;

public:
  CameraResUndo(const TStageObjectId &id, const TCamera &before,
                const TCamera &after, const TXsheetCmdContext &ctx)
      : SheetUndo(ctx), m_id(id), m_before(before), m_after(after) {}

  void undo() const override { set(m_before); }
  void redo() const override { set(m_after); }

  std::wstring getHistoryString() override {
    const TDimension before = m_before.getRes(), after = m_after.getRes();
    return withArgs(
        uiText("QObject",
               QT_TRANSLATE_NOOP("QObject",
                                 "Modify Camera Size  : %1x%2  >  %3x%4")),
        {number(before.lx), number(before.ly), number(after.lx),
         number(after.ly)});
  }

private:
  void set(const TCamera &camera) const {
    *xsheet()->getStageObject(m_id)->getCamera() = camera;
    m_ctx.scene->notifySceneChanged();
    m_ctx.xsheet->notifyXsheetChanged();
  }
};

class FrameRateUndo final : public SheetUndo {
public:
  // the sound cannot be computed back: its frames were rounded
  struct State {
    double rate = 0;
    std::vector<TXshSoundColumnP> sound;
  };

  explicit FrameRateUndo(const TXsheetCmdContext &ctx) : SheetUndo(ctx) {
    m_before = now();
  }
  void setDone() { m_after = now(); }

  void undo() const override { set(m_before); }
  void redo() const override { set(m_after); }

  std::wstring getHistoryString() override {
    return withArgs(
        uiText("QObject",
               QT_TRANSLATE_NOOP("QObject", "Modify Frame Rate  : %1  >  %2")),
        {text(m_before.rate), text(m_after.rate)});
  }

  void notify() const {
    m_ctx.scene->notifySceneChanged();
    xsheet()->updateFrameCount();
    m_ctx.xsheet->notifyXsheetChanged();
  }

private:
  State m_before, m_after;

  static std::wstring text(double rate) {
    std::wstring s = std::to_wstring(rate);
    s.erase(s.find_last_not_of(L'0') + 1);
    if (!s.empty() && (s.back() < L'0' || s.back() > L'9')) s.pop_back();
    return s;
  }
  State now() const {
    State state;
    state.rate =
        scene()->getProperties()->getOutputProperties()->getFrameRate();
    std::vector<TXshSoundColumn *> columns;
    scene()->getSoundColumns(columns);
    for (TXshSoundColumn *column : columns)
      state.sound.push_back(static_cast<TXshSoundColumn *>(column->clone()));
    return state;
  }
  void set(const State &state) const {
    scene()->getProperties()->getOutputProperties()->setFrameRate(state.rate);
    std::vector<TXshSoundColumn *> columns;
    scene()->getSoundColumns(columns);
    for (TXshSoundColumn *column : columns) column->setFrameRate(state.rate);
    assert(columns.size() == state.sound.size());
    for (size_t i = 0; i < std::min(columns.size(), state.sound.size()); ++i)
      columns[i]->assignLevels(state.sound[i].getPointer());
    notify();
  }
};

//=============================================================================
// LinkUndo
//-----------------------------------------------------------------------------

class LinkUndo final : public SheetUndo {
  TStageObjectId m_child, m_before, m_after;

public:
  LinkUndo(const TStageObjectId &child, const TStageObjectId &before,
           const TStageObjectId &after, const TXsheetCmdContext &ctx)
      : SheetUndo(ctx), m_child(child), m_before(before), m_after(after) {}

  void undo() const override { set(m_before); }
  void redo() const override { set(m_after); }

  std::wstring getHistoryString() override {
    return uiText("QObject", QT_TRANSLATE_NOOP("QObject", "Change Pegbar"));
  }

private:
  void set(const TStageObjectId &parent) const {
    xsheet()->setStageObjectParent(m_child, parent);
    notify();
  }
};

//=============================================================================
// CameraColumnUndo
//-----------------------------------------------------------------------------

class CameraColumnUndo final : public SheetUndo {
  int m_before, m_after;

public:
  CameraColumnUndo(int before, int after, const TXsheetCmdContext &ctx)
      : SheetUndo(ctx), m_before(before), m_after(after) {}

  void undo() const override { set(m_before); }
  void redo() const override { set(m_after); }

  std::wstring getHistoryString() override {
    return uiText("QObject",
                  QT_TRANSLATE_NOOP("QObject", "Camera Column Switch :  ")) +
           ::to_wstring(xsheet()
                            ->getStageObject(TStageObjectId::CameraId(m_after))
                            ->getName());
  }

private:
  void set(int cameraIndex) const {
    xsheet()->setCameraColumnIndex(cameraIndex);
    m_ctx.scene->notifySceneChanged();
    m_ctx.xsheet->notifyXsheetChanged();
    m_ctx.column->notifyColumnIndexSwitched();
  }
};

//=============================================================================
// MaskUndo
//-----------------------------------------------------------------------------

class MaskUndo final : public SheetUndo {
  int m_col;
  bool m_before;

public:
  MaskUndo(int col, bool before, const TXsheetCmdContext &ctx)
      : SheetUndo(ctx), m_col(col), m_before(before) {}

  void undo() const override { set(m_before); }
  void redo() const override { set(!m_before); }

  std::wstring getHistoryString() override {
    return uiText("QObject", QT_TRANSLATE_NOOP(
                                 "QObject", "Toggle vector column as mask. "));
  }

private:
  void set(bool isMask) const {
    TXshColumn *column = xsheet()->getColumn(m_col);
    if (!column) return;
    column->setIsMask(isMask);
    m_ctx.scene->notifySceneChanged();
    m_ctx.xsheet->notifyXsheetChanged();
  }
};

bool hasVectors(TXshColumn *column) {
  if (!column || column->getColumnType() != TXshColumn::eLevelType)
    return false;
  int r0, r1;
  column->getRange(r0, r1);
  for (int r = r0; r <= r1; r++) {
    TXshLevel *level = column->getCellColumn()->getCell(r).m_level.getPointer();
    if (level && level->getType() == PLI_XSHLEVEL) return true;
  }
  return false;
}

//=============================================================================
// CycleUndo
//-----------------------------------------------------------------------------

class CycleUndo final : public SheetUndo {
  TStageObjectId m_id;

public:
  CycleUndo(const TStageObjectId &id, const TXsheetCmdContext &ctx)
      : SheetUndo(ctx), m_id(id) {}

  void undo() const override {
    TStageObject *obj = xsheet()->getStageObject(m_id);
    if (!obj) return;
    obj->enableCycle(!obj->isCycleEnabled());
    m_ctx.scene->setDirtyFlag(true);
    m_ctx.object->notifyObjectIdChanged(false);
  }
  void redo() const override { undo(); }

  std::wstring getHistoryString() override {
    return withArgs(
        uiText("QObject", QT_TRANSLATE_NOOP("QObject", "Toggle cycle of  %1")),
        {::to_wstring(xsheet()->getStageObject(m_id)->getName())});
  }
};

}  // namespace

//=============================================================================
// Commands
//-----------------------------------------------------------------------------

void TSheetCmd::insertFrame(int row, const TXsheetCmdContext &ctx) {
  addAndDo(new InsertFrameUndo(row, ctx));
}

void TSheetCmd::removeFrames(int r0, int r1, const TXsheetCmdContext &ctx) {
  TUndoScopedBlock block;
  for (int row = r1; row >= r0; --row) addAndDo(new RemoveFrameUndo(row, ctx));
}

bool TSheetCmd::hasCells(int r0, int r1, const TXsheetCmdContext &ctx) {
  TXsheet *xsh = ctx.xsheet->getXsheet();
  for (int c = 0; c < xsh->getColumnCount(); ++c)
    for (int r = r0; r <= r1; ++r)
      if (!xsh->getCell(r, c).isEmpty()) return true;
  return false;
}

//-----------------------------------------------------------------------------

bool TSheetCmd::changeDrawings(int r0, int c0, int r1, int c1, int delta,
                               const TXsheetCmdContext &ctx) {
  std::unique_ptr<ChangeDrawingsUndo> undo(new ChangeDrawingsUndo(delta, ctx));
  for (int c = std::max(c0, 0); c <= c1; c++)
    for (int r = r0; r <= r1; r++) undo->change(r, c);
  return addChangeDrawingsUndo(std::move(undo));
}

bool TSheetCmd::changeHeldDrawings(int r0, int c0, int r1, int c1, int delta,
                                   const TXsheetCmdContext &ctx) {
  TXsheet *xsh = ctx.xsheet->getXsheet();
  std::unique_ptr<ChangeDrawingsUndo> undo(new ChangeDrawingsUndo(delta, ctx));
  for (int c = std::max(c0, 0); c <= c1; c++) {
    int r = r0;
    while (r <= r1) {
      const TXshCell cell = xsh->getCell(r, c);
      if (cell.isEmpty()) {
        r++;
        continue;
      }
      // where the hold ends, with the empty cells among the rows
      int next = r + 1;
      for (;; next++) {
        const TXshCell nextCell = xsh->getCell(next, c);
        if (nextCell != cell && !(nextCell.isEmpty() && next <= r1)) break;
      }
      for (; r < next; r++) undo->change(r, c);
    }
  }
  return addChangeDrawingsUndo(std::move(undo));
}

//-----------------------------------------------------------------------------

void TSheetCmd::newNoteLevel(int col, const TXsheetCmdContext &ctx) {
  TXsheet *xsh = ctx.xsheet->getXsheet();
  // before the column; the camera's is the first one always
  col = std::max(col, 0);

  TXshSoundTextColumn *column = new TXshSoundTextColumn();
  column->setXsheet(xsh);
  column->createSoundTextLevel(0, std::vector<std::wstring>{L" "});

  int last                  = 0;
  TStageObjectTree *objects = xsh->getStageObjectTree();
  for (int i = 0; i < objects->getStageObjectCount(); i++)
    last =
        std::max(last, noteLevelNumber(objects->getStageObject(i)->getName()));

  const std::string name = "NoteLevel" + std::to_string(last + 1);
  addAndDo(new NewNoteLevelUndo(column, col, name, ctx));
}

//-----------------------------------------------------------------------------

bool TSheetCmd::removeEmptyColumns(const TXsheetCmdContext &ctx) {
  TXsheet *xsh = ctx.xsheet->getXsheet();
  std::set<int> indices;
  for (int c = 0; c < xsh->getColumnCount(); c++) {
    TXshColumn *column = xsh->getColumn(c);
    if (!column || column->isEmpty()) indices.insert(c);
  }
  if (indices.empty()) return false;
  if (ctx.canDeleteColumns && !ctx.canDeleteColumns(indices)) return false;

  TColumnCmd::deleteColumns(indices, ctx);
  ctx.xsheet->notifyXsheetChanged();
  return true;
}

//-----------------------------------------------------------------------------

bool TSheetCmd::setCellMark(int row, int col, int mark,
                            const TXsheetCmdContext &ctx) {
  TXshColumn *column    = ctx.xsheet->getXsheet()->getColumn(col);
  TXshCellColumn *cells = column ? column->getCellColumn() : nullptr;
  if (!cells) return false;
  const int before = cells->getCellMark(row);
  TUndo *undo =
      new SetCellMarkUndo(row, col, before, mark == before ? -1 : mark, ctx);
  undo->redo();
  TUndoManager::manager()->add(undo);
  return true;
}

//-----------------------------------------------------------------------------

TSheetCmd::PlayRange TSheetCmd::getPlayRange(const TXsheetCmdContext &ctx) {
  PlayRange range;
  ctx.scene->getScene()->getProperties()->getPreviewProperties()->getRange(
      range.r0, range.r1, range.step);
  return range;
}

void TSheetCmd::setPlayRangeWithoutUndo(const PlayRange &range,
                                        const TXsheetCmdContext &ctx) {
  const bool all = range.r0 > range.r1;
  ctx.scene->getScene()->getProperties()->getPreviewProperties()->setRange(
      all ? 0 : range.r0, all ? -1 : range.r1, range.step);
  ctx.scene->notifySceneChanged();
}

void TSheetCmd::setPlayRange(const PlayRange &range,
                             const TXsheetCmdContext &ctx) {
  TUndoManager::manager()->add(
      new PlayRangeUndo(getPlayRange(ctx), range, ctx));
  ctx.scene->setDirtyFlag(true);
  setPlayRangeWithoutUndo(range, ctx);
}

void TSheetCmd::addPlayRangeUndo(const PlayRange &before,
                                 const TXsheetCmdContext &ctx) {
  TUndoManager::manager()->add(
      new PlayRangeUndo(before, getPlayRange(ctx), ctx));
  ctx.scene->setDirtyFlag(true);
}

//-----------------------------------------------------------------------------

void TSheetCmd::addSoundLevelsUndo(int col, TXshSoundColumn *before,
                                   const TXsheetCmdContext &ctx) {
  TXshColumn *column     = ctx.xsheet->getXsheet()->getColumn(col);
  TXshSoundColumn *sound = column ? column->getSoundColumn() : nullptr;
  if (!sound) return;
  TUndoManager::manager()->add(new SoundLevelsUndo(
      col, before, static_cast<TXshSoundColumn *>(sound->clone()), ctx));
  ctx.scene->setDirtyFlag(true);
  ctx.xsheet->notifyXsheetChanged();
}

//-----------------------------------------------------------------------------

bool TSheetCmd::setCameraRes(const TDimension &res,
                             const TXsheetCmdContext &ctx) {
  if (res.lx < 1 || res.ly < 1) return false;
  TStageObjectTree *objects = ctx.xsheet->getXsheet()->getStageObjectTree();
  const TCamera before      = *objects->getCurrentCamera();
  if (before.getRes() == res) return false;
  TCamera after     = before;
  const TPointD dpi = before.getDpi();
  after.setRes(res);
  after.setSize(TDimensionD(res.lx / dpi.x, res.ly / dpi.y));
  addAndDo(
      new CameraResUndo(objects->getCurrentCameraId(), before, after, ctx));
  return true;
}

bool TSheetCmd::setFrameRate(double rate, const TXsheetCmdContext &ctx) {
  TOutputProperties *output =
      ctx.scene->getScene()->getProperties()->getOutputProperties();
  if (!(rate >= 1 && rate <= 100) || output->getFrameRate() == rate)
    return false;
  FrameRateUndo *undo = new FrameRateUndo(ctx);
  output->setFrameRate(rate);
  ctx.scene->getScene()->updateSoundColumnFrameRate();
  undo->setDone();
  TUndoManager::manager()->add(undo);
  undo->notify();
  return true;
}

//-----------------------------------------------------------------------------

bool TSheetCmd::linkTo(const TStageObjectId &id, const TStageObjectId &parentId,
                       const TXsheetCmdContext &ctx) {
  const TStageObjectId before =
      ctx.xsheet->getXsheet()->getStageObjectParent(id);
  if (parentId == before) return false;
  addAndDo(new LinkUndo(id, before, parentId, ctx));
  return true;
}

bool TSheetCmd::setCameraColumn(int cameraIndex, const TXsheetCmdContext &ctx) {
  const int before = ctx.xsheet->getXsheet()->getCameraColumnIndex();
  if (cameraIndex == before) return false;
  TUndo *undo = new CameraColumnUndo(before, cameraIndex, ctx);
  undo->redo();
  TUndoManager::manager()->add(undo);
  return true;
}

bool TSheetCmd::toggleMask(int col, const TXsheetCmdContext &ctx) {
  TXshColumn *column = ctx.xsheet->getXsheet()->getColumn(col);
  if (!hasVectors(column)) return false;
  TUndo *undo = new MaskUndo(col, column->isMask(), ctx);
  undo->redo();
  TUndoManager::manager()->add(undo);
  return true;
}

void TSheetCmd::toggleCycle(const TStageObjectId &id,
                            const TXsheetCmdContext &ctx) {
  TUndo *undo = new CycleUndo(id, ctx);
  undo->redo();
  TUndoManager::manager()->add(undo);
}
