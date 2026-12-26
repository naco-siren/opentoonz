#include <memory>

#include "cellselection.h"
#include "cellkeyframeselection.h"
#include "keyframeselection.h"
#include "keyframedata.h"

// Tnz6 includes
#include "tapp.h"
#include "duplicatepopup.h"
#include "overwritepopup.h"
#include "selectionutils.h"
#include "columnselection.h"
#include "reframepopup.h"

// TnzQt includes
#include "toonzqt/tselectionhandle.h"
#include "toonzqt/gutil.h"
#include "historytypes.h"

// TnzLib includes
#include "toonz/tcellcmd.h"
#include "toonz/tkeyframecmd.h"
#include "toonz/tlevelcmd.h"
#include "toonz/txshcell.h"
#include "toonz/txshsimplelevel.h"
#include "toonz/levelset.h"
#include "toonz/tstageobject.h"
#include "toonz/toonzscene.h"
#include "toonz/txsheethandle.h"
#include "toonz/tscenehandle.h"
#include "toonz/tobjecthandle.h"
#include "toonz/stageobjectutil.h"
#include "toonz/hook.h"
#include "toonz/levelproperties.h"
#include "toonz/childstack.h"
#include "toonz/tframehandle.h"
#include "toonz/tcolumnhandle.h"

// TnzCore includes
#include "tsystem.h"
#include "tundo.h"
#include "tmsgcore.h"
#include "tpalette.h"

// Qt includes
#include <QLabel>
#include <QPushButton>
#include <QMainWindow>

// tcg includes
#include "tcg/tcg_macros.h"

// STD includes
#include <ctime>

//*********************************************************************************
//    The order of the cells
//*********************************************************************************

void TCellSelection::reverseCells() {
  if (isEmpty() || areAllColSelectedLocked()) return;
  TCellCmd::reverseCells(m_range.m_r0, m_range.m_c0, m_range.m_r1, m_range.m_c1,
                         TApp::instance()->getXsheetCmdContext());
}

//-----------------------------------------------------------------------------

void TCellSelection::swingCells() {
  if (isEmpty() || areAllColSelectedLocked()) return;
  TCellCmd::swingCells(m_range.m_r0, m_range.m_c0, m_range.m_r1, m_range.m_c1,
                       TApp::instance()->getXsheetCmdContext());
}

//-----------------------------------------------------------------------------

void TCellSelection::incrementCells() {
  if (isEmpty() || areAllColSelectedLocked()) return;
  const TCmdResult result = TCellCmd::autoexposeCells(
      m_range.m_r0, m_range.m_c0, m_range.m_r1, m_range.m_c1,
      TApp::instance()->getXsheetCmdContext());
  if (!result.error.empty())
    DVGui::error(QString::fromStdWString(result.error));
}

//-----------------------------------------------------------------------------

void TCellSelection::randomCells() {
  if (isEmpty() || areAllColSelectedLocked()) return;
  TCellCmd::shuffleCells(m_range.m_r0, m_range.m_c0, m_range.m_r1, m_range.m_c1,
                         std::time(0), TApp::instance()->getXsheetCmdContext());
}

//-----------------------------------------------------------------------------

void TCellSelection::rollupCells() {
  TCellCmd::rollCells(m_range.m_r0, m_range.m_c0, m_range.m_r1, m_range.m_c1,
                      true, TApp::instance()->getXsheetCmdContext());
}

//-----------------------------------------------------------------------------

void TCellSelection::rolldownCells() {
  TCellCmd::rollCells(m_range.m_r0, m_range.m_c0, m_range.m_r1, m_range.m_c1,
                      false, TApp::instance()->getXsheetCmdContext());
}

//-----------------------------------------------------------------------------

void TCellSelection::stepCells(int step) {
  if (isEmpty()) return;
  TCellCmd::stepCells(m_range.m_r0, m_range.m_c0, m_range.m_r1, m_range.m_c1,
                      step, TApp::instance()->getXsheetCmdContext());
}

//-----------------------------------------------------------------------------

void TCellSelection::eachCells(int each) {
  if (isEmpty() || areAllColSelectedLocked()) return;
  TCellCmd::eachCells(m_range.m_r0, m_range.m_c0, m_range.m_r1, m_range.m_c1,
                      each, TApp::instance()->getXsheetCmdContext());
}

//*********************************************************************************
//    Reframe command : 強制的にNコマ打ちにする
//*********************************************************************************

namespace {

//-----------------------------------------------------------------------------
// return true if
// 1) cells in the range contain at least one blank cell, OR
// 2) for each column in the col-range, all cells in the row-range are identical
bool hasBlankOrAllIdentical(const TXsheet *xsh,
                            const TCellSelection::Range &range) {
  bool isIdentical = true;
  for (int c = range.m_c0; c <= range.m_c1; c++) {
    if (xsh->isColumnEmpty(c)) return true;
    int colRange0, colRange1;
    TXshCellColumn *column = xsh->getColumn(c)->getCellColumn();
    if (!column) return true;
    column->getRange(colRange0, colRange1);
    if (range.m_r0 > colRange1) return true;

    TXshCell cell = column->getCell(range.m_r0);
    int rTo       = std::min(range.m_r1, colRange1);
    for (int r = range.m_r0; r <= rTo; r++) {
      if (column->isCellEmpty(r)) return true;
      if (isIdentical && cell != column->getCell(r)) isIdentical = false;
    }
  }
  return isIdentical;
}

//-----------------------------------------------------------------------------
// return true if
// 1) columns in the vector contain at least one blank cell, OR
// 2) for each column, all cells are identical
bool hasBlankOrAllIdentical(const TXsheet *xsh,
                            const std::vector<int> &colIndices) {
  bool isIdentical = true;
  for (auto c : colIndices) {
    if (xsh->isColumnEmpty(c)) return true;
    int colRange0, colRange1;
    TXshCellColumn *column = xsh->getColumn(c)->getCellColumn();
    if (!column) return true;
    column->getRange(colRange0, colRange1);
    // if the columns starts with blank cell, then return true
    if (colRange0 != 0) return true;
    TXshCell cell = column->getCell(colRange0);
    for (int r = colRange0 + 1; r <= colRange1; r++) {
      if (column->isCellEmpty(r)) return true;
      if (isIdentical && cell != column->getCell(r)) isIdentical = false;
    }
  }
  return isIdentical;
}

}  // namespace

//=============================================================================

void TCellSelection::reframeCells(int count) {
  if (isEmpty() || areAllColSelectedLocked()) return;

  std::vector<int> colIndeces;
  for (int c = m_range.m_c0; c <= m_range.m_c1; c++) colIndeces.push_back(c);

  TCellCmd::reframeCells(m_range.m_r0, m_range.m_r1, colIndeces, count,
                         TApp::instance()->getXsheetCmdContext());
}

void TColumnSelection::reframeCells(int count) {
  if (isEmpty()) return;

  int rowCount =
      TApp::instance()->getCurrentXsheet()->getXsheet()->getFrameCount();
  std::vector<int> colIndeces;
  std::set<int>::const_iterator it;
  for (it = m_indices.begin(); it != m_indices.end(); it++)
    colIndeces.push_back(*it);

  TCellCmd::reframeCells(0, rowCount - 1, colIndeces, count,
                         TApp::instance()->getXsheetCmdContext());
}

//=============================================================================

void TCellSelection::reframeWithEmptyInbetweens() {
  if (isEmpty() || areAllColSelectedLocked()) return;

  std::vector<int> colIndeces;
  for (int c = m_range.m_c0; c <= m_range.m_c1; c++) colIndeces.push_back(c);

  // destruction of m_reframePopup will be done along with the main window
  if (!m_reframePopup) m_reframePopup = new ReframePopup();

  // check if the reframe popup should show the "insert blank" field.
  // The field will be hidden when;
  // 1) selected cells contain blank cell, OR
  // 2) for each column, all selected cells are identical
  bool showInsertBlankField = !hasBlankOrAllIdentical(
      TApp::instance()->getCurrentXsheet()->getXsheet(), m_range);

  m_reframePopup->showInsertBlankField(showInsertBlankField);

  int ret = m_reframePopup->exec();
  if (ret == QDialog::Rejected) return;

  int step, blank;
  m_reframePopup->getValues(step, blank);

  int rows =
      TCellCmd::reframeCells(m_range.m_r0, m_range.m_r1, colIndeces, step,
                             TApp::instance()->getXsheetCmdContext(), blank);
  if (rows < 0) return;

  // select reframed range
  selectCells(m_range.m_r0, m_range.m_c0, m_range.m_r0 + rows - 1,
              m_range.m_c1);
}

void TColumnSelection::reframeWithEmptyInbetweens() {
  if (isEmpty()) return;

  int rowCount =
      TApp::instance()->getCurrentXsheet()->getXsheet()->getFrameCount();
  std::vector<int> colIndeces;
  std::set<int>::const_iterator it;
  for (it = m_indices.begin(); it != m_indices.end(); it++)
    colIndeces.push_back(*it);

  if (!m_reframePopup) m_reframePopup = new ReframePopup();

  // check if the reframe popup should show the "insert blank" field.
  // The field will be hidden when;
  // 1) selected columns contain blank cell, OR
  // 2) for each column, all contained cells are identical
  bool showInsertBlankField = !hasBlankOrAllIdentical(
      TApp::instance()->getCurrentXsheet()->getXsheet(), colIndeces);

  m_reframePopup->showInsertBlankField(showInsertBlankField);

  int ret = m_reframePopup->exec();
  if (ret == QDialog::Rejected) return;

  int step, blank;
  m_reframePopup->getValues(step, blank);

  TCellCmd::reframeCells(0, rowCount - 1, colIndeces, step,
                         TApp::instance()->getXsheetCmdContext(), blank);
}

//*********************************************************************************
//    Reset Step Cells  command
//*********************************************************************************

void TCellSelection::resetStepCells() {
  if (isEmpty()) return;
  TCellCmd::resetStepCells(m_range.m_r0, m_range.m_c0, m_range.m_r1,
                           m_range.m_c1,
                           TApp::instance()->getXsheetCmdContext());
}

//*********************************************************************************
//    Increase Step Cells  command
//*********************************************************************************

void TCellSelection::increaseStepCells() {
  if (isEmpty()) {
    int row = TTool::getApplication()->getCurrentFrame()->getFrame();
    int col = TTool::getApplication()->getCurrentColumn()->getColumnIndex();
    TXsheet *xsh = TApp::instance()->getCurrentXsheet()->getXsheet();
    m_range.m_r0 = row;
    m_range.m_r1 = row;
    m_range.m_c0 = col;
    m_range.m_c1 = col;
    TXshCell cell;
    cell = xsh->getCell(row, col);
    if (cell.isEmpty()) return;
  }

  int r1 = m_range.m_r1;
  TCellCmd::increaseStepCells(m_range.m_r0, m_range.m_c0, r1, m_range.m_c1,
                              TApp::instance()->getXsheetCmdContext());

  if (r1 != m_range.m_r1) {
    m_range.m_r1 = r1;
    TApp::instance()->getCurrentSelection()->notifySelectionChanged();
  }
}

//*********************************************************************************
//    Decrease Step Cells  command
//*********************************************************************************

void TCellSelection::decreaseStepCells() {
  if (isEmpty()) {
    int row = TTool::getApplication()->getCurrentFrame()->getFrame();
    int col = TTool::getApplication()->getCurrentColumn()->getColumnIndex();
    int r1  = row;
    TXsheet *xsh = TApp::instance()->getCurrentXsheet()->getXsheet();
    TXshCell cell;
    TXshCell nextCell;
    bool sameCells = true;
    cell           = xsh->getCell(row, col);
    if (cell.isEmpty()) return;

    for (int i = 1; sameCells; i++) {
      nextCell = xsh->getCell(row + i, col);
      if (nextCell.m_frameId == cell.m_frameId &&
          nextCell.m_level == cell.m_level) {
        r1 = row + i;
      } else
        sameCells = false;
    }
    m_range.m_r0 = row;
    m_range.m_r1 = r1;
    m_range.m_c0 = col;
    m_range.m_c1 = col;
    TApp::instance()->getCurrentSelection()->notifySelectionChanged();
  }

  int r1 = m_range.m_r1;
  TCellCmd::decreaseStepCells(m_range.m_r0, m_range.m_c0, r1, m_range.m_c1,
                              TApp::instance()->getXsheetCmdContext());

  if (r1 != m_range.m_r1) {
    m_range.m_r1 = r1;
    TApp::instance()->getCurrentSelection()->notifySelectionChanged();
  }
}

//*********************************************************************************
//    Set Keyframes  command
//*********************************************************************************

void TCellSelection::setKeyframes() {
  if (isEmpty()) return;
  TKeyframeCmd::toggleKeyframe(m_range.m_r0, m_range.m_c0,
                               TApp::instance()->getXsheetCmdContext());
}

//*********************************************************************************
//    Clone Level  command
//*********************************************************************************

namespace {

struct CloneExistsFunc final : public OverwriteDialog::ExistsFunc {
  ToonzScene *m_scene;

public:
  CloneExistsFunc(ToonzScene *scene) : m_scene(scene) {}

  QString conflictString(const TFilePath &fp) const override {
    return OverwriteDialog::tr(
               "Level \"%1\" already exists.\n\nWhat do you want to do?")
        .arg(QString::fromStdWString(fp.withoutParentDir().getWideString()));
  }

  bool operator()(const TFilePath &fp) const override {
    return TSystem::doesExistFileOrLevel(fp) ||
           m_scene->getLevelSet()->getLevel(*m_scene, fp);
  }
};

//-----------------------------------------------------------------------------

class LevelNamePopup final : public DVGui::Dialog {
  DVGui::LineEdit *m_name;
  QPushButton *m_ok, *m_cancel;

public:
  LevelNamePopup(const std::wstring &defaultLevelName)
      : DVGui::Dialog(TApp::instance()->getMainWindow(), true, true,
                      "Clone Level") {
    setWindowTitle(
        QObject::tr("Clone Level", "CloneLevelUndo::LevelNamePopup"));

    beginHLayout();

    QLabel *label = new QLabel(
        QObject::tr("Level Name:", "CloneLevelUndo::LevelNamePopup"));
    addWidget(label);

    m_name = new DVGui::LineEdit;
    addWidget(m_name);

    m_name->setText(QString::fromStdWString(defaultLevelName));

    endHLayout();

    m_ok     = new QPushButton(QObject::tr("Ok"));
    m_cancel = new QPushButton(QObject::tr("Cancel"));
    addButtonBarWidget(m_ok, m_cancel);

    m_ok->setDefault(true);

    connect(m_ok, SIGNAL(clicked()), this, SLOT(accept()));
    connect(m_cancel, SIGNAL(clicked()), this, SLOT(reject()));
  }

  QString getName() const { return m_name->text(); }
};

//-----------------------------------------------------------------------------

bool chooseLevelName(TFilePath &fp) {
  std::unique_ptr<LevelNamePopup> levelNamePopup(
      new LevelNamePopup(fp.getWideName()));
  if (levelNamePopup->exec() == QDialog::Accepted) {
    const QString &levelName = levelNamePopup->getName();

    if (isValidFileName_message(levelName) &&
        !isReservedFileName_message(levelName)) {
      fp = fp.withName(levelName.toStdWString());
      return true;
    }
  }

  return false;
}

//-----------------------------------------------------------------------------

bool chooseOverwrite(OverwriteDialog *dialog, TFilePath &dstPath,
                     TXshSimpleLevel *&dstSl) {
  ToonzScene *scene = TApp::instance()->getCurrentScene()->getScene();
  CloneExistsFunc exists(scene);

  OverwriteDialog::Resolution acceptedRes = OverwriteDialog::ALL_RESOLUTIONS;

  TXshLevel *xl = scene->getLevelSet()->getLevel(*scene, dstPath);
  if (xl)
    acceptedRes =
        OverwriteDialog::Resolution(acceptedRes & ~OverwriteDialog::OVERWRITE);

  // Apply user's decision
  switch (dialog->execute(dstPath, exists, acceptedRes,
                          OverwriteDialog::APPLY_TO_ALL_FLAG)) {
  default:
    return false;

  case OverwriteDialog::KEEP_OLD:
    // Load the level at the preferred clone path
    if (!xl) xl = scene->loadLevel(dstPath);  // Hard load - from disk

    assert(xl);
    dstSl = xl->getSimpleLevel();
    break;

  case OverwriteDialog::OVERWRITE:
    assert(!xl);
    break;

  case OverwriteDialog::RENAME:
    break;
  }

  return true;
}

//-----------------------------------------------------------------------------

}  // namespace

//-----------------------------------------------------------------------------

void TCellSelection::cloneLevel() {
  if (isEmpty()) return;
  const TXsheetCmdContext &ctx = TApp::instance()->getXsheetCmdContext();
  ToonzScene *scene            = ctx.scene->getScene();

  std::vector<TLevelCmd::TLevelClone> clones = TLevelCmd::getLevelsToClone(
      m_range.m_r0, m_range.m_c0, m_range.m_r1, m_range.m_c1, ctx);
  const bool askCloneName = clones.size() == 1;

  std::unique_ptr<OverwriteDialog> dialog;
  CloneExistsFunc exists(scene);

  std::vector<TLevelCmd::TLevelClone> chosen;
  for (TLevelCmd::TLevelClone &clone : clones) {
    if (clone.level->getPath().isUneditable()) continue;

    // Ask user to suggest an appropriate level name
    if (askCloneName && !chooseLevelName(clone.path)) continue;

    // Get a unique level path
    if (exists(clone.path)) {
      if (!dialog) dialog.reset(new OverwriteDialog);
      if (!chooseOverwrite(dialog.get(), clone.path, clone.existing)) continue;
    }
    chosen.push_back(clone);
  }

  TLevelCmd::cloneLevels(m_range.m_r0, m_range.m_c0, m_range.m_r1, m_range.m_c1,
                         chosen, ctx);
}

//=============================================================================

void TCellSelection::shiftKeyframes(int direction) {
  if (isEmpty() || areAllColSelectedLocked()) return;

  TUndoScopedBlock undoBlock;
  for (int col = m_range.m_c0; col <= m_range.m_c1; col++)
    TKeyframeCmd::shiftKeyframesFrom(m_range.m_r0, col, col,
                                     m_range.getRowCount() * direction,
                                     TApp::instance()->getXsheetCmdContext());
}
