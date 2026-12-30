#pragma once

#ifndef TSHEETCMD_H
#define TSHEETCMD_H

#include "tcommon.h"
#include "tgeometry.h"
#include "toonz/txsheetcmdcontext.h"

#undef DVAPI
#undef DVVAR
#ifdef TOONZLIB_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

class TStageObjectId;
class TXshSoundColumn;

//! The commands on the whole sheet, and the ones on it that are neither on a
//! rectangle of cells (TCellCmd), nor on columns (TColumnCmd), nor on
//! keyframes (TKeyframeCmd); without Qt (step 10 of
//! doc/nexttoonz_phase3_canvas.md).
namespace TSheetCmd {

//! Inserts a frame in all the columns: the cells show what the row showed,
//! the keyframes and the tags from it on move.
DVAPI void insertFrame(int row, const TXsheetCmdContext &ctx);
//! Removes the rows from all the columns, with their keyframes and tags.
DVAPI void removeFrames(int r0, int r1, const TXsheetCmdContext &ctx);
//! Whether a cell of these rows is not empty.
DVAPI bool hasCells(int r0, int r1, const TXsheetCmdContext &ctx);

//! The cells show the drawing that comes \p delta after theirs in the level,
//! around its end; an empty one goes with the cell above it.
DVAPI bool changeDrawings(int r0, int c0, int r1, int c1, int delta,
                          const TXsheetCmdContext &ctx);
//! The same, but whole holds, also beyond the last row.
DVAPI bool changeHeldDrawings(int r0, int c0, int r1, int c1, int delta,
                              const TXsheetCmdContext &ctx);

//! Inserts a column of notes, with a name of its own.
DVAPI void newNoteLevel(int col, const TXsheetCmdContext &ctx);

//! Deletes the columns that are empty, unless the user does not want to
//! (TXsheetCmdContext::canDeleteColumns).
DVAPI bool removeEmptyColumns(const TXsheetCmdContext &ctx);

//! Marks the cell; the mark it has already takes it off. No column of
//! cells: false.
DVAPI bool setCellMark(int row, int col, int mark,
                       const TXsheetCmdContext &ctx);

//! The rows that are played and previewed: all if r0 > r1.
struct PlayRange {
  int r0 = 0, r1 = -1, step = 1;
};
DVAPI PlayRange getPlayRange(const TXsheetCmdContext &ctx);
DVAPI void setPlayRange(const PlayRange &range, const TXsheetCmdContext &ctx);
//! The same in two parts, for dragging.
DVAPI void setPlayRangeWithoutUndo(const PlayRange &range,
                                   const TXsheetCmdContext &ctx);
DVAPI void addPlayRangeUndo(const PlayRange &before,
                            const TXsheetCmdContext &ctx);

//! After a drag has changed what of its sound a column plays: the undo.
//! \p before: a copy of the column.
DVAPI void addSoundLevelsUndo(int col, TXshSoundColumn *before,
                              const TXsheetCmdContext &ctx);

// What the movie is, with an undo; the Qt application's dialogs have none.

//! The size of the current camera in pixels, which are as large as they were:
//! what is drawn stays where it is, and the camera shows more or less of it.
DVAPI bool setCameraRes(const TDimension &res, const TXsheetCmdContext &ctx);
//! How many frames a second has, 1 to 100. The sound is at the same time as
//! before, so at other frames.
DVAPI bool setFrameRate(double rate, const TXsheetCmdContext &ctx);

//! Links a column, or the camera, to another, as dragging it there does.
DVAPI bool linkTo(const TStageObjectId &id, const TStageObjectId &parentId,
                  const TXsheetCmdContext &ctx);

//! Another camera is the one the sheet's camera column shows.
DVAPI bool setCameraColumn(int cameraIndex, const TXsheetCmdContext &ctx);

//! Whether what the column draws is the mask of the ones above it; only a
//! column with vectors.
DVAPI bool toggleMask(int col, const TXsheetCmdContext &ctx);

//! Whether the object repeats its keyframes.
DVAPI void toggleCycle(const TStageObjectId &id, const TXsheetCmdContext &ctx);

}  // namespace TSheetCmd

#endif
