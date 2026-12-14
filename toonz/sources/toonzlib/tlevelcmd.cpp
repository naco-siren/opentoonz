

#include "toonz/tlevelcmd.h"

// TnzLib includes
#include "toonz/childstack.h"
#include "toonz/levelproperties.h"
#include "toonz/levelset.h"
#include "toonz/namebuilder.h"
#include "toonz/preferences.h"
#include "toonz/sceneproperties.h"
#include "toonz/tcolumnhandlecore.h"
#include "toonz/tframehandlecore.h"
#include "toonz/toonzscene.h"
#include "toonz/tscenehandlecore.h"
#include "toonz/txsheet.h"
#include "toonz/txsheethandlecore.h"
#include "toonz/txshcell.h"
#include "toonz/txshchildlevel.h"
#include "toonz/txshcolumn.h"
#include "toonz/txshleveltypes.h"
#include "toonz/txshsimplelevel.h"
#include "imagebuilders.h"

// TnzCore includes
#include "tconvert.h"
#include "tmessage.h"
#include "tmetaimage.h"
#include "trasterimage.h"
#include "tsystem.h"
#include "ttoonzimage.h"
#include "ttranslatabletext.h"
#include "tundo.h"
#include "tvectorimage.h"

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

  bool validColumn = true;
  if (TXshColumn *column = xsh->getColumn(col))
    validColumn = column->getColumnType() == TXshColumn::eLevelType;

  TUndoManager::manager()->beginBlock();

  // only if it is unused and the preference has it removed (checkNewLevel)
  if (TXshLevel *existing = scene->getLevelSet()->getLevel(params.name)) {
    removeLevelFromCast(existing, scene, ctx);
    reportUnusedLevelRemoved(params.name);
  }

  // Check if the cells where we want to place the level are empty
  bool isInRange = col >= 0 && validColumn;
  for (int r = row; isInRange && r < row + numFrames; ++r)
    isInRange = xsh->getCell(r, col).isEmpty();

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
  // for each level
  for (auto level : levels) {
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
