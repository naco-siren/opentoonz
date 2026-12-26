

#include "keyframeselection.h"

// Tnz6 includes
#include "keyframedata.h"
#include "cellkeyframedata.h"
#include "tapp.h"
#include "menubarcommandids.h"

// TnzQt includes
#include "toonzqt/menubarcommand.h"

// TnzLib includes
#include "toonz/tkeyframecmd.h"
#include "toonz/txsheethandle.h"

// Qt includes
#include <QApplication>
#include <QClipboard>

//=============================================================================
// TKeyframeSelection
//-----------------------------------------------------------------------------

void TKeyframeSelection::enableCommands() {
  enableCommand(this, MI_Copy, &TKeyframeSelection::copyKeyframes);
  enableCommand(this, MI_Paste, &TKeyframeSelection::pasteKeyframes);
  enableCommand(this, MI_Cut, &TKeyframeSelection::cutKeyframes);
  enableCommand(this, MI_Clear, &TKeyframeSelection::deleteKeyframes);
  enableCommand(this, MI_ShiftKeyframesDown,
                &TKeyframeSelection::shiftKeyframesDown);
  enableCommand(this, MI_ShiftKeyframesUp,
                &TKeyframeSelection::shiftKeyframesUp);
}

//-----------------------------------------------------------------------------

int TKeyframeSelection::getFirstRow() const {
  if (isEmpty()) return 0;
  return m_positions.begin()->first;
}

//-----------------------------------------------------------------------------

void TKeyframeSelection::unselectLockedColumn() {
  TKeyframeCmd::removeLockedColumns(
      m_positions, TApp::instance()->getCurrentXsheet()->getXsheet());
}

//-----------------------------------------------------------------------------

bool TKeyframeSelection::select(const TSelection *s) {
  if (const TKeyframeSelection *ss =
          dynamic_cast<const TKeyframeSelection *>(s)) {
    std::set<Position> pos(ss->m_positions);
    m_positions.swap(pos);
    makeCurrent();
    return true;
  } else
    return false;
}

//-----------------------------------------------------------------------------

void TKeyframeSelection::copyKeyframes() {
  if (isEmpty()) return;
  TKeyframeData *data = new TKeyframeData();
  data->setKeyframes(m_positions,
                     TApp::instance()->getCurrentXsheet()->getXsheet());
  QApplication::clipboard()->setMimeData(data, QClipboard::Clipboard);
}

//-----------------------------------------------------------------------------

void TKeyframeSelection::pasteKeyframes() {
  pasteKeyframesWithShift(0, 0, 0, -1);
}

//-----------------------------------------------------------------------------

void TKeyframeSelection::deleteKeyframes() {
  deleteKeyframesWithShift(0, 0, 0, -1);
}

//-----------------------------------------------------------------------------

void TKeyframeSelection::cutKeyframes() {
  copyKeyframes();
  deleteKeyframes();
}

//-----------------------------------------------------------------------------

void TKeyframeSelection::shiftKeyframes(int direction) {
  copyKeyframes();
  TKeyframeCmd::shiftKeyframes(m_positions, direction,
                               TApp::instance()->getXsheetCmdContext());
}

//-----------------------------------------------------------------------------

void TKeyframeSelection::pasteKeyframesWithShift(int r0, int r1, int c0,
                                                 int c1) {
  const QMimeData *mimeData = QApplication::clipboard()->mimeData();
  const TKeyframeData *data = dynamic_cast<const TKeyframeData *>(mimeData);
  if (!data)
    if (auto both = dynamic_cast<const TCellKeyframeData *>(mimeData))
      data = both->getKeyframeData();
  if (!data) return;

  TKeyframeCmd::pasteKeyframes(*data, m_positions, {r0, r1, c0, c1},
                               TApp::instance()->getXsheetCmdContext());
}

//-----------------------------------------------------------------------------

void TKeyframeSelection::deleteKeyframesWithShift(int r0, int r1, int c0,
                                                  int c1) {
  unselectLockedColumn();
  if (isEmpty()) return;
  const std::set<Position> positions(m_positions);
  m_positions.clear();
  TKeyframeCmd::deleteKeyframes(positions, {r0, r1, c0, c1},
                                TApp::instance()->getXsheetCmdContext());
}
