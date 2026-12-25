#pragma once

#ifndef TDRAWINGCMD_H
#define TDRAWINGCMD_H

#include "toonz/txsheetcmdcontext.h"
#include "toonz/txshsimplelevel.h"

// TnzCore includes
#include "tfilepath.h"
#include "timage.h"
#include "tpalette.h"

#include <map>
#include <set>
#include <string>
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

//=============================================================================
// TDrawingCreation
// What TDrawingCmd::touchDrawing() had to create, for the undo of what was
// drawn there.
//-----------------------------------------------------------------------------

struct TDrawingCreation {
  //! A range of cells of the xsheet that the new frame changed.
  struct CellOps {
    int r0;
    int r1;
    enum Type {
      ExistingToNew = 0,  //!< the cells above's frame => the new one
      BlankToExisting,    //!< empty => the cells above's frame
      BlankToNew          //!< empty => the new one
    } type;
  };

  bool levelCreated    = false;
  bool frameCreated    = false;
  bool levelRenumbered = false;  //!< its frames: from oldFids to newFids
  std::vector<CellOps> cells;
  std::vector<TFrameId> oldFids;
  std::vector<TFrameId> newFids;
};

//=============================================================================
// TDrawingCreationRecord
// The part of an undo that takes away the drawing that was created, and its
// level and its cells, and puts them back. The undos of the tools
// (ToolUtils::TToolUndo) and of the commands below have one.
//-----------------------------------------------------------------------------

class DVAPI TDrawingCreationRecord {
protected:
  TXshSimpleLevelP m_level;
  TFrameId m_frameId;
  int m_row, m_col;  // the current cell
  bool m_isEditingLevel;
  TDrawingCreation m_creation;
  TPaletteP m_oldPalette;
  std::string m_imageId;  // the created drawing, in the image cache

public:
  //! \p oldPalette: if any, what the level's palette becomes by undoing.
  TDrawingCreationRecord(TXshSimpleLevel *level, const TFrameId &frameId,
                         const TDrawingCreation &creation,
                         const TPaletteP &oldPalette,
                         const TXsheetCmdContext &ctx);
  ~TDrawingCreationRecord();

  TDrawingCreationRecord(const TDrawingCreationRecord &) = delete;
  TDrawingCreationRecord &operator=(const TDrawingCreationRecord &) = delete;

  void insertLevelAndFrame(const TXsheetCmdContext &ctx) const;
  void removeLevelAndFrame(const TXsheetCmdContext &ctx) const;
};

//=============================================================================
// TDrawingCmd
// The drawings of the cells and the frames of the levels, without Qt (step
// 21d of doc/nexttoonz_core_noqt.md).
//-----------------------------------------------------------------------------

namespace TDrawingCmd {

struct DVAPI TouchOptions {
  //! The types a new level may have: the preferred one (Preferences) if it is
  //! among them, otherwise the first. None: no level is created.
  std::vector<int> levelTypes;
  bool autoCreate    = true;  //!< create what is missing
  bool createInHolds = false;  //!< a new drawing where a drawing is held

  //! as the preferences say
  static TouchOptions fromPreferences(const std::vector<int> &levelTypes);
};

//! The drawing of the cell, to be modified; creates the frame, the cells and
//! the level where the options allow it, and tells what it created. Null if
//! there is none. Not in the history.
DVAPI TImage *touchDrawing(int row, int col, const TouchOptions &options,
                           TDrawingCreation &creation,
                           const TXsheetCmdContext &ctx);

//! The same for the current cell, or the current frame of the level when that
//! is edited by itself (then nothing but the frame is created). What the
//! drawing tools do before they draw. Null on a motion path.
DVAPI TImage *touchCurrentDrawing(const TouchOptions &options,
                                  TDrawingCreation &creation,
                                  const TXsheetCmdContext &ctx);

//! The same for a frame of a level.
DVAPI TImage *touchFrame(TXshSimpleLevel *sl, TFrameId fid, bool autoCreate,
                         TDrawingCreation &creation,
                         const TXsheetCmdContext &ctx);

//! Puts a new empty drawing in the cell, in place of the one that is there
//! (the cell becomes current), or before it: \p insert.
DVAPI TCmdResult createBlankDrawing(int row, int col, bool insert,
                                    const std::vector<int> &levelTypes,
                                    const TXsheetCmdContext &ctx);

//! Puts a new empty drawing after the one of the cell and its hold.
DVAPI TCmdResult insertBlankDrawing(int row, int col,
                                    const std::vector<int> &levelTypes,
                                    const TXsheetCmdContext &ctx);

//! Puts a copy of the cell's drawing in the next cell, or in this one if it
//! holds the drawing above or is empty below one.
DVAPI TCmdResult duplicateDrawing(int row, int col,
                                  const std::vector<int> &levelTypes,
                                  const TXsheetCmdContext &ctx);

//! Adds empty frames; the ones that have their numbers move on.
DVAPI bool addFrames(TXshSimpleLevel *sl, int start, int end, int step,
                     const TXsheetCmdContext &ctx);
//! Takes the frames away.
DVAPI bool removeFrames(TXshSimpleLevel *sl, const std::set<TFrameId> &frames,
                        const TXsheetCmdContext &ctx);
//! Makes the frames empty.
DVAPI bool clearFrames(TXshSimpleLevel *sl, const std::set<TFrameId> &frames,
                       const TXsheetCmdContext &ctx);
//! Puts copies of the frames after the last of them.
DVAPI bool duplicateFrames(TXshSimpleLevel *sl,
                           const std::set<TFrameId> &frames,
                           const TXsheetCmdContext &ctx);

// Parts of the commands above, not in the history, for other commands.

//! The frame's image becomes a copy of the other's.
DVAPI void duplicateFrameWithoutUndo(TXshSimpleLevel *sl,
                                     const TFrameId &srcFrame,
                                     const TFrameId &targetFrame,
                                     const TXsheetCmdContext &ctx);
DVAPI void removeFramesWithoutUndo(TXshSimpleLevel *sl,
                                   const std::set<TFrameId> &frames,
                                   const TXsheetCmdContext &ctx);
//! Puts images of the image cache (and takes them away from there) in new
//! frames; the ones that have their numbers move on.
DVAPI void insertFramesWithoutUndo(
    TXshSimpleLevel *sl, const std::map<TFrameId, std::string> &images,
    const TXsheetCmdContext &ctx);
//! Moves on the frames that have these numbers.
DVAPI void makeSpaceForFrames(TXshSimpleLevel *sl,
                              const std::set<TFrameId> &framesToInsert,
                              const TXsheetCmdContext &ctx);
//! The cells, in the whole scene, follow the frames' new numbers.
DVAPI void updateXsheet(TXshSimpleLevel *sl,
                        const std::vector<TFrameId> &oldFids,
                        const std::vector<TFrameId> &newFids,
                        const TXsheetCmdContext &ctx);

}  // namespace TDrawingCmd

#endif
