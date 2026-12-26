#pragma once

#ifndef KEYFRAMEDATACORE_H
#define KEYFRAMEDATACORE_H

#include "tcommon.h"
#include "toonz/tstageobject.h"
#include "toonz/tstageobjectkeyframe.h"

#include <map>
#include <set>
#include <utility>

#undef DVAPI
#undef DVVAR
#ifdef TOONZLIB_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

class TXsheet;

//=============================================================================
// TKeyframeDataCore
// Keyframes of columns, and of the camera (column -1), as the commands copy
// them: where they are in relation to the first row and column. What the
// application puts on the clipboard is a TKeyframeData (toonz/keyframedata.h),
// which is one of these.
//-----------------------------------------------------------------------------

class DVAPI TKeyframeDataCore {
public:
  typedef std::pair<int, int> Position;  // row, column
  typedef std::set<Position> Positions;
  typedef std::map<Position, TStageObject::Keyframe> KeyData;

  KeyData m_keyData;
  int m_columnSpanCount = 0;
  int m_rowSpanCount    = 0;

  Position m_offset = Position(0, 0);

  // by column: whether it repeats its keyframes
  std::map<int, bool> m_isPegbarsCycleEnabled;

  // data <- xsh
  void setKeyframes(const Positions &positions, TXsheet *xsh,
                    Position startPos = Position(-1, -1));

  // data -> xsh, from the first of the positions on; they become the ones of
  // the data's keyframes. Returns whether there was a column to change.
  bool getKeyframes(Positions &positions, TXsheet *xsh) const;

  // Only the positions.
  void getKeyframes(Positions &positions) const;

  int getColumnSpanCount() const { return m_columnSpanCount; }
  int getRowSpanCount() const { return m_rowSpanCount; }

  void setKeyframesOffset(int row, int col) { m_offset = Position(row, col); }
  Position getKeyframesOffset() const { return m_offset; }
};

#endif
