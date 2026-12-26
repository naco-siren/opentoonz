

#include "subscenecommand.h"

// Tnz6 includes
#include "cellselection.h"
#include "columncommand.h"
#include "columnselection.h"
#include "expressionreferencemanager.h"
#include "menubarcommandids.h"
#include "tapp.h"

// TnzQt includes
#include "toonzqt/dvdialog.h"
#include "toonzqt/menubarcommand.h"
#include "toonzqt/selection.h"

// TnzLib includes
#include "toonz/tcolumnhandle.h"
#include "toonz/tframehandle.h"
#include "toonz/tsubsheetcmd.h"
#include "toonz/txshcell.h"
#include "toonz/txshchildlevel.h"
#include "toonz/txsheet.h"
#include "toonz/txsheethandle.h"

// The commands themselves are TSubsheetCmd's (toonz/tsubsheetcmd.h). Here is
// what the user has selected and what they are asked.

namespace {

void openSubXsheet() {
  TApp *app                    = TApp::instance();
  const TXsheetCmdContext &ctx = app->getXsheetCmdContext();
  auto cells   = dynamic_cast<TCellSelection *>(TSelection::getCurrent());
  auto columns = dynamic_cast<TColumnSelection *>(TSelection::getCurrent());

  TCmdResult result;
  if (columns && !columns->isEmpty())
    result = TSubsheetCmd::open(columns->getIndices(), ctx);
  else {
    int r0 = app->getCurrentFrame()->getFrame(), r1 = r0;
    int c0 = app->getCurrentColumn()->getColumnIndex(), c1 = c0;
    if (cells && !cells->isEmpty()) cells->getSelectedCells(r0, c0, r1, c1);
    result = TSubsheetCmd::open(r0, c0, r1, c1, ctx);
  }
  if (!result.error.empty())
    DVGui::error(QString::fromStdWString(result.error));
}

//-----------------------------------------------------------------------------

// 0: neither, the user wants out
int askAboutPegbars() {
  QString question(QObject::tr("Collapsing columns: what you want to do?"));

  QList<QString> list;
  list.append(QObject::tr(
      "Maintain parenting relationships in the sub-xsheet as well."));
  list.append(
      QObject::tr("Include the selected columns in the sub-xsheet without "
                  "parenting info."));
  return DVGui::RadioButtonMsgBox(DVGui::WARNING, question, list);
}

}  // namespace

//=============================================================================
// OpenChildCommand
//-----------------------------------------------------------------------------

class OpenChildCommand final : public MenuItemHandler {
public:
  OpenChildCommand() : MenuItemHandler(MI_OpenChild) {}
  void execute() override { openSubXsheet(); }
} openChildCommand;

//=============================================================================
// CloseChildCommand
//-----------------------------------------------------------------------------

class CloseChildCommand final : public MenuItemHandler {
public:
  CloseChildCommand() : MenuItemHandler(MI_CloseChild) {}
  void execute() override {
    TSubsheetCmd::close(1, TApp::instance()->getXsheetCmdContext());
  }
} closeChildCommand;

//=============================================================================
// collapse
//-----------------------------------------------------------------------------

//! Collapses the specified column indices in current XSheet.
void SubsceneCmd::collapse(std::set<int> &indices) {
  if (indices.empty()) return;

  const TXsheetCmdContext &ctx = TApp::instance()->getXsheetCmdContext();
  bool onlyColumns             = true;
  if (TSubsheetCmd::hasPegbars(indices, ctx)) {
    const int ret = askAboutPegbars();
    if (ret == 0) return;
    onlyColumns = (ret == 2);
  }
  if (!ColumnCmd::checkExpressionReferences(indices, onlyColumns, true)) return;

  if (TSubsheetCmd::collapseColumns(indices, !onlyColumns, ctx))
    indices = {*indices.begin()};
}

//-----------------------------------------------------------------------------

void SubsceneCmd::collapse(const QList<TStageObjectId> &objects) {
  if (objects.isEmpty()) return;
  if (!ColumnCmd::checkExpressionReferences(objects)) return;
  TSubsheetCmd::collapseObjects(
      std::vector<TStageObjectId>(objects.begin(), objects.end()),
      TApp::instance()->getXsheetCmdContext());
}

//-----------------------------------------------------------------------------

void SubsceneCmd::collapse(const QList<TFxP> &fxList) {
  std::vector<TFx *> fxs;
  for (const TFxP &fx : fxList) fxs.push_back(fx.getPointer());

  std::set<int> indices;
  std::set<TFx *> internalFx;
  TSubsheetCmd::getColumnsAndFxs(fxs, indices, internalFx);
  if (indices.empty()) return;

  const TXsheetCmdContext &ctx = TApp::instance()->getXsheetCmdContext();
  bool onlyColumns             = true;
  if (TSubsheetCmd::hasPegbars(indices, ctx)) {
    const int ret = askAboutPegbars();
    if (ret == 0) return;
    onlyColumns = (ret == 2);
  }
  if (!ColumnCmd::checkExpressionReferences(indices, internalFx, onlyColumns,
                                            true))
    return;

  TSubsheetCmd::collapseFxs(fxs, !onlyColumns, ctx);
}

//=============================================================================
// explode
//-----------------------------------------------------------------------------

void SubsceneCmd::explode(int index) {
  TApp *app                    = TApp::instance();
  const TXsheetCmdContext &ctx = app->getXsheetCmdContext();
  assert(app->getCurrentFrame()->getFrameType() == TFrameHandle::SceneFrame);

  const int row = app->getCurrentFrame()->getFrame();
  const TXshCell cell =
      app->getCurrentXsheet()->getXsheet()->getCell(row, index);
  TXshChildLevel *childLevel = cell.getChildLevel();
  if (!childLevel) return;

  // whether the pegbars come along
  QString question(QObject::tr("Exploding Sub-xsheet: what you want to do?"));
  QList<QString> list;
  list.append(
      QObject::tr("Maintain parenting relationships in the main xsheet."));
  list.append(
      QObject::tr("Bring columns in the main xsheet without parenting."));
  const int ret = DVGui::RadioButtonMsgBox(DVGui::WARNING, question, list);
  if (ret == 0) return;

  if (!ExpressionReferenceManager::instance()->checkExplode(
          childLevel->getXsheet(), index,
          TSubsheetCmd::doesExplodeRemoveColumn(row, index, ctx), ret == 2))
    return;

  TSubsheetCmd::explode(row, index, ret == 1, ctx);
}
