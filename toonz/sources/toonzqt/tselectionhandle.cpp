#include "toonzqt/tselectionhandle.h"

namespace {

// The core's current handle is the interface's.
const bool makerIsSet = [] {
  TSelectionHandleCore::setMaker([]() -> TSelectionHandleCore * {
    static TSelectionHandle currentSelection;
    return &currentSelection;
  });
  return true;
}();

}  // namespace

//=============================================================================
// TSelectionHandle
//-----------------------------------------------------------------------------

TSelectionHandle::TSelectionHandle() {
  addListener(
      [this](Event event, TSelection *oldSelection, TSelection *selection) {
        switch (event) {
        case Event::SelectionSwitched:
          emit selectionSwitched(oldSelection, selection);
          break;
        case Event::SelectionChanged:
          emit selectionChanged(selection);
          break;
        }
      });
}

//-----------------------------------------------------------------------------

TSelectionHandle::~TSelectionHandle() {}

//-----------------------------------------------------------------------------

TSelectionHandle *TSelectionHandle::getCurrent() {
  return static_cast<TSelectionHandle *>(TSelectionHandleCore::getCurrent());
}
