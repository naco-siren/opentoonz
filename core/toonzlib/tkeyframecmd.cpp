#include "toonz/tkeyframecmd.h"

// TnzLib includes
#include "toonz/stageobjectutil.h"
#include "toonz/tobjecthandlecore.h"
#include "toonz/tscenehandlecore.h"
#include "toonz/txshcell.h"
#include "toonz/txshcolumn.h"
#include "toonz/txsheet.h"
#include "toonz/txsheethandlecore.h"

// TnzCore includes
#include "tconvert.h"
#include "ttranslatabletext.h"
#include "tundo.h"

#include "historytypes.h"

#include <algorithm>
#include <memory>

using namespace TKeyframeCmd;

//-----------------------------------------------------------------------------
namespace {

bool isLocked(TXsheet *xsh, int col) {
  TXshColumn *column = xsh->getColumn(col);
  return column && column->isLocked();
}

TStageObject *getObject(TXsheet *xsh, int col) {
  return xsh->getStageObject(getObjectId(xsh, col));
}

//-----------------------------------------------------------------------------

// Who is told of a change: the sheet's listeners or the current object's.
enum class Tell { Sheet, Object };

void notify(const TXsheetCmdContext &ctx, Tell tell) {
  ctx.scene->setDirtyFlag(true);
  if (tell == Tell::Sheet)
    ctx.xsheet->notifyXsheetChanged();
  else
    ctx.object->notifyObjectIdChanged(false);
}

//=============================================================================
// KeyframesUndo
// Puts all the keyframes of the objects a command changed back, or as the
// command left them.
//-----------------------------------------------------------------------------

class KeyframesUndo : public TUndo {
protected:
  TXsheetCmdContext m_ctx;

private:
  Tell m_tell;
  ObjectKeyframes m_before, m_after;
  std::wstring m_text;
  int m_historyType;

public:
  // before the command, to be followed by the objects it changes ...
  KeyframesUndo(const TXsheetCmdContext &ctx, Tell tell,
                const std::wstring &text, int historyType)
      : m_ctx(ctx), m_tell(tell), m_text(text), m_historyType(historyType) {}

  void add(const TStageObjectId &id) { m_before.add(id, xsheet()); }
  void setBefore(const ObjectKeyframes &before) { m_before = before; }

  // ... after it
  void onAdd() override {
    m_after = m_before;
    m_after.update(xsheet());
  }

  void undo() const override { restore(m_before); }
  void redo() const override { restore(m_after); }

  int getSize() const override {
    return sizeof(*this) + m_before.getSize() + m_after.getSize();
  }
  std::wstring getHistoryString() override { return m_text; }
  int getHistoryType() override { return m_historyType; }

protected:
  TXsheet *xsheet() const { return m_ctx.xsheet->getXsheet(); }

  void restore(const ObjectKeyframes &keyframes) const {
    keyframes.restore(xsheet());
    notify(m_ctx, m_tell);
  }
};

//=============================================================================
// MoveKeyframesUndo
//-----------------------------------------------------------------------------

class MoveKeyframesUndo final : public KeyframesUndo {
  Positions m_from, m_to;

public:
  MoveKeyframesUndo(const TXsheetCmdContext &ctx, const Positions &from,
                    const Positions &to)
      : KeyframesUndo(
            ctx, Tell::Sheet,
            uiText("QObject", QT_TRANSLATE_NOOP("QObject", "Move Keyframe")),
            HistoryType::Xsheet)
      , m_from(from)
      , m_to(to) {}

  void undo() const override {
    select(m_from);
    KeyframesUndo::undo();
  }
  void redo() const override {
    select(m_to);
    KeyframesUndo::redo();
  }

private:
  void select(const Positions &positions) const {
    if (m_ctx.moveKeyframeSelection) m_ctx.moveKeyframeSelection(positions);
  }
};

//-----------------------------------------------------------------------------
// The keyframes of the columns from r0 on move by delta rows. In a column
// where they cannot, for there is one in the way, they stay.

bool shiftWithoutUndo(TXsheet *xsh, int r0, int c0, int c1, int delta) {
  bool shifted = false;
  for (int c = c0; c <= c1; c++) {
    if (isLocked(xsh, c)) continue;
    TStageObject *obj = getObject(xsh, c);
    TStageObject::KeyframeMap keyframes;
    obj->getKeyframes(keyframes);
    std::set<int> frames;
    for (auto it = keyframes.lower_bound(r0); it != keyframes.end(); ++it)
      frames.insert(it->first);
    if (!frames.empty() && obj->moveKeyframes(frames, delta)) shifted = true;
  }
  return shifted;
}

void addColumns(KeyframesUndo &undo, TXsheet *xsh, const Positions &positions,
                const Rows &rows) {
  for (const Position &pos : positions) undo.add(getObjectId(xsh, pos.second));
  for (int c = rows.c0; c <= rows.c1; c++) undo.add(getObjectId(xsh, c));
}

std::wstring shiftText(int by) {
  if (by > 0)
    return uiText("QObject",
                  QT_TRANSLATE_NOOP("QObject", "Shift Key Frames Down"));
  return uiText("QObject", QT_TRANSLATE_NOOP("QObject", "Shift Key Frames Up"));
}

//-----------------------------------------------------------------------------
// Of the keyframes before and after the row; nothing if there are not both.

typedef std::function<bool(TStageObject::Keyframe &, TStageObject::Keyframe &,
                           int rows)>
    ChangeSpan;

bool changeSpan(const TStageObjectId &id, int row, const TXsheetCmdContext &ctx,
                const ChangeSpan &change) {
  TStageObject *obj = ctx.xsheet->getXsheet()->getStageObject(id);
  if (!obj) return false;

  int r0, r1;
  double ease0, ease1;
  if (!obj->getKeyframeSpan(row, r0, ease0, r1, ease1)) return false;

  TStageObject::Keyframe k0 = obj->getKeyframe(r0);
  TStageObject::Keyframe k1 = obj->getKeyframe(r1);
  if (!change(k0, k1, r1 - r0)) return false;

  std::unique_ptr<KeyframesUndo> undo(new KeyframesUndo(
      ctx, Tell::Object,
      withArgs(
          uiText("QObject", QT_TRANSLATE_NOOP("QObject", "Set Keyframe : %1")),
          {::to_wstring(id.toString())}),
      HistoryType::Xsheet));
  undo->add(id);

  obj->setKeyframeWithoutUndo(r0, k0);
  obj->setKeyframeWithoutUndo(r1, k1);

  TUndoManager::manager()->add(undo.release());
  notify(ctx, Tell::Object);
  return true;
}

}  // namespace

//=============================================================================
// ObjectKeyframes
//-----------------------------------------------------------------------------

void ObjectKeyframes::add(const TStageObjectId &id, TXsheet *xsh) {
  if (m_objects.count(id)) return;
  TStageObject *obj = xsh->getStageObject(id);
  if (!obj) return;
  Object &object = m_objects[id];
  obj->getKeyframes(object.keyframes);
  object.cycle = obj->isCycleEnabled();
}

void ObjectKeyframes::update(TXsheet *xsh) {
  std::map<TStageObjectId, Object> objects;
  objects.swap(m_objects);
  for (const auto &object : objects) add(object.first, xsh);
}

void ObjectKeyframes::restore(TXsheet *xsh) const {
  for (const auto &object : m_objects) {
    TStageObject *obj = xsh->getStageObject(object.first);
    if (!obj) continue;
    TStageObject::KeyframeMap keyframes;
    obj->getKeyframes(keyframes);
    for (const auto &key : keyframes) obj->removeKeyframeWithoutUndo(key.first);
    for (const auto &key : object.second.keyframes)
      obj->setKeyframeWithoutUndo(key.first, key.second);
    obj->enableCycle(object.second.cycle);
  }
}

int ObjectKeyframes::getSize() const {
  size_t size = 0;
  for (const auto &object : m_objects)
    size += object.second.keyframes.size() * sizeof(TStageObject::Keyframe);
  return int(size);
}

//=============================================================================
// Commands
//-----------------------------------------------------------------------------

TStageObjectId TKeyframeCmd::getObjectId(TXsheet *xsh, int col) {
  return col >= 0 ? TStageObjectId::ColumnId(col)
                  : TStageObjectId::CameraId(xsh->getCameraColumnIndex());
}

//-----------------------------------------------------------------------------

void TKeyframeCmd::removeLockedColumns(Positions &positions, TXsheet *xsh) {
  for (auto it = positions.begin(); it != positions.end();)
    if (isLocked(xsh, it->second))
      it = positions.erase(it);
    else
      ++it;
}

//-----------------------------------------------------------------------------

bool TKeyframeCmd::toggleKeyframe(int row, int col,
                                  const TXsheetCmdContext &ctx) {
  TXsheet *xsh        = ctx.xsheet->getXsheet();
  const TXshCell cell = xsh->getCell(row, col);
  if (cell.getSoundLevel() || cell.getSoundTextLevel()) return false;

  const TStageObjectId id = getObjectId(xsh, col);
  TStageObject *obj       = xsh->getStageObject(id);
  if (!obj) return false;

  TUndo *undo;
  if (obj->isFullKeyframe(row)) {
    auto *remove =
        new UndoRemoveKeyFrame(id, row, obj->getKeyframe(row), ctx.xsheet);
    remove->setObjectHandle(ctx.object);
    undo = remove;
  } else {
    auto *set = new UndoSetKeyFrame(id, row, ctx.xsheet);
    set->setObjectHandle(ctx.object);
    undo = set;
  }
  TUndoManager::manager()->add(undo);
  undo->redo();
  ctx.scene->setDirtyFlag(true);
  return true;
}

//-----------------------------------------------------------------------------

void TKeyframeCmd::insertKeyframes(int row, const std::vector<int> &columns,
                                   const TXsheetCmdContext &ctx) {
  TXsheet *xsh = ctx.xsheet->getXsheet();
  std::unique_ptr<KeyframesUndo> undo(new KeyframesUndo(
      ctx, Tell::Sheet,
      withArgs(uiText("QObject",
                      QT_TRANSLATE_NOOP("QObject",
                                        "Insert Multiple Keys  at Frame %1")),
               {std::to_wstring(row + 1)}),
      HistoryType::Xsheet));

  bool changed = false;
  for (int c : columns) {
    TXshColumn *column = xsh->getColumn(c);
    if (!column || column->getSoundColumn() || column->isLocked()) continue;
    if (c >= 0 && column->isCellEmpty(row)) continue;
    TStageObject *obj = getObject(xsh, c);
    if (obj->isKeyframe(row)) continue;
    undo->add(obj->getId());
    obj->setKeyframeWithoutUndo(row);
    changed = true;
  }
  if (!changed) return;
  TUndoManager::manager()->add(undo.release());
  notify(ctx, Tell::Sheet);
}

//-----------------------------------------------------------------------------

void TKeyframeCmd::removeKeyframes(int row, const std::vector<int> &columns,
                                   const TXsheetCmdContext &ctx) {
  TXsheet *xsh = ctx.xsheet->getXsheet();
  std::unique_ptr<KeyframesUndo> undo(new KeyframesUndo(
      ctx, Tell::Sheet,
      withArgs(uiText("QObject",
                      QT_TRANSLATE_NOOP("QObject",
                                        "Remove Multiple Keys  at Frame %1")),
               {std::to_wstring(row + 1)}),
      HistoryType::Xsheet));

  bool changed = false;
  for (int c : columns) {
    TXshColumn *column = xsh->getColumn(c);
    if (column && (column->getSoundColumn() || column->isLocked())) continue;
    TStageObject *obj = getObject(xsh, c);
    if (!obj->isKeyframe(row)) continue;
    undo->add(obj->getId());
    obj->removeKeyframeWithoutUndo(row);
    changed = true;
  }
  if (!changed) return;
  TUndoManager::manager()->add(undo.release());
  notify(ctx, Tell::Sheet);
}

//-----------------------------------------------------------------------------

bool TKeyframeCmd::pasteKeyframes(const TKeyframeDataCore &data,
                                  Positions &positions, const Rows &rows,
                                  const TXsheetCmdContext &ctx) {
  TXsheet *xsh = ctx.xsheet->getXsheet();
  Positions pasted(positions);
  removeLockedColumns(pasted, xsh);
  Positions target(pasted);
  data.getKeyframes(target);

  std::unique_ptr<KeyframesUndo> undo(new KeyframesUndo(
      ctx, Tell::Sheet,
      uiText("QObject", QT_TRANSLATE_NOOP("QObject", "Paste Key Frames")),
      HistoryType::Unidentified));
  addColumns(*undo, xsh, target, rows);

  bool changed =
      shiftWithoutUndo(xsh, rows.r0, rows.c0, rows.c1, rows.r1 - rows.r0 + 1);
  if (!pasted.empty() && data.getKeyframes(pasted, xsh)) changed = true;
  positions = pasted;
  if (!changed) return false;

  TUndoManager::manager()->add(undo.release());
  notify(ctx, Tell::Sheet);
  return true;
}

//-----------------------------------------------------------------------------

bool TKeyframeCmd::deleteKeyframes(const Positions &positions, const Rows &rows,
                                   const TXsheetCmdContext &ctx) {
  TXsheet *xsh = ctx.xsheet->getXsheet();
  std::unique_ptr<KeyframesUndo> undo(new KeyframesUndo(
      ctx, Tell::Sheet,
      uiText("QObject", QT_TRANSLATE_NOOP("QObject", "Delete Key Frames")),
      HistoryType::Unidentified));
  addColumns(*undo, xsh, positions, rows);

  bool changed = false;
  for (const Position &pos : positions) {
    if (isLocked(xsh, pos.second)) continue;
    TStageObject *obj = getObject(xsh, pos.second);
    if (!obj->isKeyframe(pos.first)) continue;
    obj->removeKeyframeWithoutUndo(pos.first);
    changed = true;
  }
  if (shiftWithoutUndo(xsh, rows.r0, rows.c0, rows.c1,
                       -(rows.r1 - rows.r0 + 1)))
    changed = true;
  if (!changed) return false;

  TUndoManager::manager()->add(undo.release());
  notify(ctx, Tell::Sheet);
  return true;
}

//-----------------------------------------------------------------------------

bool TKeyframeCmd::shiftKeyframes(Positions &positions, int direction,
                                  const TXsheetCmdContext &ctx) {
  TXsheet *xsh = ctx.xsheet->getXsheet();
  Positions shifted(positions);
  removeLockedColumns(shifted, xsh);

  std::unique_ptr<KeyframesUndo> undo(new KeyframesUndo(
      ctx, Tell::Sheet, shiftText(direction), HistoryType::Unidentified));
  addColumns(*undo, xsh, shifted, Rows());

  // the ones in front first: they make room for the others
  std::vector<Position> order(shifted.begin(), shifted.end());
  if (direction > 0) std::reverse(order.begin(), order.end());

  shifted.clear();
  bool changed = false;
  for (Position pos : order) {
    TStageObject *obj = getObject(xsh, pos.second);
    if (!obj->isKeyframe(pos.first)) continue;
    if (pos.first + direction >= 0 &&
        obj->moveKeyframe(pos.first + direction, pos.first)) {
      pos.first += direction;
      changed = true;
    }
    shifted.insert(pos);
  }
  positions = shifted;
  if (!changed) return false;

  TUndoManager::manager()->add(undo.release());
  notify(ctx, Tell::Sheet);
  return true;
}

//-----------------------------------------------------------------------------

bool TKeyframeCmd::shiftKeyframesFrom(int r0, int c0, int c1, int by,
                                      const TXsheetCmdContext &ctx) {
  if (by == 0) return false;
  TXsheet *xsh = ctx.xsheet->getXsheet();
  std::unique_ptr<KeyframesUndo> undo(new KeyframesUndo(
      ctx, Tell::Sheet, shiftText(by), HistoryType::Unidentified));
  Rows rows;
  rows.c0 = c0;
  rows.c1 = c1;
  addColumns(*undo, xsh, Positions(), rows);
  if (!shiftWithoutUndo(xsh, r0, c0, c1, by)) return false;

  TUndoManager::manager()->add(undo.release());
  notify(ctx, Tell::Sheet);
  return true;
}

//-----------------------------------------------------------------------------

bool TKeyframeCmd::setInterpolation(const TStageObjectId &id, int row,
                                    TDoubleKeyframe::Type type,
                                    const TXsheetCmdContext &ctx) {
  return changeSpan(
      id, row, ctx,
      [type](TStageObject::Keyframe &k0, TStageObject::Keyframe &k1, int) {
        for (int i = 0; i < TStageObject::T_ChannelCount; i++) {
          k0.m_channels[i].m_type     = type;
          k1.m_channels[i].m_prevType = type;
        }
        return true;
      });
}

bool TKeyframeCmd::setAcceleration(const TStageObjectId &id, int row,
                                   const TXsheetCmdContext &ctx) {
  return changeSpan(
      id, row, ctx,
      [](TStageObject::Keyframe &k0, TStageObject::Keyframe &k1, int rows) {
        if (k0.m_easeOut == rows) return false;
        k0.m_easeOut = rows;
        k1.m_easeIn  = 0;
        return true;
      });
}

bool TKeyframeCmd::setDeceleration(const TStageObjectId &id, int row,
                                   const TXsheetCmdContext &ctx) {
  return changeSpan(
      id, row, ctx,
      [](TStageObject::Keyframe &k0, TStageObject::Keyframe &k1, int rows) {
        if (k1.m_easeIn == rows) return false;
        k0.m_easeOut = 0;
        k1.m_easeIn  = rows;
        return true;
      });
}

bool TKeyframeCmd::setConstantSpeed(const TStageObjectId &id, int row,
                                    const TXsheetCmdContext &ctx) {
  return changeSpan(
      id, row, ctx,
      [](TStageObject::Keyframe &k0, TStageObject::Keyframe &k1, int) {
        k0.m_easeOut = 0;
        k1.m_easeIn  = 0;
        return true;
      });
}

bool TKeyframeCmd::resetInterpolation(const TStageObjectId &id, int row,
                                      const TXsheetCmdContext &ctx) {
  return changeSpan(
      id, row, ctx,
      [](TStageObject::Keyframe &k0, TStageObject::Keyframe &k1, int) {
        for (double *ease :
             {&k0.m_easeOut, &k0.m_easeIn, &k1.m_easeOut, &k1.m_easeIn})
          if (*ease != 0) *ease = 1;
        return true;
      });
}

//-----------------------------------------------------------------------------

void TKeyframeCmd::addKeyframeHandleUndo(const TStageObjectId &id, int row,
                                         const ObjectKeyframes &before,
                                         const TXsheetCmdContext &ctx) {
  auto *undo = new KeyframesUndo(
      ctx, Tell::Object,
      withArgs(uiText("QObject",
                      QT_TRANSLATE_NOOP("QObject",
                                        "Move keyframe handle  : %1  Handle "
                                        "of the keyframe %2")),
               {::to_wstring(id.toString()), std::to_wstring(row + 1)}),
      HistoryType::Xsheet);
  undo->setBefore(before);
  TUndoManager::manager()->add(undo);
  ctx.scene->setDirtyFlag(true);
}

//=============================================================================
// Mover
//-----------------------------------------------------------------------------

void Mover::start(const Positions &positions, Mode mode, bool copy,
                  const TXsheetCmdContext &ctx) {
  m_ctx    = ctx;
  m_mode   = mode;
  m_copy   = copy;
  m_by     = 0;
  m_before = ObjectKeyframes();
  m_start.clear();

  TXsheet *xsh = m_ctx.xsheet->getXsheet();
  for (const Position &pos : positions) {
    if (isLocked(xsh, pos.second)) continue;
    TStageObject *obj = getObject(xsh, pos.second);
    if (!obj->isKeyframe(pos.first)) continue;
    m_start.insert(pos);
    m_before.add(obj->getId(), xsh);
  }
  m_positions = m_start;
}

//-----------------------------------------------------------------------------

bool Mover::moveTo(int by) {
  if (m_start.empty()) return false;
  by = std::max(by, -m_start.begin()->first);
  if (by == m_by) return false;

  TXsheet *xsh = m_ctx.xsheet->getXsheet();
  ObjectKeyframes now(m_before);
  now.update(xsh);
  m_before.restore(xsh);

  if (by != 0 && m_mode == Move)
    for (const Position &pos : m_start)
      if (getObject(xsh, pos.second)->isKeyframe(pos.first + by) &&
          (m_copy || !m_start.count(Position(pos.first + by, pos.second)))) {
        now.restore(xsh);
        return false;
      }

  m_by = by;
  m_positions.clear();

  std::map<Position, TStageObject::Keyframe> keyframes;
  for (const Position &pos : m_start) {
    TStageObject *obj = getObject(xsh, pos.second);
    keyframes[pos]    = obj->getKeyframe(pos.first);
  }
  if (by != 0) {
    if (!m_copy)
      for (const Position &pos : m_start)
        getObject(xsh, pos.second)->removeKeyframeWithoutUndo(pos.first);

    for (const auto &key : keyframes) {
      const int row     = key.first.first + by;
      TStageObject *obj = getObject(xsh, key.first.second);
      if (m_mode == Insert) {
        std::set<int> next;
        for (int r = row; obj->isKeyframe(r); r++) next.insert(r);
        if (!next.empty()) obj->moveKeyframes(next, 1);
      } else
        obj->removeKeyframeWithoutUndo(row);
      obj->setKeyframeWithoutUndo(row, key.second);
    }
  }
  for (const Position &pos : m_start)
    m_positions.insert(Position(pos.first + by, pos.second));
  return true;
}

//-----------------------------------------------------------------------------

bool Mover::finish() {
  if (m_by == 0) return false;
  auto *undo = new MoveKeyframesUndo(m_ctx, m_start, m_positions);
  undo->setBefore(m_before);
  TUndoManager::manager()->add(undo);
  notify(m_ctx, Tell::Sheet);
  m_by = 0;
  return true;
}
