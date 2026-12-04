#pragma once

#ifndef TXSHLEVELHANDLE_H
#define TXSHLEVELHANDLE_H

#include "toonz/txshlevelhandlecore.h"

#include <QMetaType>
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

// The current level for the interface (step 16c of doc/nexttoonz_core_noqt.md,
// decision Q16-A (b)): TXshLevelHandleCore (toonz/txshlevelhandlecore.h, toonzlib, no Qt) with
// the Qt signals TXshLevelHandle always had, emitted by a listener this object adds
// to itself first, so at the same moments and in the same order as
// before. Every handle the program makes is one of these (the core takes
// and gives TXshLevelHandleCore; qtHandle() turns one back, toonzqt/qthandle.h).

class DVAPI TXshLevelHandle final : public QObject, public TXshLevelHandleCore {
  Q_OBJECT

public:
  TXshLevelHandle();
  ~TXshLevelHandle();

signals:
  // if the old level is deleted, oldLevel = 0
  void xshLevelSwitched(TXshLevel *oldLevel);
  void xshLevelChanged();
  void xshLevelViewChanged();
  void xshLevelTitleChanged();
  void xshCanvasSizeChanged();
};

// The level in the signals and slots of the interface: a pointer to a type
// that is no QObject since step 17c of doc/nexttoonz_core_noqt.md.
Q_DECLARE_OPAQUE_POINTER(TXshLevel *)
Q_DECLARE_METATYPE(TXshLevel *)

#endif
