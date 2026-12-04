#pragma once

#ifndef TUNDOMANAGERSIGNALS_H
#define TUNDOMANAGERSIGNALS_H

// The undo manager's changes as Qt signals, for the interface (step 16b of
// doc/nexttoonz_core_noqt.md): TUndoManager tells its listeners
// (TUndoManager::addListener); this object is one of them and emits the
// signals TUndoManager itself emitted before, with the same names.

#include "tcommon.h"

#include <QObject>

#undef DVAPI
#undef DVVAR
#ifdef TOONZQT_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

class DVAPI TUndoManagerSignals final : public QObject {
  Q_OBJECT

  TUndoManagerSignals();

public:
  //! Made, and listening to the undo manager, the first time it is asked
  //! for; never destroyed (undos may still be added while the program ends).
  static TUndoManagerSignals *instance();

signals:
  void historyChanged();
  void somethingChanged();
};

#endif
