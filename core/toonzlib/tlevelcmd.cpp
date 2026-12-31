

#include "toonz/tlevelcmd.h"

// TnzLib includes
#include "toonz/childstack.h"
#include "toonz/levelproperties.h"
#include "toonz/levelset.h"
#include "toonz/namebuilder.h"
#include "toonz/preferences.h"
#include "toonz/sceneproperties.h"
#include "toonz/preferencesitemids.h"
#include "toonz/tcamera.h"
#include "toonz/tcolumnhandlecore.h"
#include "toonz/tframehandlecore.h"
#include "toonz/toonzscene.h"
#include "toonz/tscenehandlecore.h"
#include "toonz/txsheet.h"
#include "toonz/tstageobjecttree.h"
#include "toonz/txsheethandlecore.h"
#include "toonz/txshlevelhandlecore.h"
#include "toonz/txshsoundlevel.h"
#include "toonz/txshcell.h"
#include "toonz/txshchildlevel.h"
#include "toonz/txshcolumn.h"
#include "toonz/txshleveltypes.h"
#include "toonz/txshsimplelevel.h"
#include "toonz/hook.h"
#include "imagebuilders.h"

// TnzCore includes
#include "historytypes.h"
#include "tconvert.h"
#include "tmessage.h"
#include "tmetaimage.h"
#include "trasterimage.h"
#include "tsystem.h"
#include "ttoonzimage.h"
#include "ttranslatabletext.h"
#include "tundo.h"
#include "tvectorimage.h"

#include <algorithm>
#include <map>
#include <memory>
#include <set>
#include <utility>
#include <vector>

namespace {

//=============================================================================
//  DeleteLevelUndo
//-----------------------------------------------------------------------------

class DeleteLevelUndo final : public TUndo {
  TXshLevelP m_xl;
  TXsheetCmdContext m_ctx;

public:
  DeleteLevelUndo(TXshLevel *xl, const TXsheetCmdContext &ctx)
      : m_xl(xl), m_ctx(ctx) {}

  void undo() const override {
    m_ctx.scene->getScene()->getLevelSet()->insertLevel(m_xl.getPointer());
    m_ctx.scene->notifyCastChange();
  }
  void redo() const override {
    m_ctx.scene->getScene()->getLevelSet()->removeLevel(m_xl.getPointer());
    m_ctx.scene->notifyCastChange();
  }

  int getSize() const override { return sizeof *this + 100; }

  std::wstring getHistoryString() override {
    return withArgs(
        uiText("QObject", QT_TRANSLATE_NOOP("QObject", "Delete Level  : %1")),
        {m_xl->getName()});
  }
};

//=============================================================================
//  AddLevelToCastUndo
//-----------------------------------------------------------------------------

class AddLevelToCastUndo final : public TUndo {
  TXshLevelP m_xl;
  std::wstring m_newName, m_oldName;
  TXsheetCmdContext m_ctx;

public:
  AddLevelToCastUndo(TXshLevel *xl, const TXsheetCmdContext &ctx,
                     const std::wstring &newName = L"",
                     const std::wstring &oldName = L"")
      : m_xl(xl), m_newName(newName), m_oldName(oldName), m_ctx(ctx) {}

  void undo() const override {
    m_ctx.scene->getScene()->getLevelSet()->removeLevel(m_xl.getPointer());
    if (m_oldName != L"") m_xl->setName(m_oldName);
    if (m_isLastInBlock) m_ctx.scene->notifyCastChange();
  }
  void redo() const override {
    if (m_newName != L"") m_xl->setName(m_newName);
    m_ctx.scene->getScene()->getLevelSet()->insertLevel(m_xl.getPointer());
    if (m_isLastInRedoBlock) m_ctx.scene->notifyCastChange();
  }

  int getSize() const override { return sizeof *this + 100; }

  std::wstring getHistoryString() override {
    return withArgs(uiText("QObject", QT_TRANSLATE_NOOP(
                                          "QObject", "Add Level to Scene Cast : %1")),
                    {m_xl->getName()});
  }
};

//=============================================================================
//  CreateLevelUndo
//-----------------------------------------------------------------------------

class CreateLevelUndo final : public TUndo {
  TXsheetCmdContext m_ctx;
  int m_row;
  int m_column;
  int m_frameCount;
  int m_oldLevelCount;
  int m_step;
  TXshSimpleLevelP m_sl;
  bool m_areColumnsShifted;

public:
  CreateLevelUndo(int row, int column, int frameCount, int step,
                  bool areColumnsShifted, const TXsheetCmdContext &ctx)
      : m_ctx(ctx)
      , m_row(row)
      , m_column(column)
      , m_frameCount(frameCount)
      , m_oldLevelCount(ctx.scene->getScene()->getLevelSet()->getLevelCount())
      , m_step(step)
      , m_areColumnsShifted(areColumnsShifted) {}

  void setLevel(TXshSimpleLevel *sl) { m_sl = sl; }

  void undo() const override {
    ToonzScene *scene = m_ctx.scene->getScene();
    TXsheet *xsh      = scene->getXsheet();

    if (m_areColumnsShifted)
      xsh->removeColumn(m_column);
    else if (m_frameCount > 0)
      xsh->removeCells(m_row, m_column, m_frameCount);

    if (TLevelSet *levelSet = scene->getLevelSet()) {
      int m = levelSet->getLevelCount();
      while (m > 0 && m > m_oldLevelCount) {
        --m;
        if (TXshLevel *level = levelSet->getLevel(m))
          levelSet->removeLevel(level);
      }
    }
    notify();
  }

  void redo() const override {
    if (!m_sl) return;

    ToonzScene *scene = m_ctx.scene->getScene();
    scene->getLevelSet()->insertLevel(m_sl.getPointer());

    TXsheet *xsh = scene->getXsheet();
    if (m_areColumnsShifted) xsh->insertColumn(m_column);

    std::vector<TFrameId> fids;
    m_sl->getFids(fids);

    int i = m_row;
    int f = 0;
    while (i < m_frameCount + m_row) {
      TFrameId fid = !fids.empty() ? fids[f] : TFrameId(i);
      TXshCell cell(m_sl.getPointer(), fid);
      f++;
      xsh->setCell(i, m_column, cell);
      int temp = i++;
      while (i < m_step + temp) xsh->setCell(i++, m_column, cell);
    }
    notify();
  }

  void notify() const {
    m_ctx.scene->notifySceneChanged();
    m_ctx.scene->notifyCastChange();
    m_ctx.xsheet->notifyXsheetChanged();
  }

  int getSize() const override { return sizeof *this; }

  std::wstring getHistoryString() override {
    return withArgs(
        uiText("QObject", QT_TRANSLATE_NOOP(
                              "QObject", "Create Level %1 at Column %2")),
        {m_sl->getName(), std::to_wstring(m_column + 1)});
  }
};

//=============================================================================
//  LoadLevelUndo
//-----------------------------------------------------------------------------

class LoadLevelUndo final : public TUndo {
  TXsheetCmdContext m_ctx;
  TXshLevelP m_level;
  bool m_isNew;
  TFilePath m_folder;
  int m_row, m_col;
  bool m_isColumnNew;
  std::vector<TXshCell> m_cells;

public:
  LoadLevelUndo(TXshLevel *level, bool isNew, const TFilePath &folder, int row,
                int col, int count, bool isColumnNew,
                const TXsheetCmdContext &ctx)
      : m_ctx(ctx)
      , m_level(level)
      , m_isNew(isNew)
      , m_folder(folder)
      , m_row(row)
      , m_col(col)
      , m_isColumnNew(isColumnNew)
      , m_cells(std::max(count, 0)) {
    if (!m_cells.empty())
      ctx.scene->getScene()->getXsheet()->getCells(row, col, count,
                                                   &m_cells[0]);
  }

  void undo() const override {
    ToonzScene *scene = m_ctx.scene->getScene();
    if (m_isNew) scene->getLevelSet()->removeLevel(m_level.getPointer());
    TXsheet *xsh    = scene->getXsheet();
    const int count = (int)m_cells.size();
    if (m_isColumnNew)
      xsh->removeColumn(m_col);
    else if (count > 0) {
      xsh->removeCells(m_row, m_col, count);
      xsh->insertCells(m_row, m_col, count);  // empty ones
      // Remove sound or palette column if it is empty.
      TXshColumn *column = xsh->getColumn(m_col);
      if (column && column->isEmpty() &&
          column->getColumnType() != TXshColumn::eLevelType) {
        TStageObjectTree *tree = xsh->getStageObjectTree();
        const int last         = tree->getStageObjectCount();
        tree->getStageObject(TStageObjectId::ColumnId(last), true);
        tree->swapColumns(m_col, last);
        xsh->removeColumn(m_col);
        xsh->insertColumn(m_col);
        tree->swapColumns(last, m_col);
      }
    }
    notify();
    if (m_ctx.level && m_ctx.frame->isEditingLevel() &&
        m_ctx.level->getLevel() == m_level.getPointer())
      m_ctx.level->setLevel(nullptr);
    m_ctx.scene->notifyCastChange();
  }

  void redo() const override {
    ToonzScene *scene = m_ctx.scene->getScene();
    if (m_isNew) {
      TLevelSet *levels = scene->getLevelSet();
      levels->insertLevel(m_level.getPointer());
      if (m_folder != TFilePath()) {
        std::vector<TFilePath> folders;
        levels->listFolders(folders, m_folder.getParentDir());
        if (std::find(folders.begin(), folders.end(), m_folder) !=
            folders.end())
          levels->moveLevelToFolder(m_folder, m_level.getPointer());
      }
    }
    TXsheet *xsh    = scene->getXsheet();
    const int count = (int)m_cells.size();
    if (m_isColumnNew) xsh->insertColumn(m_col);
    if (count > 0) {
      xsh->removeCells(m_row, m_col, count);
      xsh->insertCells(m_row, m_col, count);
      xsh->setCells(m_row, m_col, count, &m_cells[0]);
    }
    notify();
    if (m_ctx.level && m_ctx.frame->isEditingLevel() &&
        !m_ctx.level->getLevel())
      m_ctx.level->setLevel(m_level.getPointer());
    m_ctx.scene->notifyCastChange();
  }

  void notify() const {
    if (m_level->getSoundLevel()) m_ctx.xsheet->notifyXsheetSoundChanged();
    m_ctx.xsheet->notifyXsheetChanged();
  }

  int getSize() const override {
    return sizeof(*this) + sizeof(TXshCell) * m_cells.size() +
           sizeof(TXshLevel);
  }

  std::wstring getHistoryString() override {
    return withArgs(
        uiText("QObject", QT_TRANSLATE_NOOP("QObject", "Load Level  %1")),
        {m_level->getName()});
  }
};

//-----------------------------------------------------------------------------

void reportUnusedLevelRemoved(const std::wstring &levelName) {
  reportInfo(
      TTranslatableText(
          "QObject",
          QT_TRANSLATE_NOOP("QObject",
                            "Removed unused level %1 from the scene cast. "
                            "(This behavior can be disabled in Preferences.)")),
      {messageArg(toUtf8AsQString(levelName))});
}

}  // namespace

//=============================================================================

TFilePath TLevelCmd::getNewLevelPath(const TNewLevel &params,
                                     ToonzScene *scene) {
  TFilePath fp = scene->getDefaultLevelPath(params.type, params.name)
                     .withParentDir(params.folder);
  if (params.type == OVL_XSHLEVEL || params.type == TZI_XSHLEVEL)
    fp = fp.withType(params.format);
  return fp;
}

//-----------------------------------------------------------------------------

// LevelCreatePopup::update(), nextName() and apply()
TLevelCmd::TNewLevel TLevelCmd::getDefaultNewLevel(
    int type, const TXsheetCmdContext &ctx) {
  ToonzScene *scene       = ctx.scene->getScene();
  const Preferences *pref = Preferences::instance();
  TNewLevel level;
  level.type   = type;
  level.folder = scene->getDefaultLevelPath(type).getParentDir();
  level.format = ::to_string(pref->getStringValueW(DefRasterFormat));

  TDimensionD size(pref->getDefLevelWidth(), pref->getDefLevelHeight());
  level.dpi = pref->getDefLevelDpi();
  if (pref->isNewLevelSizeToCameraSizeEnabled()) {
    const TCamera *camera = scene->getCurrentCamera();
    size                  = camera->getSize();
    level.dpi             = camera->getDpi().x;
  }
  level.resolution = TDimension(std::max(tround(size.lx * level.dpi), 1),
                                std::max(tround(size.ly * level.dpi), 1));

  const std::unique_ptr<NameBuilder> names(NameBuilder::getBuilder(L""));
  bool isTaken;
  do {
    level.name = names->getNext();
    checkNewLevel(level, ctx, isTaken);
  } while (isTaken);
  return level;
}

//-----------------------------------------------------------------------------

TCmdResult TLevelCmd::checkNewLevel(const TNewLevel &params,
                                    const TXsheetCmdContext &ctx,
                                    bool &nameTaken) {
  nameTaken = false;
  if (params.name.empty())
    return TCmdResult::failed(uiText(
        "LevelCreatePopup",
        QT_TRANSLATE_NOOP(
            "LevelCreatePopup",
            "No level name specified: please choose a valid level name")));
  if (params.from > params.to)
    return TCmdResult::failed(
        uiText("LevelCreatePopup",
               QT_TRANSLATE_NOOP("LevelCreatePopup", "Invalid frame range")));
  if (params.inc <= 0)
    return TCmdResult::failed(uiText(
        "LevelCreatePopup",
        QT_TRANSLATE_NOOP("LevelCreatePopup", "Invalid increment value")));
  if (params.step <= 0)
    return TCmdResult::failed(
        uiText("LevelCreatePopup",
               QT_TRANSLATE_NOOP("LevelCreatePopup", "Invalid step value")));

  // A level of that name that no sheet uses does not count if the preference
  // has such levels removed.
  ToonzScene *scene   = ctx.scene->getScene();
  TXshLevel *existing = scene->getLevelSet()->getLevel(params.name);
  nameTaken =
      (existing &&
       (!Preferences::instance()->isAutoRemoveUnusedLevelsEnabled() ||
        scene->getChildStack()->getTopXsheet()->isLevelUsed(existing))) ||
      TSystem::doesExistFileOrLevel(
          scene->decodeFilePath(getNewLevelPath(params, scene)));
  if (nameTaken)
    return TCmdResult::failed(uiText(
        "LevelCreatePopup",
        QT_TRANSLATE_NOOP("LevelCreatePopup",
                          "The level name specified is already used: please "
                          "choose a different level name")));
  return TCmdResult::ok();
}

//-----------------------------------------------------------------------------

bool TLevelCmd::needsNewColumn(const TNewLevel &params,
                               const TXsheetCmdContext &ctx) {
  TXsheet *xsh  = ctx.scene->getScene()->getXsheet();
  const int row = ctx.frame->getFrame();
  const int col = ctx.column->getColumnIndex();
  const int numFrames =
      params.step * (((params.to - params.from) / params.inc) + 1);

  bool validColumn = true;
  if (TXshColumn *column = xsh->getColumn(col))
    // (nothing can be put into a locked one)
    validColumn = column->getColumnType() == TXshColumn::eLevelType &&
                  !column->isLocked();

  // Check if the cells where we want to place the level are empty
  bool isInRange = col >= 0 && validColumn;
  for (int r = row; isInRange && r < row + numFrames; ++r)
    isInRange = xsh->getCell(r, col).isEmpty();
  return !isInRange;
}

//-----------------------------------------------------------------------------

TCmdResult TLevelCmd::createLevel(const TNewLevel &params,
                                  const TXsheetCmdContext &ctx) {
  bool nameTaken;
  if (TCmdResult check = checkNewLevel(params, ctx, nameTaken); !check)
    return check;

  ToonzScene *scene = ctx.scene->getScene();
  TXsheet *xsh      = scene->getXsheet();
  int row           = ctx.frame->getFrame();
  int col           = ctx.column->getColumnIndex();

  const TFilePath folder = scene->decodeFilePath(params.folder);
  if (!TFileStatus(folder).doesExist()) {
    try {
      TSystem::mkDir(folder);
    } catch (...) {
      return TCmdResult::failed(withArgs(
          uiText("LevelCreatePopup",
                 QT_TRANSLATE_NOOP("LevelCreatePopup", "Unable to create %1")),
          {folder.getWideString()}));
    }
  }

  const TFilePath fp  = getNewLevelPath(params, scene);
  const int numFrames =
      params.step * (((params.to - params.from) / params.inc) + 1);

  TUndoManager::manager()->beginBlock();

  // only if it is unused and the preference has it removed (checkNewLevel)
  if (TXshLevel *existing = scene->getLevelSet()->getLevel(params.name)) {
    removeLevelFromCast(existing, scene, ctx);
    reportUnusedLevelRemoved(params.name);
  }

  const bool isInRange = !needsNewColumn(params, ctx);

  // If the range is occupied by another level, shift the column one to the
  // right
  if (!isInRange) {
    col += 1;
    ctx.column->setColumnIndex(col);
    xsh->insertColumn(col);
  }

  CreateLevelUndo *undo =
      new CreateLevelUndo(row, col, numFrames, params.step, !isInRange, ctx);
  TUndoManager::manager()->add(undo);

  TXshSimpleLevel *sl =
      scene->createNewLevel(params.type, params.name, TDimension(), 0, fp)
          ->getSimpleLevel();
  assert(sl);
  sl->setPath(fp, true);

  const double dpi = params.dpi;
  const bool raster =
      params.type == TZP_XSHLEVEL || params.type == OVL_XSHLEVEL;
  if (raster) {
    sl->getProperties()->setDpiPolicy(LevelProperties::DP_ImageDpi);
    sl->getProperties()->setDpi(dpi);
    sl->getProperties()->setImageDpi(TPointD(dpi, dpi));
    sl->getProperties()->setImageRes(params.resolution);
  }

  for (int i = params.from; i <= params.to; i += params.inc) {
    TFrameId fid(i);
    if (i == params.from && params.firstImage)
      sl->setFrame(fid, params.firstImage);
    else if (params.type == PLI_XSHLEVEL)
      sl->setFrame(fid, new TVectorImage());
    else if (params.type == META_XSHLEVEL)
      sl->setFrame(fid, new TMetaImage());
    else if (params.type == TZP_XSHLEVEL) {
      TRasterCM32P ras(params.resolution);
      ras->fill(TPixelCM32());
      TToonzImageP ti(ras, TRect());
      ti->setDpi(dpi, dpi);
      sl->setFrame(fid, ti);
      ti->setSavebox(ras->getBounds());

      // This update should be called at least once, or it won't be rendered
      // Almost every level tool will call ToolUtils::updateSavebox() to update
      // But since fill tool tends to not update the savebox, we call it here
      TImageInfo *info = sl->getFrameInfo(fid, true);
      ImageBuilder::setImageInfo(*info, ti.getPointer());
    } else if (params.type == OVL_XSHLEVEL) {
      TRaster32P ras(params.resolution);
      ras->clear();
      TRasterImageP ri(ras);
      ri->setDpi(dpi, dpi);
      // Modify frameId to have the same frame format as existing frames
      sl->formatFId(fid, scene->getProperties()->formatTemplateFIdForInput());
      sl->setFrame(fid, ri);
    }

    TXshCell cell(sl, fid);
    for (int j = 0; j < params.step; ++j) xsh->setCell(row++, col, cell);
  }

  if (raster) sl->save(fp);

  undo->setLevel(sl);
  TUndoManager::manager()->endBlock();
  undo->notify();
  return TCmdResult::ok();
}

//-----------------------------------------------------------------------------

bool TLevelCmd::hasRoom(int row, int col, int count, int levelType,
                        const TXsheetCmdContext &ctx) {
  if (col < 0) return false;
  TXsheet *xsh       = ctx.scene->getScene()->getXsheet();
  TXshColumn *column = xsh->getColumn(col);
  if (!column) return true;
  bool isRoom =
      !column->isLocked() &&
      (column->isEmpty() ||
       column->getColumnType() == TXshColumn::toColumnType(levelType));
  for (int r = row; isRoom && r < row + count; ++r)
    isRoom = xsh->getCell(r, col).isEmpty();
  return isRoom;
}

//-----------------------------------------------------------------------------

bool TLevelCmd::makeRoom(int row, int &col, int count, int levelType,
                         const TXsheetCmdContext &ctx) {
  TXsheet *xsh = ctx.scene->getScene()->getXsheet();
  if (hasRoom(row, col, count, levelType, ctx)) {
    if (xsh->getColumn(col)) xsh->removeCells(row, col, count);
    return false;
  }
  ++col;
  ctx.column->setColumnIndex(col);
  xsh->insertColumn(col);
  return true;
}

//-----------------------------------------------------------------------------

void TLevelCmd::placeLoadedLevel(TXshLevel *level, bool isNew,
                                 const TFilePath &folder, int row, int &col,
                                 const TLevelExposure &how,
                                 const TXsheetCmdContext &ctx) {
  // how many cells TXsheet::exposeLevel() is going to insert
  std::vector<TFrameId> fids = how.fids;
  if (how.isFileThere) {
    fids.clear();
    level->getFids(fids);
  }
  const bool isEachOnce = how.count < 0 || how.from < 0 || how.to < 0 ||
                          how.step < 0 || how.inc < 0;
  const int count = isEachOnce ? std::max((int)fids.size(), 1) : how.count;

  const bool isColumnNew = makeRoom(row, col, count, level->getType(), ctx);
  ctx.scene->getScene()->getXsheet()->exposeLevel(
      row, col, level, fids, how.from, how.to, how.step, how.inc, how.count,
      how.isFileThere);
  addLoadedLevelUndo(level, isNew, folder, row, col, count, isColumnNew, ctx);
}

//-----------------------------------------------------------------------------

void TLevelCmd::addLoadedLevelUndo(TXshLevel *level, bool isNew,
                                   const TFilePath &folder, int row, int col,
                                   int count, bool isColumnNew,
                                   const TXsheetCmdContext &ctx) {
  TUndoManager::manager()->add(new LoadLevelUndo(level, isNew, folder, row, col,
                                                 count, isColumnNew, ctx));
}

//-----------------------------------------------------------------------------

void TLevelCmd::getUsedLevels(TXshColumn *column,
                              std::set<TXshLevel *> &levels) {
  // based on TXsheet::getUsedLevels
  if (!column) return;

  TXshCellColumn *cellColumn = column->getCellColumn();
  if (!cellColumn) return;

  int r0, r1;
  if (!cellColumn->getRange(r0, r1)) return;

  TXshLevel *level = 0;
  for (int r = r0; r <= r1; r++) {
    TXshCell cell = cellColumn->getCell(r);
    if (cell.isEmpty() || !cell.m_level) continue;

    if (level != cell.m_level.getPointer()) {
      level = cell.m_level.getPointer();
      levels.insert(level);
      if (level->getChildLevel())
        level->getChildLevel()->getXsheet()->getUsedLevels(levels);
    }
  }
}

//-----------------------------------------------------------------------------

void TLevelCmd::addMissingLevelsToCast(std::set<TXshLevel *> levels,
                                       const TXsheetCmdContext &ctx) {
  // remove zerary fx levels which are not registered in the cast
  for (auto it = levels.begin(); it != levels.end();) {
    if ((*it)->getZeraryFxLevel())
      it = levels.erase(it);
    else
      ++it;
  }

  if (levels.empty()) return;
  TUndoManager::manager()->beginBlock();
  ToonzScene *scene   = ctx.scene->getScene();
  TLevelSet *levelSet = scene->getLevelSet();
  bool castChanged    = false;
  // for each level (by name: the order in memory is another each time)
  std::vector<TXshLevel *> byName(levels.begin(), levels.end());
  std::stable_sort(byName.begin(), byName.end(),
                   [](const TXshLevel *a, const TXshLevel *b) {
                     return a->getName() < b->getName();
                   });
  for (TXshLevel *level : byName) {
    std::wstring levelName = level->getName();

    // search by level name
    if (TXshLevel *levelInCast = levelSet->getLevel(levelName)) {
      // continue if it is the same level. This should be in most cases
      if (level == levelInCast) continue;

      // if the the name is occupied by another level, then rename and register
      // it
      std::wstring oldName = levelName;
      NameModifier nm(levelName);
      levelName = nm.getNext();
      while (1) {
        TXshLevel *existingLevel = levelSet->getLevel(levelName);
        // if the level name is not used in the cast, nothing to do
        if (!existingLevel) break;
        // try if the existing level is unused in the xsheet and remove from the
        // cast
        else if (Preferences::instance()->isAutoRemoveUnusedLevelsEnabled() &&
                 removeLevelFromCast(existingLevel, scene, ctx)) {
          reportUnusedLevelRemoved(levelName);
          break;
        }
        levelName = nm.getNext();
      }
      AddLevelToCastUndo *undo =
          new AddLevelToCastUndo(level, ctx, levelName, oldName);
      undo->m_isLastInRedoBlock = false;  // prevent to emit signal
      undo->redo();
      TUndoManager::manager()->add(undo);
      castChanged = true;
    }
    // if not found
    else {
      // register the level
      AddLevelToCastUndo *undo = new AddLevelToCastUndo(level, ctx);
      undo->redo();
      TUndoManager::manager()->add(undo);
      castChanged = true;
    }
  }

  TUndoManager::manager()->endBlock();

  if (castChanged) ctx.scene->notifyCastChange();
}

//-----------------------------------------------------------------------------

TCmdResult TLevelCmd::removeUnusedLevelsFromCast(const TXsheetCmdContext &ctx) {
  ToonzScene *scene   = ctx.scene->getScene();
  TLevelSet *levelSet = scene->getLevelSet();

  std::set<TXshLevel *> usedLevels;
  scene->getTopXsheet()->getUsedLevels(usedLevels);

  std::vector<TXshLevel *> unused;
  for (int i = 0; i < levelSet->getLevelCount(); i++) {
    TXshLevel *xl = levelSet->getLevel(i);
    if (usedLevels.count(xl) == 0) unused.push_back(xl);
  }
  if (unused.empty())
    return TCmdResult::failed(
        uiText("QObject", QT_TRANSLATE_NOOP("QObject", "No unused levels")));

  TUndoManager *um = TUndoManager::manager();
  um->beginBlock();
  for (TXshLevel *xl : unused) {
    um->add(new DeleteLevelUndo(xl, ctx));
    levelSet->removeLevel(xl);
  }
  ctx.xsheet->notifyXsheetChanged();
  ctx.scene->notifyCastChange();

  um->endBlock();
  return TCmdResult::ok();
}

//-----------------------------------------------------------------------------

TCmdResult TLevelCmd::removeLevelFromCast(TXshLevel *level, ToonzScene *scene,
                                          const TXsheetCmdContext &ctx) {
  if (!scene) scene = ctx.scene->getScene();
  if (scene->getChildStack()->getTopXsheet()->isLevelUsed(level))
    return TCmdResult::failed(withArgs(
        uiText("QObject",
               QT_TRANSLATE_NOOP(
                   "QObject",
                   "It is not possible to delete the used level %1.")),
        {level->getName()}));

  TUndoManager::manager()->add(new DeleteLevelUndo(level, ctx));
  scene->getLevelSet()->removeLevel(level);
  return TCmdResult::ok();
}

//=============================================================================
//  cloneLevels
//-----------------------------------------------------------------------------

std::vector<TLevelCmd::TLevelClone> TLevelCmd::getLevelsToClone(
    int r0, int c0, int r1, int c1, const TXsheetCmdContext &ctx) {
  TXsheet *xsh = ctx.xsheet->getXsheet();
  std::vector<TLevelClone> clones;  // in the order of the columns
  for (int c = c0; c <= c1; ++c)
    for (int r = r0; r <= r1; ++r) {
      const TXshCell cell = xsh->getCell(r, c);
      TXshSimpleLevel *sl = cell.getSimpleLevel();
      if (!sl) continue;
      auto it =
          std::find_if(clones.begin(), clones.end(),
                       [sl](const TLevelClone &c) { return c.level == sl; });
      if (it == clones.end()) {
        const TFilePath path = sl->getPath();
        TLevelClone clone;
        clone.level = sl;
        clone.path  = ctx.scene->getScene()->decodeFilePath(
            path.withName(path.getWideName() + L"_clone"));
        it = clones.insert(clones.end(), clone);
      }
      it->frames.insert(cell.getFrameId());
    }
  return clones;
}

//-----------------------------------------------------------------------------

namespace {

// A new level with copies of these frames.
TXshSimpleLevel *cloneLevel(const TLevelCmd::TLevelClone &clone,
                            ToonzScene *scene) {
  const TXshSimpleLevel *src = clone.level;
  const std::wstring name    = clone.path.getWideName();
  TXshSimpleLevel *sl =
      scene->createNewLevel(src->getType(), name)->getSimpleLevel();
  assert(sl);
  sl->setPath(scene->codeFilePath(clone.path));
  sl->setName(name);
  sl->clonePropertiesFrom(src);
  *sl->getHookSet() = *src->getHookSet();

  if (src->getType() == TZP_XSHLEVEL || src->getType() == PLI_XSHLEVEL) {
    sl->setPalette(src->getPalette()->clone());
    sl->getPalette()->setDirtyFlag(true);
  }

  for (const TFrameId &fid : clone.frames) {
    TImageP img = src->getFullsampledFrame(fid, ImageManager::dontPutInCache);
    if (img) sl->setFrame(fid, img->cloneImage());
  }
  sl->setDirtyFlag(true);
  return sl;
}

//-----------------------------------------------------------------------------

class CloneLevelsUndo final : public TUndo {
  int m_r0, m_c0, m_r1, m_c1;
  std::vector<std::pair<TXshLevelP, TXshLevelP>> m_levels;  // level, clone
  mutable std::set<int> m_insertedColumns;
  TXsheetCmdContext m_ctx;

public:
  CloneLevelsUndo(int r0, int c0, int r1, int c1,
                  const std::vector<std::pair<TXshLevelP, TXshLevelP>> &levels,
                  const TXsheetCmdContext &ctx)
      : m_r0(r0), m_c0(c0), m_r1(r1), m_c1(c1), m_levels(levels), m_ctx(ctx) {}

  void redo() const override {
    for (const auto &level : m_levels)
      m_ctx.scene->getScene()->getLevelSet()->insertLevel(
          level.second.getPointer());
    insertCells();
    notify();
  }

  void undo() const override {
    TXsheet *xsh = m_ctx.xsheet->getXsheet();
    for (int c = m_c1 + colCount(); c > m_c1; --c) {
      xsh->removeColumn(c);
      if (!m_insertedColumns.count(c)) xsh->insertColumn(c);
    }

    // (one that was there before may still be used)
    ToonzScene *scene = m_ctx.scene->getScene();
    for (const auto &level : m_levels)
      if (!scene->getChildStack()->getTopXsheet()->isLevelUsed(
              level.second.getPointer()))
        scene->getLevelSet()->removeLevel(level.second.getPointer());
    notify();
  }

  int getSize() const override {
    return sizeof(*this) + sizeof(m_levels[0]) * m_levels.size();
  }

  std::wstring getHistoryString() override {
    if (m_levels.size() == 1)
      return withArgs(
          uiText("QObject",
                 QT_TRANSLATE_NOOP("QObject", "Clone  Level : %1 > %2")),
          {m_levels[0].first->getName(), m_levels[0].second->getName()});
    std::wstring s =
        uiText("QObject", QT_TRANSLATE_NOOP("QObject", "Clone  Levels : "));
    for (const auto &level : m_levels)
      s += level.first->getName() + L" > " + level.second->getName() + L", ";
    return s;
  }
  int getHistoryType() override { return HistoryType::Xsheet; }

private:
  int colCount() const { return m_c1 - m_c0 + 1; }

  void insertCells() const {
    TXsheet *xsh = m_ctx.xsheet->getXsheet();
    // a column that has nothing in it already is used as it is
    m_insertedColumns.clear();
    for (int c = m_c1 + 1; c <= m_c1 + colCount(); ++c)
      if (!xsh->isColumnEmpty(c)) {
        xsh->insertColumn(c);
        m_insertedColumns.insert(c);
      }

    for (int c = m_c0; c <= m_c1; ++c)
      for (int r = m_r0; r <= m_r1; ++r) {
        const TXshCell cell = xsh->getCell(r, c);
        for (const auto &level : m_levels)
          if (!cell.isEmpty() && cell.m_level == level.first)
            xsh->setCell(r, c + colCount(),
                         TXshCell(level.second, cell.getFrameId()));
      }
  }

  void notify() const {
    m_ctx.xsheet->notifyXsheetChanged();
    m_ctx.scene->setDirtyFlag(true);
    m_ctx.scene->notifyCastChange();
  }
};

}  // namespace

//-----------------------------------------------------------------------------

bool TLevelCmd::cloneLevels(int r0, int c0, int r1, int c1,
                            const std::vector<TLevelClone> &clones,
                            const TXsheetCmdContext &ctx) {
  if (clones.empty()) return false;
  std::vector<std::pair<TXshLevelP, TXshLevelP>> levels;
  for (const TLevelClone &clone : clones)
    levels.push_back(
        {clone.level, clone.existing
                          ? clone.existing
                          : cloneLevel(clone, ctx.scene->getScene())});
  TUndo *undo = new CloneLevelsUndo(r0, c0, r1, c1, levels, ctx);
  undo->redo();
  TUndoManager::manager()->add(undo);
  return true;
}
