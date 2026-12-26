#pragma once

#ifndef TCELLCMD_H
#define TCELLCMD_H

#include "tcommon.h"
#include "toonz/txsheetcmdcontext.h"
#include "toonz/txshcell.h"
#include "toonz/txshlevel.h"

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

class TCellDataCore;
class TUndo;
class TXshLevel;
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

//! The cells in the opposite order; there and back; one row up (the first
//! one goes to the end) or down; in an order made from the seed.
DVAPI void reverseCells(int r0, int c0, int r1, int c1,
                        const TXsheetCmdContext &ctx);
DVAPI void swingCells(int r0, int c0, int r1, int c1,
                      const TXsheetCmdContext &ctx);
DVAPI void rollCells(int r0, int c0, int r1, int c1, bool up,
                     const TXsheetCmdContext &ctx);
DVAPI void shuffleCells(int r0, int c0, int r1, int c1, unsigned int seed,
                        const TXsheetCmdContext &ctx);

//! Every drawing is held until the frame of the next one's number.
DVAPI TCmdResult autoexposeCells(int r0, int c0, int r1, int c1,
                                 const TXsheetCmdContext &ctx);

//! Only one cell in \p each stays; r1 changes.
DVAPI void eachCells(int r0, int c0, int &r1, int c1, int each,
                     const TXsheetCmdContext &ctx);

//! Puts the cells in place of the ones that are there, from r0, c0 on, where
//! they are not empty, and registers their levels in the scene; the pasted
//! range comes back. The given one is selected again by undoing.
DVAPI TCmdResult overwriteCells(const TCellDataCore &data, int &r0, int &c0,
                                int &r1, int &c1, const TXsheetCmdContext &ctx);

//! The same with the frame numbers only: the levels stay.
DVAPI TCmdResult pasteNumbers(const TCellDataCore &data, int &r0, int &c0,
                              int &r1, int &c1, const TXsheetCmdContext &ctx);

//! All the cells become this one, or the ones of each column its own. False
//! if they are that already.
DVAPI bool renameCells(int r0, int c0, int r1, int c1,
                       const std::vector<TXshCell> &cells,
                       const TXsheetCmdContext &ctx);

//! Empty cells hold the drawing above them, also the ones between it and the
//! range.
DVAPI void fillEmptyCells(int r0, int c0, int r1, int c1,
                          const TXsheetCmdContext &ctx);

//! The drawings in the cells get the numbers of the rows they begin at, in
//! their levels too.
DVAPI void renumberDrawings(int r0, int c0, int r1, int c1,
                            const TXsheetCmdContext &ctx);

//! The cells show the same drawings of another level.
DVAPI bool replaceLevel(int r0, int c0, int r1, int c1, TXshLevel *level,
                        const TXsheetCmdContext &ctx);

//! Writes the text in the cells of a column of notes. A cell whose text is
//! the one of the cell above, or for which \p text is empty, goes on with
//! that one.
DVAPI bool renameNotes(int r0, int r1, int col, const std::wstring &text,
                       const TXsheetCmdContext &ctx);

//! Makes the rows of these columns \p rows long, showing the same drawings
//! faster or slower. The selected columns, if cells are selected (c0 > c1:
//! none), stay so with the new rows, also by undoing and redoing.
DVAPI bool timeStretch(int r0, int c0, int r1, int c1, int rows, int selectedC0,
                       int selectedC1, const TXsheetCmdContext &ctx);

//! Inserts the cells again and again below, up to row \p upTo.
DVAPI bool repeatCells(int r0, int c0, int r1, int c1, int upTo,
                       const TXsheetCmdContext &ctx);

//! What autoInputNumbers() writes: the levels' frames from one number to
//! another (backwards if \p to is less), every \p increment th number or, if
//! that is 0, the frames that there are; each held \p step cells and followed
//! by \p interval empty ones; all of it \p repeat times.
struct AutoInput {
  int from = 1, to = 1, increment = 0;
  int interval = 0, step = 1, repeat = 1;
};

//! Writes them in the columns, each with its level: over the cells from r0
//! to r1 at most (r1 = -1: as many as it takes), or inserted at r0. Returns
//! how many rows that is; 0 if there is nothing to write.
DVAPI int autoInputNumbers(const AutoInput &input,
                           const std::vector<int> &columns,
                           const std::vector<TXshLevelP> &levels, int r0,
                           int r1, bool overwrite,
                           const TXsheetCmdContext &ctx);

}  // namespace TCellCmd

#endif
