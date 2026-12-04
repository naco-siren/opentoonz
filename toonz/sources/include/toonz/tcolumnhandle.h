#pragma once

#ifndef TCOLUMNHANDLE_H
#define TCOLUMNHANDLE_H

#include "toonz/tcolumnhandlecore.h"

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

// The current column for the interface (step 16c of doc/nexttoonz_core_noqt.md,
// decision Q16-A (b)): TColumnHandleCore (toonz/tcolumnhandlecore.h, toonzlib, no Qt) with
// the Qt signals TColumnHandle always had, emitted by a listener this object adds
// to itself first, so at the same moments and in the same order as
// before. Every handle the program makes is one of these (the core takes
// and gives TColumnHandleCore; qtHandle() turns one back, toonzqt/qthandle.h).

class DVAPI TColumnHandle final : public QObject, public TColumnHandleCore {
  Q_OBJECT

public:
  TColumnHandle();
  ~TColumnHandle();

signals:
  void columnIndexSwitched();
};

#endif
