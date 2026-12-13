

#include "toonz/tlevelcmd.h"

// TnzLib includes
#include "toonz/childstack.h"
#include "toonz/levelset.h"
#include "toonz/namebuilder.h"
#include "toonz/preferences.h"
#include "toonz/toonzscene.h"
#include "toonz/tscenehandlecore.h"
#include "toonz/txsheet.h"
#include "toonz/txsheethandlecore.h"
#include "toonz/txshcell.h"
#include "toonz/txshchildlevel.h"
#include "toonz/txshcolumn.h"
#include "toonz/txshlevel.h"

// TnzCore includes
#include "tconvert.h"
#include "tmessage.h"
#include "ttranslatabletext.h"
#include "tundo.h"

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

}  // namespace

//=============================================================================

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
          reportInfo(
              TTranslatableText(
                  "QObject",
                  QT_TRANSLATE_NOOP(
                      "QObject",
                      "Removed unused level %1 from the scene cast. (This "
                      "behavior can be disabled in Preferences.)")),
              {messageArg(toUtf8AsQString(levelName))});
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
