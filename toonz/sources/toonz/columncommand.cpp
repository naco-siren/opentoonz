

#include "columncommand.h"

// Tnz6 includes
#include "menubarcommandids.h"
#include "columnselection.h"
#include "tapp.h"
#include "expressionreferencemanager.h"

// TnzQt includes
#include "toonzqt/tselectionhandle.h"
#include "toonzqt/stageobjectsdata.h"
#include "toonzqt/menubarcommand.h"
#include "toonzqt/dvdialog.h"
#include "historytypes.h"

// TnzLib includes
#include "toonz/txsheethandle.h"
#include "toonz/tfxhandle.h"
#include "toonz/tobjecthandle.h"
#include "toonz/tscenehandle.h"
#include "toonz/tcolumnhandle.h"
#include "toonz/txsheet.h"
#include "toonz/txshcolumn.h"
#include "toonz/tstageobject.h"
#include "toonz/fxdag.h"
#include "toonz/tcolumnfxset.h"
#include "toonz/tcolumnfx.h"
#include "toonz/tstageobjecttree.h"
#include "toonz/txshzeraryfxcolumn.h"
#include "toonz/txshlevelcolumn.h"
#include "toonz/txshchildlevel.h"
#include "toonz/txshsimplelevel.h"
#include "toonz/txshpalettelevel.h"
#include "toonz/txshsoundlevel.h"
#include "toonz/txshlevel.h"
#include "toonz/txshcell.h"
#include "toonz/txshleveltypes.h"
#include "toonz/levelset.h"
#include "toonz/hook.h"
#include "toonz/imagemanager.h"
#include "toonz/namebuilder.h"
#include "toonz/childstack.h"
#include "toonz/toonzscene.h"
#include "toonz/tcamera.h"
#include "toonz/tstageobjectspline.h"
#include "toonz/fxcommand.h"
#include "toonz/tcolumncmd.h"
#include "toonz/tsubsheetcmd.h"
#include "toonz/preferences.h"
#include "toonz/tstageobjectid.h"

// TnzBase includes
#include "tfx.h"
#include "tfxattributes.h"
#include "tparamcontainer.h"
#include "tparamset.h"

// TnzCore includes
#include "tstroke.h"
#include "tundo.h"
#include "tpalette.h"
#include "tsystem.h"
#include "tfilepath.h"
#include "timage.h"
#include "tsound_io.h"

#include "tools/toolhandle.h"

// Qt includes
#include <QApplication>
#include <QClipboard>
#include <QCursor>
#include <QSet>
#include <QStringList>

#include <map>
#include <memory>
#include <set>
#include <vector>

//*************************************************************************
//    Local Namespace  stuff
//*************************************************************************

namespace {

void doUnifyColumnVisibilityToggles_Recursive(const TXsheet *xsh,
                                              QStringList &modifiedColumnNames,
                                              QList<TXsheet *> doneList,
                                              QStringList &parentXshStack) {
  for (int c = 0; c < xsh->getColumnCount(); c++) {
    TXshColumn *column = xsh->getColumn(c);
    if (!column || column->isEmpty()) continue;
    int colType = column->getColumnType();
    if (colType == TXshColumn::ePaletteType ||
        colType == TXshColumn::eSoundType ||
        colType == TXshColumn::eSoundTextType)
      continue;
    // visibility check
    if (column->isPreviewVisible() != column->isCamstandVisible()) {
      column->setCamstandVisible(column->isPreviewVisible());
      QString colName = QString::fromStdString(
          xsh->getStageObject(TStageObjectId::ColumnId(c))->getName());
      modifiedColumnNames.append(parentXshStack.join(" > ") + colName);
    }

    // check subxsheet recursively
    TXshCellColumn *cellCol = column->getCellColumn();
    if (!cellCol) continue;
    int r0, r1;
    column->getRange(r0, r1);
    TXshCell cell              = cellCol->getCell(r0);
    TXshChildLevel *childLevel = cell.m_level->getChildLevel();
    if (childLevel) {
      TXsheet *subSheet = childLevel->getXsheet();
      if (!doneList.contains(subSheet)) {
        doneList.append(subSheet);
        parentXshStack.append(QString::fromStdWString(childLevel->getName()));
        doUnifyColumnVisibilityToggles_Recursive(xsh, modifiedColumnNames,
                                                 doneList, parentXshStack);
        parentXshStack.pop_back();
      }
    }
  }
}

}  // namespace

//*************************************************************************
//    Insert Empty Columns  Command
//*************************************************************************

void ColumnCmd::insertEmptyColumns(const std::set<int> &indices,
                                   bool insertAfter) {
  TColumnCmd::insertEmptyColumns(
      indices, TApp::instance()->getXsheetCmdContext(), insertAfter);
}

//======================================================

void ColumnCmd::insertEmptyColumn(int index) {
  std::set<int> ii;
  ii.insert(index);
  ColumnCmd::insertEmptyColumns(ii);
}

//*************************************************************************
//    Copy Columns  Command
//*************************************************************************

static void copyColumns_internal(const std::set<int> &indices) {
  assert(!indices.empty());

  StageObjectsData *data = new StageObjectsData;

  TXsheet *xsh = TApp::instance()->getCurrentXsheet()->getXsheet();

  data->storeColumns(
      indices, xsh,
      StageObjectsData::eDoClone | StageObjectsData::eResetFxDagPositions);
  data->storeColumnFxs(
      indices, xsh,
      StageObjectsData::eDoClone | StageObjectsData::eResetFxDagPositions);

  QApplication::clipboard()->setMimeData(data);
}

//------------------------------------------------------

void ColumnCmd::copyColumns(const std::set<int> &indices) {
  if (indices.empty()) return;

  copyColumns_internal(indices);
}

//*************************************************************************
//    Paste Columns  Command
//*************************************************************************

void ColumnCmd::pasteColumns(std::set<int> &indices,
                             const StageObjectsData *data) {
  if (!data)
    data = dynamic_cast<const StageObjectsData *>(
        QApplication::clipboard()->mimeData());

  if (!data) return;

  // indices will be updated here by inserted column ids after pasting
  TCmdResult result = TColumnCmd::pasteColumns(
      indices, *data, TApp::instance()->getXsheetCmdContext());
  if (!result.error.empty())
    DVGui::error(QString::fromStdWString(result.error));
}

//*************************************************************************
//    Delete Columns  Command
//*************************************************************************

void ColumnCmd::deleteColumns(std::set<int> &indices, bool onlyColumns,
                              bool withoutUndo) {
  TColumnCmd::deleteColumns(indices, TApp::instance()->getXsheetCmdContext(),
                            onlyColumns, withoutUndo);
}

//=============================================================================
// deleteColumn
//=============================================================================

void ColumnCmd::deleteColumn(int index, bool onlyColumns) {
  std::set<int> ii;
  ii.insert(index);
  ColumnCmd::deleteColumns(ii, onlyColumns, false);
}

//=============================================================================
// cutColumns
//-----------------------------------------------------------------------------

void ColumnCmd::cutColumns(std::set<int> &indices) {
  if (indices.empty()) return;

  copyColumns_internal(indices);
  deleteColumns(indices, false, false);
}

//=============================================================================
// Sub-xsheets (TSubsheetCmd, toonz/tsubsheetcmd.h)
//=============================================================================

bool ColumnCmd::canResequence(int index) {
  return TSubsheetCmd::isSubsheetColumn(
      index, TApp::instance()->getXsheetCmdContext());
}

//-----------------------------------------------------------------------------

void ColumnCmd::resequence(int index) {
  TSubsheetCmd::resequence(index, TApp::instance()->getXsheetCmdContext());
}

//-----------------------------------------------------------------------------

void ColumnCmd::cloneChild(int index, bool fullClone) {
  if (!canResequence(index)) return;
  // copying the levels' drawings may take a while
  if (fullClone) QApplication::setOverrideCursor(Qt::WaitCursor);
  TSubsheetCmd::clone(index, fullClone,
                      TApp::instance()->getXsheetCmdContext());
  if (fullClone) QApplication::restoreOverrideCursor();
}

//=============================================================================
// checkExpressionReferences
//=============================================================================
// - If onlyColumns is true, it means that only columns with specified indices
// will be removed.
// - If onlyColumns is false, it means that the relevant pegbars will be removed
// as well (when collapsing columns).
// - Note that relevant Fxs will be removed / collapsed regardless of
// onlyColumns.
// - When checkInvert is true, check references both side from the main xsheet
// and the child xsheet when collapsing columns.

bool ColumnCmd::checkExpressionReferences(const std::set<int> &indices,
                                          bool onlyColumns, bool checkInvert) {
  if (!Preferences::instance()->isModifyExpressionOnMovingReferencesEnabled())
    return true;

  TApp *app    = TApp::instance();
  TXsheet *xsh = app->getCurrentXsheet()->getXsheet();

  // check if fxs will be deleted
  QSet<int> colIdsToBeDeleted;
  QSet<TFx *> fxsToBeDeleted;
  // store column fxs to be deleted
  std::set<TFx *> leaves;
  for (auto index : indices) {
    if (index < 0) continue;
    TXshColumn *column = xsh->getColumn(index);
    if (!column) continue;
    colIdsToBeDeleted.insert(index);
    TFx *fx = column->getFx();
    if (fx) {
      leaves.insert(fx);
      TZeraryColumnFx *zcfx = dynamic_cast<TZeraryColumnFx *>(fx);
      if (zcfx) fxsToBeDeleted.insert(zcfx->getZeraryFx());
    }
  }

  // store relevant fxs which will be deleted along with the columns
  for (TFx *fx : TColumnCmd::getFxsOfColumns(xsh, leaves))
    fxsToBeDeleted.insert(fx);

  // store object ids which will be duplicated in the child xsheet on collapse
  QList<TStageObjectId> objIdsToBeDuplicated;
  if (checkInvert && !onlyColumns) {
    for (auto index : indices) {
      TStageObjectId id =
          xsh->getStageObjectParent(TStageObjectId::ColumnId(index));
      // store pegbars/cameras connected to the columns
      while (id.isPegbar() || id.isCamera()) {
        if (!objIdsToBeDuplicated.contains(id)) objIdsToBeDuplicated.append(id);
        id = xsh->getStageObjectParent(id);
      }
    }
  }

  return ExpressionReferenceManager::instance()->checkReferenceDeletion(
      colIdsToBeDeleted, fxsToBeDeleted, objIdsToBeDuplicated, checkInvert);
}

//-----------------------------------------------------------------------------

bool ColumnCmd::checkExpressionReferences(const std::set<int> &indices,
                                          const std::set<TFx *> &fxs,
                                          bool onlyColumns, bool checkInvert) {
  if (!Preferences::instance()->isModifyExpressionOnMovingReferencesEnabled())
    return true;

  TApp *app    = TApp::instance();
  TXsheet *xsh = app->getCurrentXsheet()->getXsheet();

  // check if fxs will be deleted
  QSet<int> colIdsToBeDeleted;
  QSet<TFx *> fxsToBeDeleted;
  for (auto index : indices) {
    if (index < 0) continue;
    TXshColumn *column = xsh->getColumn(index);
    if (!column) continue;
    colIdsToBeDeleted.insert(index);
    TFx *fx = column->getFx();
    if (fx) {
      TZeraryColumnFx *zcfx = dynamic_cast<TZeraryColumnFx *>(fx);
      if (zcfx) fxsToBeDeleted.insert(zcfx->getZeraryFx());
    }
  }

  TFxSet *fxSet = xsh->getFxDag()->getInternalFxs();
  for (auto fx : fxs) fxsToBeDeleted.insert(fx);

  // store object ids which will be duplicated in the child xsheet on collapse
  QList<TStageObjectId> objIdsToBeDuplicated;
  if (checkInvert && !onlyColumns) {
    for (auto index : indices) {
      TStageObjectId id =
          xsh->getStageObjectParent(TStageObjectId::ColumnId(index));
      // store pegbars/cameras connected to the columns
      while (id.isPegbar() || id.isCamera()) {
        if (!objIdsToBeDuplicated.contains(id)) objIdsToBeDuplicated.append(id);
        id = xsh->getStageObjectParent(id);
      }
    }
  }

  return ExpressionReferenceManager::instance()->checkReferenceDeletion(
      colIdsToBeDeleted, fxsToBeDeleted, objIdsToBeDuplicated, checkInvert);
}

//-----------------------------------------------------------------------------

bool ColumnCmd::checkExpressionReferences(
    const QList<TStageObjectId> &objects) {
  if (!Preferences::instance()->isModifyExpressionOnMovingReferencesEnabled())
    return true;

  TApp *app    = TApp::instance();
  TXsheet *xsh = app->getCurrentXsheet()->getXsheet();

  QSet<int> colIdsToBeDeleted;
  QSet<TFx *> fxsToBeDeleted;
  QList<TStageObjectId> objIdsToBeDuplicated;

  // store column fxs to be deleted
  std::set<TFx *> leaves;
  for (auto objId : objects) {
    if (objId.isColumn()) {
      int index = objId.getIndex();
      if (index < 0) continue;
      TXshColumn *column = xsh->getColumn(index);
      if (!column) continue;
      colIdsToBeDeleted.insert(index);
      TFx *fx = column->getFx();
      if (fx) {
        leaves.insert(fx);
        TZeraryColumnFx *zcfx = dynamic_cast<TZeraryColumnFx *>(fx);
        if (zcfx) fxsToBeDeleted.insert(zcfx->getZeraryFx());
      }
    } else
      objIdsToBeDuplicated.append(objId);
  }

  // store relevant fxs which will be deleted along with the columns
  for (TFx *fx : TColumnCmd::getFxsOfColumns(xsh, leaves))
    fxsToBeDeleted.insert(fx);

  return ExpressionReferenceManager::instance()->checkReferenceDeletion(
      colIdsToBeDeleted, fxsToBeDeleted, objIdsToBeDuplicated, true);
}

//---------------------------------------------------------------------------
// Check if any column has visibility toggles with different states and the
// "unify visibility toggles" option is enabled
void ColumnCmd::unifyColumnVisibilityToggles() {
  TApp *app         = TApp::instance();
  ToonzScene *scene = app->getCurrentScene()->getScene();
  QStringList modifiedColumnNames;
  QList<TXsheet *> doneList;
  QStringList parentStack;
  doUnifyColumnVisibilityToggles_Recursive(
      scene->getTopXsheet(), modifiedColumnNames, doneList, parentStack);
  if (!modifiedColumnNames.isEmpty()) {
    DVGui::warning(
        QObject::tr(
            "The visibility toggles of following columns are modified \n"
            "due to \"Unify Preview and Camstand Visibility Toggles\" "
            "preference option : \n  %1")
            .arg(modifiedColumnNames.join("\n  ")));
    app->getCurrentScene()->setDirtyFlag(true);
  }
}

//=============================================================================

class ColumnsStatusCommand final : public MenuItemHandler {
  TColumnCmd::Switch m_what;
  TColumnCmd::SwitchTo m_to;
  TColumnCmd::SwitchTarget m_target;

public:
  ColumnsStatusCommand(CommandId id, TColumnCmd::Switch what,
                       TColumnCmd::SwitchTo to, TColumnCmd::SwitchTarget target)
      : MenuItemHandler(id), m_what(what), m_to(to), m_target(target) {}

  void execute() override {
    TApp *app = TApp::instance();
    // without selected columns the current one
    TColumnSelection *selection = dynamic_cast<TColumnSelection *>(
        app->getCurrentSelection()->getSelection());
    std::set<int> selected;
    if (selection && !selection->isEmpty())
      selected = selection->getIndices();
    else
      selected.insert(app->getCurrentColumn()->getColumnIndex());

    TTool *tool         = app->getCurrentTool()->getTool();
    TToolViewport *viewer = tool ? tool->getViewer() : nullptr;

    bool switched = TColumnCmd::switchColumns(m_what, m_to, m_target, selected,
                                              app->getXsheetCmdContext());
    if (viewer && switched && m_what != TColumnCmd::Switch::Preview)
      viewer->invalidateToolStatus();
  }
};

namespace {
const auto Lock = TColumnCmd::Switch::Lock, Preview = TColumnCmd::Switch::Preview,
           Camstand = TColumnCmd::Switch::Camstand;
const auto On = TColumnCmd::SwitchTo::On, Off = TColumnCmd::SwitchTo::Off,
           Opposite = TColumnCmd::SwitchTo::Opposite;
const auto All      = TColumnCmd::SwitchTarget::All,
           Selected = TColumnCmd::SwitchTarget::Selected,
           Current  = TColumnCmd::SwitchTarget::Current,
           Upper    = TColumnCmd::SwitchTarget::Upper;

ColumnsStatusCommand

    c00(MI_ActivateAllColumns, Camstand, On, All),
    c01(MI_DeactivateAllColumns, Camstand, Off, All),
    c02(MI_ActivateThisColumnOnly, Camstand, On, Current),
    c03(MI_ToggleColumnsActivation, Camstand, Opposite, All),
    c04(MI_ActivateSelectedColumns, Camstand, On, Selected),
    c05(MI_DeactivateSelectedColumns, Camstand, Off, Selected),
    c18(MI_DeactivateUpperColumns, Camstand, Off, Upper),

    c06(MI_EnableAllColumns, Preview, On, All),
    c07(MI_DisableAllColumns, Preview, Off, All),
    c08(MI_EnableThisColumnOnly, Preview, On, Current),
    c09(MI_SwapEnabledColumns, Preview, Opposite, All),
    c10(MI_EnableSelectedColumns, Preview, On, Selected),
    c11(MI_DisableSelectedColumns, Preview, Off, Selected),

    c12(MI_LockAllColumns, Lock, On, All),
    c13(MI_UnlockAllColumns, Lock, Off, All),
    c14(MI_LockThisColumnOnly, Lock, On, Current),
    c15(MI_ToggleColumnLocks, Lock, Opposite, All),
    c16(MI_LockSelectedColumns, Lock, On, Selected),
    c17(MI_UnlockSelectedColumns, Lock, Off, Selected);
}  // namespace

//=============================================================================
// ConvertToVectorUndo
//-----------------------------------------------------------------------------

// Same in functionality to pasting columns; think of it perhaps like
// pasting the newly created vector column.
void ColumnCmd::addConvertToVectorUndo(std::set<int> &newColumnIndices) {
  TColumnCmd::addPasteColumnsUndo(
      newColumnIndices, TApp::instance()->getXsheetCmdContext(),
      QObject::tr("Convert to Vectors").toStdWString());
}
