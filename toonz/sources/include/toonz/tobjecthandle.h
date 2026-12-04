#pragma once

#ifndef TOBJECTHANDLE_H
#define TOBJECTHANDLE_H

#include "toonz/tobjecthandlecore.h"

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

// The current stage object for the interface (step 16c of doc/nexttoonz_core_noqt.md,
// decision Q16-A (b)): TObjectHandleCore (toonz/tobjecthandlecore.h, toonzlib, no Qt) with
// the Qt signals TObjectHandle always had, emitted by a listener this object adds
// to itself first, so at the same moments and in the same order as
// before. Every handle the program makes is one of these (the core takes
// and gives TObjectHandleCore; qtHandle() turns one back, toonzqt/qthandle.h).

class DVAPI TObjectHandle final : public QObject, public TObjectHandleCore {
  Q_OBJECT

public:
  TObjectHandle();
  ~TObjectHandle();

signals:
  void objectSwitched();
  void objectChanged(bool isDragging);
  void splineChanged();

public slots:
  void commitSplineChanges() { TObjectHandleCore::commitSplineChanges(); }
};

#endif
