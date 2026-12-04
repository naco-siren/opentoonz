#pragma once

#ifndef TFXHANDLE_H
#define TFXHANDLE_H

#include "toonz/tfxhandlecore.h"

#include <QObject>
#include <QString>

#undef DVAPI
#undef DVVAR
#ifdef TOONZQT_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

// The current fx for the interface (step 16c of doc/nexttoonz_core_noqt.md,
// decision Q16-A (b)): TFxHandleCore (toonz/tfxhandlecore.h, toonzlib, no Qt) with
// the Qt signals TFxHandle always had, emitted by a listener this object adds
// to itself first, so at the same moments and in the same order as
// before. Every handle the program makes is one of these (the core takes
// and gives TFxHandleCore; qtHandle() turns one back, toonzqt/qthandle.h).

class DVAPI TFxHandle final : public QObject, public TFxHandleCore {
  Q_OBJECT

  // the interface's: the last "Insert/Add/Replace Fx" command
  QString m_previousActionString;

public:
  TFxHandle();
  ~TFxHandle();

  void setPreviousActionString(QString str) { m_previousActionString = str; }
  QString getPreviousActionString() { return m_previousActionString; }

public slots:
  void onColumnChanged();

signals:
  void fxSwitched();
  void fxChanged();
  void fxPresetSaved();
  void fxPresetRemoved();
  void fxSettingsShouldBeSwitched();
};

#endif
