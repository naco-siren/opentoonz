#include "toonz/keyframedatacore.h"

// TnzLib includes
#include "toonz/preferences.h"
#include "toonz/tkeyframecmd.h"
#include "toonz/txshcolumn.h"
#include "toonz/txsheet.h"

#include <algorithm>
#include <cassert>
#include <iterator>

//-----------------------------------------------------------------------------
namespace {

typedef TKeyframeDataCore::Position Position;
typedef TKeyframeDataCore::Positions Positions;

Position firstOf(const Positions &positions) {
  Position first = *positions.begin();
  for (const Position &pos : positions)
    first.second = std::min(first.second, pos.second);
  return first;  // the first row is the first position's
}

// Between the keys of these rows, in the channels where both are keys.
void setInterpolation(TStageObject *obj, int r0, int r1,
                      TDoubleKeyframe::Type type) {
  TStageObject::Keyframe k0 = obj->getKeyframe(r0);
  TStageObject::Keyframe k1 = obj->getKeyframe(r1);
  for (int i = 0; i < TStageObject::T_ChannelCount; i++)
    if (k0.m_channels[i].m_isKeyframe && k1.m_channels[i].m_isKeyframe) {
      k0.m_channels[i].m_type     = type;
      k1.m_channels[i].m_prevType = type;
    }
  obj->setKeyframeWithoutUndo(r0, k0);
  obj->setKeyframeWithoutUndo(r1, k1);
}

// The second key knows the interpolation of the first.
void keepInterpolation(TStageObject *obj, int r0, int r1) {
  const TStageObject::Keyframe k0 = obj->getKeyframe(r0);
  TStageObject::Keyframe k1       = obj->getKeyframe(r1);
  for (int i = 0; i < TStageObject::T_ChannelCount; i++)
    if (k0.m_channels[i].m_isKeyframe && k1.m_channels[i].m_isKeyframe)
      k1.m_channels[i].m_prevType = k0.m_channels[i].m_type;
  obj->setKeyframeWithoutUndo(r1, k1);
}

}  // namespace

//=============================================================================
// TKeyframeDataCore
//-----------------------------------------------------------------------------

void TKeyframeDataCore::setKeyframes(const Positions &positions, TXsheet *xsh,
                                     Position startPos) {
  if (positions.empty()) return;

  int r0 = firstOf(positions).first, c0 = firstOf(positions).second;
  int r1 = r0, c1 = c0;
  for (const Position &pos : positions) {
    r1 = std::max(r1, pos.first);
    c1 = std::max(c1, pos.second);
  }

  m_columnSpanCount = c1 - c0 + 1;
  m_rowSpanCount    = r1 - r0 + 1;

  if (startPos.first >= 0 && startPos.second >= 0)
    m_offset = Position(r0 - startPos.first, c0 - startPos.second);

  for (const Position &pos : positions) {
    int row = pos.first, col = pos.second;
    TStageObject *obj =
        xsh->getStageObject(TKeyframeCmd::getObjectId(xsh, col));
    assert(obj);
    m_isPegbarsCycleEnabled[col - c0] = obj->isCycleEnabled();
    if (obj->isKeyframe(row))
      m_keyData[Position(row - r0, col - c0)] = obj->getKeyframe(row);
  }
}

//-----------------------------------------------------------------------------

bool TKeyframeDataCore::getKeyframes(Positions &positions, TXsheet *xsh) const {
  const Position start = firstOf(positions);

  // of each column: the first and the last row that gets a key, and the ones
  // that had one before
  struct Column {
    TStageObject *obj = nullptr;
    int first, last;
    int oldFirst, oldLast;
    bool hadKeys;
  };
  std::map<int, Column> columns;

  positions.clear();
  for (const auto &key : m_keyData) {
    const int row = start.first + key.first.first;
    const int col = start.second + key.first.second;
    positions.insert(Position(row, col));
    TXshColumn *column = xsh->getColumn(col);
    if (column && (column->getSoundColumn() || column->isLocked())) continue;

    auto it = columns.find(col);
    if (it != columns.end()) {
      it->second.first = std::min(it->second.first, row);
      it->second.last  = std::max(it->second.last, row);
      continue;
    }
    Column c;
    c.obj = xsh->getStageObject(TKeyframeCmd::getObjectId(xsh, col));
    assert(c.obj);
    c.first = c.last = row;
    c.hadKeys        = c.obj->getKeyframeRange(c.oldFirst, c.oldLast);
    columns[col]     = c;
  }
  if (columns.empty()) return false;

  for (const auto &key : m_keyData) {
    auto it = columns.find(start.second + key.first.second);
    if (it != columns.end())
      it->second.obj->setKeyframeWithoutUndo(start.first + key.first.first,
                                             key.second);
  }

  // The interpolation between the keys that are new and the ones that were
  // there before and after them
  const TDoubleKeyframe::Type newType =
      TDoubleKeyframe::Type(Preferences::instance()->getKeyframeType());
  for (const auto &column : columns) {
    const Column &c = column.second;
    if (!c.hadKeys) continue;

    if (c.first > c.oldLast)
      // behind them all: the preference's
      setInterpolation(c.obj, c.oldLast, c.first, newType);
    else if (c.first > c.oldFirst) {
      // between them: the one of the key before
      TStageObject::KeyframeMap keys;
      c.obj->getKeyframes(keys);
      auto k = keys.find(c.first);
      if (k != keys.end() && k != keys.begin())
        keepInterpolation(c.obj, std::prev(k)->first, c.first);
    }
    // before them all
    if (c.last < c.oldFirst)
      setInterpolation(c.obj, c.last, c.oldFirst, newType);
  }

  // Whether they repeat goes with them to a column that had none; the keys of
  // another column's own animation do not change it.
  for (const auto &cycle : m_isPegbarsCycleEnabled) {
    auto it = columns.find(start.second + cycle.first);
    if (it != columns.end() && !it->second.hadKeys)
      it->second.obj->enableCycle(cycle.second);
  }
  return true;
}

//-----------------------------------------------------------------------------

void TKeyframeDataCore::getKeyframes(Positions &positions) const {
  if (positions.empty()) return;
  const Position first = firstOf(positions);
  positions.clear();
  for (const auto &key : m_keyData)
    positions.insert(Position(first.first + key.first.first,
                              first.second + key.first.second));
}
