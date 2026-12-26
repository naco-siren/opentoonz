#pragma once

#ifndef TKEYFRAMECMD_H
#define TKEYFRAMECMD_H

#include "toonz/txsheetcmdcontext.h"
#include "toonz/keyframedatacore.h"

// TnzBase includes
#include "tdoublekeyframe.h"

#include <map>
#include <set>
#include <vector>

#undef DVAPI
#undef DVVAR
#ifdef TOONZLIB_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

//! The commands on the keyframes of the sheet's columns and of its camera
//! (column -1), without Qt (step 10 of doc/nexttoonz_phase3_canvas.md). A
//! locked column's stay as they are, except for toggleKeyframe().
namespace TKeyframeCmd {

typedef TKeyframeDataCore::Position Position;  //!< row, column
typedef TKeyframeDataCore::Positions Positions;

//! What the keyframes of this column move.
DVAPI TStageObjectId getObjectId(TXsheet *xsh, int col);

//! Takes the positions of locked columns out.
DVAPI void removeLockedColumns(Positions &positions, TXsheet *xsh);

//! Sets a key for everything the column does at this row, or removes the key
//! if there is one for everything already.
DVAPI bool toggleKeyframe(int row, int col, const TXsheetCmdContext &ctx);

//! For several columns: sets the keys that are missing, where there is a
//! drawing, or removes the ones that are there.
DVAPI void insertKeyframes(int row, const std::vector<int> &columns,
                           const TXsheetCmdContext &ctx);
DVAPI void removeKeyframes(int row, const std::vector<int> &columns,
                           const TXsheetCmdContext &ctx);

//! Rows of some columns a command inserts or removes: the keyframes from the
//! first one on move by their number. None, as long as there is no column.
struct Rows {
  int r0 = 0, r1 = 0;
  int c0 = 0, c1 = -1;
};

//! Puts the data's keyframes at the positions, from the first one on, which
//! become the ones of the pasted keyframes; first makes room for these rows.
DVAPI bool pasteKeyframes(const TKeyframeDataCore &data, Positions &positions,
                          const Rows &rows, const TXsheetCmdContext &ctx);

//! Removes the keyframes; then the ones after these rows close them.
DVAPI bool deleteKeyframes(const Positions &positions, const Rows &rows,
                           const TXsheetCmdContext &ctx);

//! Moves the keyframes by one row (direction: 1, -1), unless there is one
//! where they would go; the positions change.
DVAPI bool shiftKeyframes(Positions &positions, int direction,
                          const TXsheetCmdContext &ctx);

//! Moves all the keyframes from row r0 on, by \p by rows.
DVAPI bool shiftKeyframesFrom(int r0, int c0, int c1, int by,
                              const TXsheetCmdContext &ctx);

//! How a column goes from the keyframe before the row to the one after it:
//! the type, or the eases of these two, all of the time between them, none
//! of it, or one frame where there is any.
DVAPI bool setInterpolation(const TStageObjectId &id, int row,
                            TDoubleKeyframe::Type type,
                            const TXsheetCmdContext &ctx);
DVAPI bool setAcceleration(const TStageObjectId &id, int row,
                           const TXsheetCmdContext &ctx);
DVAPI bool setDeceleration(const TStageObjectId &id, int row,
                           const TXsheetCmdContext &ctx);
DVAPI bool setConstantSpeed(const TStageObjectId &id, int row,
                            const TXsheetCmdContext &ctx);
DVAPI bool resetInterpolation(const TStageObjectId &id, int row,
                              const TXsheetCmdContext &ctx);

//! All the keyframes of some stage objects.
class DVAPI ObjectKeyframes {
  struct Object {
    TStageObject::KeyframeMap keyframes;
    bool cycle = false;
  };
  std::map<TStageObjectId, Object> m_objects;

public:
  void add(const TStageObjectId &id, TXsheet *xsh);  //!< as they are now
  void update(TXsheet *xsh);                         //!< all, as they are now
  void restore(TXsheet *xsh) const;
  int getSize() const;
};

//! After a drag has changed the ease of the keyframe at this row: the undo.
DVAPI void addKeyframeHandleUndo(const TStageObjectId &id, int row,
                                 const ObjectKeyframes &before,
                                 const TXsheetCmdContext &ctx);

//! A drag of keyframes: start(), moveTo() as often as the mouse moves,
//! finish(). While it lasts the sheet's listeners are not told.
class DVAPI Mover {
public:
  //! What becomes of the keyframes where the dragged ones go.
  enum Mode {
    Move,      //!< they stop them
    Insert,    //!< they move on
    Overwrite  //!< they are replaced
  };

  //! \p copy: a copy stays where the drag began.
  void start(const Positions &positions, Mode mode, bool copy,
             const TXsheetCmdContext &ctx);

  //! Moves the keyframes to \p by rows from where the drag began, or up to
  //! the first row. False: they cannot go there and stay where they are now.
  bool moveTo(int by);

  //! Where they are now.
  const Positions &getPositions() const { return m_positions; }

  //! Adds the undo, if they moved.
  bool finish();

private:
  TXsheetCmdContext m_ctx;
  Mode m_mode = Move;
  bool m_copy = false;
  Positions m_start, m_positions;
  int m_by = 0;
  ObjectKeyframes m_before;
};

}  // namespace TKeyframeCmd

#endif
