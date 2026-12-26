#include "toonz/tselection.h"
#include "toonz/tselectionhandlecore.h"

//=============================================================================
// TSelection
//-----------------------------------------------------------------------------

TSelection::TSelection() : m_view(0) {}

//-----------------------------------------------------------------------------

TSelection::~TSelection() {}

//-----------------------------------------------------------------------------

void TSelection::makeCurrent() {
  TSelectionHandleCore::getCurrent()->setSelection(this);
}

//-----------------------------------------------------------------------------

void TSelection::makeNotCurrent() {
  TSelectionHandleCore *sh = TSelectionHandleCore::getCurrent();
  if (sh->getSelection() == this) sh->setSelection(0);
}

//-----------------------------------------------------------------------------

TSelection *TSelection::getCurrent() {
  return TSelectionHandleCore::getCurrent()->getSelection();
}

//-----------------------------------------------------------------------------

void TSelection::setCurrent(TSelection *selection) {
  TSelectionHandleCore::getCurrent()->setSelection(selection);
}

//-----------------------------------------------------------------------------

void TSelection::enableCommand(CommandId cmdId,
                               CommandHandlerInterface *handler) {
  TSelectionHandleCore::getCurrent()->enableCommand(cmdId, handler);
}

//-----------------------------------------------------------------------------

void TSelection::notifyView() {
  if (m_view) m_view->onSelectionChanged();
}
