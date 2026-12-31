#include "toonz/tselectionhandlecore.h"
#include "toonz/tselection.h"
#include "toonz/tcommandtable.h"

#include <algorithm>
#include <cassert>

//=============================================================================
// TSelectionHandleCore
//-----------------------------------------------------------------------------

TSelectionHandleCore::TSelectionHandleCore() { m_selectionStack.push_back(0); }

//-----------------------------------------------------------------------------

TSelectionHandleCore::~TSelectionHandleCore() {}

//-----------------------------------------------------------------------------

TSelection *TSelectionHandleCore::getSelection() const {
  return m_selectionStack.back();
}

//-----------------------------------------------------------------------------

void TSelectionHandleCore::setSelection(TSelection *selection) {
  if (getSelection() == selection) return;
  TSelection *oldSelection = getSelection();
  TCommandTable *commands  = TCommandTable::instance();
  if (oldSelection) {
    if (!oldSelection->keepItemsWhenFocusMovesTo(selection))
      oldSelection->selectNone();
    for (const std::string &id : m_enabledCommandIds)
      commands->setHandler(id.c_str(), 0);
    m_enabledCommandIds.clear();

    // the commands have their own names again
    for (const auto &name : oldSelection->alternativeCommandNames())
      commands->setText(name.first.c_str(), std::wstring());
  }
  m_selectionStack.back() = selection;
  if (selection) {
    selection->enableCommands();

    for (const auto &name : selection->alternativeCommandNames())
      commands->setText(name.first.c_str(), name.second);
  }
  m_listeners.notify(Event::SelectionSwitched, oldSelection, selection);
}

//-----------------------------------------------------------------------------

void TSelectionHandleCore::pushSelection() { m_selectionStack.push_back(0); }

//-----------------------------------------------------------------------------

void TSelectionHandleCore::popSelection() {
  if (m_selectionStack.size() > 1) m_selectionStack.pop_back();
  TSelection *selection = getSelection();
  if (selection) selection->enableCommands();
}

//-----------------------------------------------------------------------------

void TSelectionHandleCore::enableCommand(std::string cmdId,
                                         CommandHandlerInterface *handler) {
  TCommandTable::instance()->setHandler(cmdId.c_str(), handler);
  m_enabledCommandIds.push_back(cmdId);
}

//-----------------------------------------------------------------------------

bool TSelectionHandleCore::isCommandEnabled(const std::string &cmdId) const {
  return std::find(m_enabledCommandIds.begin(), m_enabledCommandIds.end(),
                   cmdId) != m_enabledCommandIds.end();
}

//-----------------------------------------------------------------------------

void TSelectionHandleCore::notifySelectionChanged() {
  TSelection *selection = getSelection();
  m_listeners.notify(Event::SelectionChanged, selection, selection);
}

//-----------------------------------------------------------------------------

namespace {
TSelectionHandleCore *(*currentMaker)() = nullptr;
TSelectionHandleCore *current           = nullptr;
}  // namespace

TSelectionHandleCore *TSelectionHandleCore::getCurrent() {
  if (!current)
    current = currentMaker ? currentMaker() : new TSelectionHandleCore();
  return current;
}

//-----------------------------------------------------------------------------

void TSelectionHandleCore::setMaker(TSelectionHandleCore *(*maker)()) {
  assert(!current);
  currentMaker = maker;
}
