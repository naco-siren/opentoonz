#pragma once

#ifndef TCOLUMNCMD_H
#define TCOLUMNCMD_H

#include "tcommon.h"
#include "toonz/txsheetcmdcontext.h"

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

class StageObjectsDataCore;
class TFx;
class TXsheet;

//! The commands on columns, without Qt (steps 21b, 21c of
//! doc/nexttoonz_core_noqt.md). The clipboard is the interface's: copying
//! gives data, pasting takes it. The interface's ColumnCmd
//! (toonz/columncommand.h) calls these.
namespace TColumnCmd {

//! Inserts as many empty columns as there are indices: before each run of
//! consecutive ones, or after it.
DVAPI void insertEmptyColumns(const std::set<int> &indices,
                              const TXsheetCmdContext &ctx,
                              bool insertAfter = false);

//! Deletes the columns (never the camera's, -1) and, unless \p onlyColumns,
//! the fxs that have no other input; \p indices is emptied.
DVAPI void deleteColumns(std::set<int> &indices, const TXsheetCmdContext &ctx,
                         bool onlyColumns = false, bool withoutUndo = false);

//! The same as a part of another command, which tells the listeners of the
//! sheet and is the one in the history.
DVAPI void removeColumns(std::set<int> &indices, const TXsheetCmdContext &ctx,
                         bool onlyColumns = false);

//! Inserts the data's columns, cloned, at \p indices, which gets the
//! indices of the pasted ones, and registers their levels in the scene.
DVAPI TCmdResult pasteColumns(std::set<int> &indices,
                              const StageObjectsDataCore &data,
                              const TXsheetCmdContext &ctx);

//! Puts the insertion of columns already in the sheet in the history, as if
//! pasted; \p historyText is what the history shows instead of "Paste
//! Column".
DVAPI void addPasteColumnsUndo(const std::set<int> &indices,
                               const TXsheetCmdContext &ctx,
                               const std::wstring &historyText = L"");

//! Moves the columns by \p delta places, not beyond the first one; the
//! current column goes with them.
DVAPI void moveColumns(const std::set<int> &indices, int delta,
                       const TXsheetCmdContext &ctx);
//! The same in two parts, for dragging: the moves as they happen, and the
//! undo of them all at the end (\p indices: where the columns are now).
DVAPI void moveColumnsWithoutUndo(const std::set<int> &indices, int delta,
                                  const TXsheetCmdContext &ctx);
DVAPI void addMoveColumnsUndo(const std::set<int> &indices, int delta,
                              const TXsheetCmdContext &ctx);

//! What can be switched on and off in a column.
enum class Switch {
  Lock,
  Preview,  //!< in the preview and the render
  Camstand  //!< in the viewer; the sound of a sound column
};
enum class SwitchTo { On, Off, Opposite };
enum class SwitchTarget {
  All,
  Selected,
  Current,  //!< the others the other way
  Upper     //!< from the current one on, that one the other way
};

//! Switches the columns that are not empty, the camera's too if the xsheet
//! shows it. Not in the history. \p selected: for Selected. Returns
//! whether there was any.
DVAPI bool switchColumns(Switch what, SwitchTo to, SwitchTarget target,
                         const std::set<int> &selected,
                         const TXsheetCmdContext &ctx);

//! The fxs of the sheet that go with the columns whose fxs are \p columnFxs:
//! the ones whose inputs all lead to them.
DVAPI std::vector<TFx *> getFxsOfColumns(TXsheet *xsh,
                                         const std::set<TFx *> &columnFxs);

//! The parameters whose expressions name one of the columns, or something
//! that is deleted with it ("Col2 Y"), but for those that are deleted too;
//! \p onlyColumns: as for deleteColumns(). Reads all the expressions of the
//! sheet. (The Qt application keeps a register of them instead, for it also
//! changes them: ExpressionReferenceManager.)
DVAPI std::vector<std::wstring> expressionsThatName(
    const std::set<int> &indices, TXsheet *xsh, bool onlyColumns = false);

//! The parameters whose expressions name one of the columns \p renumbered:
//! those numbers will be other columns'. The text of an expression stays, so
//! it means the other one, at the latest when the scene is read again. Not
//! those that are deleted with \p deleted, nor what expressionsThatName() has
//! of them.
DVAPI std::vector<std::wstring> expressionsThatShift(
    const std::set<int> &renumbered, const std::set<int> &deleted,
    TXsheet *xsh);

}  // namespace TColumnCmd

#endif
