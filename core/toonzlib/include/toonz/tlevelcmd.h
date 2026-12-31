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

class ToonzScene;
class TXshColumn;
class TXshLevel;
class TXshSimpleLevel;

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

//! One of a single empty frame, as the New Level dialog has it when it opens:
//! the next letter that is free for its name, in the folder for levels of
//! that type, of the size that the preferences say.
DVAPI TNewLevel getDefaultNewLevel(int type, const TXsheetCmdContext &ctx);

//! Whether the level can be made, and if not why not (nameTaken: because
//! there is one of that name).
DVAPI TCmdResult checkNewLevel(const TNewLevel &params,
                               const TXsheetCmdContext &ctx,
                               bool &nameTaken);

//! Whether createLevel() puts it in a new column, after the current one: the
//! columns after that get other numbers.
DVAPI bool needsNewColumn(const TNewLevel &params,
                          const TXsheetCmdContext &ctx);

//! Creates the level with empty frames, saves it if it is a raster one, and
//! puts it in the current column from the current frame on, or in a new column
//! after that one if there is something there. Creates the folder if needed.
DVAPI TCmdResult createLevel(const TNewLevel &params,
                             const TXsheetCmdContext &ctx);

//! Where the level is going to be saved, as the scene writes it.
DVAPI TFilePath getNewLevelPath(const TNewLevel &params, ToonzScene *scene);

//! How the frames of a level that was loaded go into the cells: each in one,
//! or, if all of from, to, step, inc and count are given (0: automatic), as
//! the Load Level dialog says.
struct TLevelExposure {
  std::vector<TFrameId> fids;  //!< the frames, if there is no file yet
  TFrameId from, to;
  int step = -1, inc = -1, count = -1;
  bool isFileThere = true;
};

//! Whether the column can take \p count cells of a level from \p row on (type:
//! PLI_XSHLEVEL, ...) without another column: it is of that kind, not locked,
//! and they are empty.
DVAPI bool hasRoom(int row, int col, int count, int levelType,
                   const TXsheetCmdContext &ctx);

//! Before \p count cells from \p row on are inserted for a level (type:
//! PLI_XSHLEVEL, ...): takes that many empty ones away from the column, so
//! that what comes after them stays where it is. If there is something in
//! them, or the column is of another kind, or locked, makes a new column
//! after it, the current one then, and returns true.
DVAPI bool makeRoom(int row, int &col, int count, int levelType,
                    const TXsheetCmdContext &ctx);

//! Puts a level that is in the scene into the cells, from \p row on, in the
//! column or a new one after it (\p col then). One step of undo; if the level
//! \p isNew in the scene, it goes from there too, and comes back to \p folder
//! of the scene cast. The sheet's listeners are not told: several levels may
//! be loaded at once.
DVAPI void placeLoadedLevel(TXshLevel *level, bool isNew,
                            const TFilePath &folder, int row, int &col,
                            const TLevelExposure &how,
                            const TXsheetCmdContext &ctx);

//! The step of undo alone, for cells that are there already; without any
//! (count 0) it is for a level that was only added to the scene.
DVAPI void addLoadedLevelUndo(TXshLevel *level, bool isNew,
                              const TFilePath &folder, int row, int col,
                              int count, bool isColumnNew,
                              const TXsheetCmdContext &ctx);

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

//! A level that some cells show, and what becomes of it.
struct TLevelClone {
  TXshSimpleLevel *level = nullptr;
  std::set<TFrameId> frames;            //!< the ones the cells show
  TFilePath path;                       //!< the clone's, decoded
  TXshSimpleLevel *existing = nullptr;  //!< takes the clone's place
};

//! The levels these cells show, each with a path for its clone, which may be
//! taken: the interface asks the user, and changes path or existing.
DVAPI std::vector<TLevelClone> getLevelsToClone(int r0, int c0, int r1, int c1,
                                                const TXsheetCmdContext &ctx);

//! Puts, in as many columns after the cells, the same cells with the clones
//! in place of their levels. False: there was nothing to clone.
DVAPI bool cloneLevels(int r0, int c0, int r1, int c1,
                       const std::vector<TLevelClone> &clones,
                       const TXsheetCmdContext &ctx);

}  // namespace TLevelCmd

#endif
