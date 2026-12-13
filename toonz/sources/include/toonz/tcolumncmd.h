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

//! Inserts the data's columns, cloned, at \p indices, which gets the
//! indices of the pasted ones.
DVAPI TCmdResult pasteColumns(std::set<int> &indices,
                              const StageObjectsDataCore &data,
                              const TXsheetCmdContext &ctx);

//! Puts the insertion of columns already in the sheet in the history, as if
//! pasted; \p historyText is what the history shows instead of "Paste
//! Column".
DVAPI void addPasteColumnsUndo(const std::set<int> &indices,
                               const TXsheetCmdContext &ctx,
                               const std::wstring &historyText = L"");

//! The fxs of the sheet that go with the columns whose fxs are \p columnFxs:
//! the ones whose inputs all lead to them.
DVAPI std::vector<TFx *> getFxsOfColumns(TXsheet *xsh,
                                         const std::set<TFx *> &columnFxs);

}  // namespace TColumnCmd

#endif
