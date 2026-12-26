#pragma once

#ifndef TSUBSHEETCMD_H
#define TSUBSHEETCMD_H

#include "tcommon.h"
#include "toonz/txsheetcmdcontext.h"
#include "toonz/tstageobjectid.h"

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

class TFx;

//! The commands on sub-xsheets, without Qt (step 10 of
//! doc/nexttoonz_phase3_canvas.md). What the user is asked before collapsing
//! and exploding (parents? expressions that refer to what moves?) is the
//! interface's, and the answers are arguments.
namespace TSubsheetCmd {

//! Opens the sub-xsheet that the first of these cells has that has one, the
//! first column's rows first, at the frame that the cell shows.
DVAPI TCmdResult open(int r0, int c0, int r1, int c1,
                      const TXsheetCmdContext &ctx);
//! The one of the first of these columns that has one, at the current frame
//! if there is one there.
DVAPI TCmdResult open(const std::set<int> &columns,
                      const TXsheetCmdContext &ctx);
//! Goes back up this many sheets, at most to the scene's.
DVAPI bool close(int levels, const TXsheetCmdContext &ctx);

//! Whether these columns hang on pegbars or cameras, so that there is
//! something to ask before they are collapsed.
DVAPI bool hasPegbars(const std::set<int> &columns,
                      const TXsheetCmdContext &ctx);

//! Puts the columns in a new sub-xsheet, whose column takes the first one's
//! place. \p withParents: with the pegbars and cameras they hang on.
DVAPI bool collapseColumns(const std::set<int> &columns, bool withParents,
                           const TXsheetCmdContext &ctx);
//! The same with the stage objects, columns and others.
DVAPI bool collapseObjects(const std::vector<TStageObjectId> &objects,
                           const TXsheetCmdContext &ctx);
//! The same with the fxs, columns and others.
DVAPI bool collapseFxs(const std::vector<TFx *> &fxs, bool withParents,
                       const TXsheetCmdContext &ctx);
//! The columns among the fxs, and the others that are collapsed with them.
DVAPI void getColumnsAndFxs(const std::vector<TFx *> &fxs,
                            std::set<int> &columns, std::set<TFx *> &others);

//! Puts the columns of the sub-xsheet that the cell has in its column's
//! place or, if that has other levels too, after it.
DVAPI bool explode(int row, int col, bool withParents,
                   const TXsheetCmdContext &ctx);
//! Whether explode() removes the column.
DVAPI bool doesExplodeRemoveColumn(int row, int col,
                                   const TXsheetCmdContext &ctx);

//! Whether a column has cells of one sub-xsheet and nothing else.
DVAPI bool isSubsheetColumn(int col, const TXsheetCmdContext &ctx);
//! The column shows the sub-xsheet's frames from the first one to the last.
DVAPI bool resequence(int col, const TXsheetCmdContext &ctx);
//! Inserts a copy of the sub-xsheet after its column; \p withLevels: with
//! copies of its levels and of the sub-xsheets in it.
DVAPI bool clone(int col, bool withLevels, const TXsheetCmdContext &ctx);

}  // namespace TSubsheetCmd

#endif
