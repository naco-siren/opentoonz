#pragma once

#ifndef TLEVELCMD_H
#define TLEVELCMD_H

#include "tcommon.h"
#include "toonz/txsheetcmdcontext.h"

#include <set>

#undef DVAPI
#undef DVVAR
#ifdef TOONZLIB_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

class ToonzScene;
class TXshColumn;
class TXshLevel;

//! The commands on the scene's levels, without Qt (steps 21b, 21d of
//! doc/nexttoonz_core_noqt.md). The interface's LevelCmd
//! (toonz/levelcommand.h) calls these.
namespace TLevelCmd {

//! Adds the levels the column uses, the ones of its sub-xsheets included.
DVAPI void getUsedLevels(TXshColumn *column, std::set<TXshLevel *> &levels);

//! Registers in the scene the levels that are not there yet (they come from
//! pasted cells), under another name if theirs is taken by another level; a
//! level of that other name that no sheet uses is removed instead, if the
//! preference says so.
DVAPI void addMissingLevelsToCast(std::set<TXshLevel *> levels,
                                  const TXsheetCmdContext &ctx);

//! Removes the levels no sheet uses.
DVAPI TCmdResult removeUnusedLevelsFromCast(const TXsheetCmdContext &ctx);

//! Removes the level from the scene (null: the current one) unless a sheet
//! uses it.
DVAPI TCmdResult removeLevelFromCast(TXshLevel *level, ToonzScene *scene,
                                     const TXsheetCmdContext &ctx);

}  // namespace TLevelCmd

#endif
