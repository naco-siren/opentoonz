
#include "timestretchpopup.h"

// Tnz6 includes
#include "cellselection.h"
#include "tapp.h"
#include "menubarcommandids.h"

// TnzQt includes
#include "toonzqt/tselectionhandle.h"

// TnzLib includes
#include "toonz/tscenehandle.h"
#include "toonz/txsheet.h"
#include "toonz/tcellcmd.h"
#include "toonz/txsheethandle.h"
#include "toonz/txshcell.h"
#include "toonz/txshcolumn.h"

// Qt includes
#include <QPushButton>
#include <QLabel>
#include <QHBoxLayout>
#include <QComboBox>
#include <QMainWindow>

//=============================================================================
// TimeStretch
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
namespace {
//-----------------------------------------------------------------------------

void timeStretch(int newRange, TimeStretchPopup::STRETCH_TYPE type) {
  TApp *app       = TApp::instance();
  TXsheet *xsheet = app->getCurrentXsheet()->getXsheet();
  if (type == TimeStretchPopup::eWholeXsheet) {
    TCellCmd::timeStretch(0, 0, xsheet->getFrameCount() - 1,
                          xsheet->getColumnCount() - 1, newRange, 0, -1,
                          app->getXsheetCmdContext());
    return;
  }

  TCellSelection *selection = dynamic_cast<TCellSelection *>(
      app->getCurrentSelection()->getSelection());
  if (!selection) {
    DVGui::error(QObject::tr("The current selection is invalid."));
    return;
  }
  int r0, c0, r1, c1;
  selection->getSelectedCells(r0, c0, r1, c1);
  if (type == TimeStretchPopup::eRegion)
    TCellCmd::timeStretch(r0, c0, r1, c1, newRange, c0, c1,
                          app->getXsheetCmdContext());
  else
    TCellCmd::timeStretch(r0, 0, r1, xsheet->getColumnCount() - 1, newRange, c0,
                          c1, app->getXsheetCmdContext());
}

//-----------------------------------------------------------------------------
}  // namespace
//-----------------------------------------------------------------------------

//=============================================================================
// TimeStretchPopup
//-----------------------------------------------------------------------------

TimeStretchPopup::TimeStretchPopup()
    : Dialog(TApp::instance()->getMainWindow(), true, true, "TimeStretch")
    , m_currentStretchType(eRegion) {
  setModal(false);
  setWindowTitle(tr("Time Stretch"));

  beginVLayout();

  m_stretchType = new QComboBox(this);
  m_stretchType->setFixedHeight(DVGui::WidgetHeight);
  QStringList viewType;
  viewType << tr("Selected Cells") << tr("Selected Frame Range")
           << tr("Whole Xsheet");
  m_stretchType->addItems(viewType);
  connect(m_stretchType, SIGNAL(currentIndexChanged(int)),
          SLOT(setCurrentStretchType(int)));
  addWidget(tr("Stretch:"), m_stretchType);

  QHBoxLayout *rangeLayout = new QHBoxLayout(this);
  m_oldRange               = new QLabel("0", this);
  m_oldRange->setFixedSize(43, DVGui::WidgetHeight);
  rangeLayout->addWidget(m_oldRange);
  rangeLayout->addSpacing(10);
  m_newRangeFld = new DVGui::IntLineEdit(this);
  rangeLayout->addWidget(new QLabel(tr("New Range:")), 1, Qt::AlignRight);
  rangeLayout->addWidget(m_newRangeFld, 0, Qt::AlignRight);
  addLayout(tr("Old Range:"), rangeLayout);

  endVLayout();

  m_okBtn = new QPushButton(tr("Stretch"), this);
  m_okBtn->setDefault(true);
  m_cancelBtn = new QPushButton(tr("Cancel"), this);
  bool ret    = connect(m_okBtn, SIGNAL(clicked()), this, SLOT(stretch()));
  ret = ret && connect(m_cancelBtn, SIGNAL(clicked()), this, SLOT(reject()));
  assert(ret);

  addButtonBarWidget(m_okBtn, m_cancelBtn);
}

//-------------------------------------------------------------------

void TimeStretchPopup::showEvent(QShowEvent *) {
  TSelectionHandle *selectionHandle = TApp::instance()->getCurrentSelection();
  bool ret = connect(selectionHandle, SIGNAL(selectionChanged(TSelection *)),
                     this, SLOT(updateValues(TSelection *)));
  ret = ret && connect(selectionHandle,
                       SIGNAL(selectionSwitched(TSelection *, TSelection *)),
                       this, SLOT(updateValues(TSelection *, TSelection *)));
  TXsheetHandle *xsheetHandle = TApp::instance()->getCurrentXsheet();
  ret = ret && connect(xsheetHandle, SIGNAL(xsheetChanged()), this,
                       SLOT(updateValues()));
  assert(ret);
  updateValues(selectionHandle->getSelection());
}

//-------------------------------------------------------------------

void TimeStretchPopup::hideEvent(QHideEvent *e) {
  TSelectionHandle *selectionHandle = TApp::instance()->getCurrentSelection();
  bool ret = disconnect(selectionHandle, SIGNAL(selectionChanged(TSelection *)),
                        this, SLOT(updateValues(TSelection *)));
  ret = ret && connect(selectionHandle,
                       SIGNAL(selectionSwitched(TSelection *, TSelection *)),
                       this, SLOT(updateValues(TSelection *, TSelection *)));
  TXsheetHandle *xsheetHandle = TApp::instance()->getCurrentXsheet();
  ret = ret && disconnect(xsheetHandle, SIGNAL(xsheetChanged()), this,
                          SLOT(updateValues()));
  assert(ret);
  Dialog::hideEvent(e);
}
//-------------------------------------------------------------------

void TimeStretchPopup::updateValues() {
  updateValues(TApp::instance()->getCurrentSelection()->getSelection());
}

//-------------------------------------------------------------------

void TimeStretchPopup::updateValues(TSelection *selection) {
  int from = 0, to = 0, newRange = 0;
  if (m_currentStretchType == eWholeXsheet) {
    TXsheet *xsheet = TApp::instance()->getCurrentXsheet()->getXsheet();
    newRange        = xsheet->getFrameCount();
  } else {
    TCellSelection *cellCelection = dynamic_cast<TCellSelection *>(selection);
    if (cellCelection) {
      int c0, c1;
      cellCelection->getSelectedCells(from, c0, to, c1);
      newRange = to - from + 1;
    }
  }

  m_newRangeFld->setText(QString::number(newRange));
  m_oldRange->setText(QString::number(newRange));
}

//-------------------------------------------------------------------

void TimeStretchPopup::setCurrentStretchType(int index) {
  if (m_currentStretchType == STRETCH_TYPE(index)) return;
  m_currentStretchType = STRETCH_TYPE(index);
  updateValues();
}

//-------------------------------------------------------------------

void TimeStretchPopup::stretch() {
  timeStretch(m_newRangeFld->text().toInt(), m_currentStretchType);
  accept();
}
