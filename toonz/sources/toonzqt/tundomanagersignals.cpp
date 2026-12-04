// The undo manager's changes as Qt signals (tundomanagersignals.h, step 16b).

#include "toonzqt/tundomanagersignals.h"

#include "tundo.h"

TUndoManagerSignals::TUndoManagerSignals() {
  TUndoManager::manager()->addListener([this](TUndoManager::Event event) {
    switch (event) {
    case TUndoManager::Event::HistoryChanged:
      emit historyChanged();
      break;
    case TUndoManager::Event::SomethingChanged:
      emit somethingChanged();
      break;
    }
  });
}

TUndoManagerSignals *TUndoManagerSignals::instance() {
  static TUndoManagerSignals *signals_ = new TUndoManagerSignals();
  return signals_;
}
