#include "toonz/keyframedatacore.h"

// TnzLib includes
#include "toonz/preferences.h"
#include "toonz/tkeyframecmd.h"
#include "toonz/txshcolumn.h"
#include "toonz/txsheet.h"

#include <algorithm>
#include <cassert>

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
    m_isPegbarsCycleEnabled[col] = obj->isCycleEnabled();
    if (obj->isKeyframe(row))
      m_keyData[Position(row - r0, col - c0)] = obj->getKeyframe(row);
  }
}

//-----------------------------------------------------------------------------

bool TKeyframeDataCore::getKeyframes(Positions &positions, TXsheet *xsh) const {
  int r0 = positions.begin()->first;
  int c0 = positions.begin()->second;
  std::map<int, int> firstRowCol, lastRowCol;
  firstRowCol.insert(std::make_pair(c0, r0));
  lastRowCol.insert(std::make_pair(c0, r0));
  for (auto it = std::next(positions.begin()); it != positions.end(); ++it) {
    r0 = std::min(r0, it->first);
    c0 = std::min(c0, it->second);
    firstRowCol.insert(std::make_pair(it->second, it->first));
    if (!lastRowCol.insert(std::make_pair(it->second, it->first)).second)
      lastRowCol[it->second] = c0;
  }

  positions.clear();
  bool keyFrameChanged = false;
  for (const auto &key : m_keyData) {
    int row = r0 + key.first.first;
    int col = c0 + key.first.second;
    positions.insert(Position(row, col));
    TXshColumn *column = xsh->getColumn(col);
    if (column && (column->getSoundColumn() || column->isLocked())) continue;
    TStageObject *obj =
        xsh->getStageObject(TKeyframeCmd::getObjectId(xsh, col));
    assert(obj);
    keyFrameChanged = true;

    int kF, kL, kP, kN;
    double e0, e1;
    obj->getKeyframeRange(kF, kL);
    obj->setKeyframeWithoutUndo(row, key.second);

    const TDoubleKeyframe::Type newType =
        TDoubleKeyframe::Type(Preferences::instance()->getKeyframeType());

    auto itF                      = firstRowCol.find(col);
    auto itL                      = lastRowCol.find(col);
    TStageObject::Keyframe newKey = obj->getKeyframe(row);
    // Process 1st key added in column
    if (itF != firstRowCol.end() && itF->second == row) {
      if (row > kL) {
        // If new key was added after the existing last one, create new
        // interpolation between them using preference setting
        TStageObject::Keyframe prevKey = obj->getKeyframe(kL);
        for (int i = 0; i < TStageObject::T_ChannelCount; i++) {
          if (newKey.m_channels[i].m_isKeyframe &&
              prevKey.m_channels[i].m_isKeyframe) {
            prevKey.m_channels[i].m_type    = newType;
            newKey.m_channels[i].m_prevType = newType;
          }
        }
        obj->setKeyframeWithoutUndo(kL, prevKey);
        obj->setKeyframeWithoutUndo(row, newKey);
      } else if (row > kF) {
        // If new key was added between existing keys, sync new key's previous
        // interpolation to key just before it
        if (!obj->getKeyframeSpan(row - 1, kP, e0, kN, e1)) kP = row - 1;
        TStageObject::Keyframe prevKey = obj->getKeyframe(kP);
        for (int i = 0; i < TStageObject::T_ChannelCount; i++) {
          if (newKey.m_channels[i].m_isKeyframe &&
              prevKey.m_channels[i].m_isKeyframe)
            newKey.m_channels[i].m_prevType = prevKey.m_channels[i].m_type;
        }
        obj->setKeyframeWithoutUndo(row, newKey);
      }
    }
    // Process last key added in column
    if (itL != lastRowCol.end() && itL->second == row) {
      if (row < kF) {
        // If new key was added before the existing 1st one, create new
        // interpolation between them using preference setting
        TStageObject::Keyframe nextKey = obj->getKeyframe(kF);
        for (int i = 0; i < TStageObject::T_ChannelCount; i++) {
          if (newKey.m_channels[i].m_isKeyframe &&
              nextKey.m_channels[i].m_isKeyframe) {
            newKey.m_channels[i].m_type      = newType;
            nextKey.m_channels[i].m_prevType = newType;
          }
        }
        obj->setKeyframeWithoutUndo(row, newKey);
        obj->setKeyframeWithoutUndo(kF, nextKey);
      } else if (row < kL) {
        // If new key was added between existing keys, sync new key to the next
        // key's previous interpolation
        obj->setKeyframeWithoutUndo(row, newKey);
      }
    }
  }
  if (!keyFrameChanged) return false;

  for (const auto &cycle : m_isPegbarsCycleEnabled)
    xsh->getStageObject(TKeyframeCmd::getObjectId(xsh, cycle.first))
        ->enableCycle(cycle.second);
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
