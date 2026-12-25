#pragma once

#ifndef TCELLCMD_H
#define TCELLCMD_H

#include "tcommon.h"
#include "toonz/txsheetcmdcontext.h"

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

class TCellDataCore;
class TUndo;
class TXsheet;

//! The commands on a rectangle of cells, without Qt (step 21b of
//! doc/nexttoonz_core_noqt.md): rows r0..r1 of the columns c0..c1, r0 <= r1
//! and c0 <= c1. The clipboard and the selection are the interface's: what
//! is pasted is given, what is cut is copied by the caller, and the ranges
//! a command changes come back in its arguments. The interface's
//! TCellSelection calls these.
namespace TCellCmd {

//! Whether every column that exists is locked.
DVAPI bool areColumnsLocked(TXsheet *xsh, int c0, int c1);

//! Whether the cells can be pasted with the first one at r0, c0: some, into
//! columns of their type, no sub-xsheet into itself.
DVAPI TCmdResult canPasteCells(const TCellDataCore &data, int r0, int c0,
                               const TXsheetCmdContext &ctx);
//! Inserts the cells, with the first one at r0, c0, and registers their
//! levels in the scene; the pasted range comes back.
DVAPI TCmdResult pasteCells(const TCellDataCore &data, int &r0, int &c0,
                            int &r1, int &c1, const TXsheetCmdContext &ctx);

//! Clears the cells or, with \p shift, removes them and moves the ones below
//! up. If the last selected cell is the first of a hold the whole hold goes.
//! Columns left empty are replaced by new ones.
DVAPI bool deleteCells(int r0, int c0, int r1, int c1, bool shift,
                       const TXsheetCmdContext &ctx);
//! Removes the cells and moves the ones below up.
DVAPI bool cutCells(int r0, int c0, int r1, int c1,
                    const TXsheetCmdContext &ctx);
//! Inserts empty cells before row r0.
DVAPI void insertCells(int r0, int c0, int r1, int c1,
                       const TXsheetCmdContext &ctx);

//! The undo of cells that were pasted, and of empty cells that are being
//! inserted, for commands that do more than that.
DVAPI TUndo *newPasteCellsUndo(int r0, int c0, int r1, int c1,
                               const TXsheetCmdContext &ctx);
DVAPI TUndo *newInsertCellsUndo(int r0, int c0, int r1, int c1,
                                const TXsheetCmdContext &ctx);

//! Every cell \p step times.
DVAPI void stepCells(int r0, int c0, int &r1, int c1, int step,
                     const TXsheetCmdContext &ctx);
//! Every cell that differs from the one above it once.
DVAPI void resetStepCells(int r0, int c0, int r1, int c1,
                          const TXsheetCmdContext &ctx);
//! Every drawing held one frame longer, or shorter; r1 changes if the
//! columns all end at the same row.
DVAPI void increaseStepCells(int r0, int c0, int &r1, int c1,
                             const TXsheetCmdContext &ctx);
DVAPI void decreaseStepCells(int r0, int c0, int &r1, int c1,
                             const TXsheetCmdContext &ctx);
//! Every drawing held \p step frames, whatever its hold was, and followed
//! by \p withBlank times as many empty ones (-1: the empty cells there are
//! stay). Skips empty columns and the ones that have no cells. Returns how
//! many rows the longest column takes; -1 if no column has cells.
DVAPI int reframeCells(int r0, int r1, const std::vector<int> &columns,
                       int step, const TXsheetCmdContext &ctx,
                       int withBlank = -1);

}  // namespace TCellCmd

#endif
