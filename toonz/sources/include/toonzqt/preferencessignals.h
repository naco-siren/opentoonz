#pragma once

#ifndef PREFERENCESSIGNALS_H
#define PREFERENCESSIGNALS_H

// The preferences' changes as Qt signals, for the interface (step 15d of
// doc/nexttoonz_core_noqt.md): Preferences tells its listeners
// (Preferences::addListener); this object is one of them and emits the
// signals Preferences itself emitted before, with the same names.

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

class DVAPI PreferencesSignals final : public QObject {
  Q_OBJECT

  PreferencesSignals();

public:
  //! Made, and listening to Preferences, the first time it is asked for;
  //! never destroyed (Preferences may still be set while the program ends).
  static PreferencesSignals *instance();

signals:
  void stopAutoSave();
  void startAutoSave();
  void autoSavePeriodChanged();
  void fillOnlySaveboxChanged(bool enabled);
};

#endif
