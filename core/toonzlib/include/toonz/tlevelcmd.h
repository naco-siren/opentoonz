#pragma once

#ifndef TLEVELCMD_H
#define TLEVELCMD_H

#include "tcommon.h"
#include "toonz/txsheetcmdcontext.h"

// TnzCore includes
#include "tfilepath.h"
#include "tgeometry.h"
#include "timage.h"

#include <set>
#include <string>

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

//! What a new level is made from.
struct TNewLevel {
  int type = 0;           //!< PLI_, TZP_, OVL_, TZI_ or META_XSHLEVEL
  std::wstring name;      //!< without spaces around it
  int from = 1, to = 1;   //!< its frames
  int inc  = 1;           //!< from one frame to the next
  int step = 1;           //!< how many cells each frame gets
  TFilePath folder;       //!< where it is saved, as the scene writes it
  TDimension resolution;  //!< of raster frames
  double dpi = 0;         //!< of raster frames
  std::string format;     //!< "png", ...: of OVL_, TZI_XSHLEVEL
  TImageP firstImage;     //!< the first frame, if it is not to be empty
};

//! Whether the level can be made, and if not why not (nameTaken: because
//! there is one of that name).
DVAPI TCmdResult checkNewLevel(const TNewLevel &params,
                               const TXsheetCmdContext &ctx,
                               bool &nameTaken);

//! Creates the level with empty frames, saves it if it is a raster one, and
//! puts it in the current column from the current frame on, or in a new column
//! after that one if there is something there. Creates the folder if needed.
DVAPI TCmdResult createLevel(const TNewLevel &params,
                             const TXsheetCmdContext &ctx);

//! Where the level is going to be saved, as the scene writes it.
DVAPI TFilePath getNewLevelPath(const TNewLevel &params, ToonzScene *scene);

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
