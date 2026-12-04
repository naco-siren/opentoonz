#pragma once

#ifndef TXSHEETHANDLE_H
#define TXSHEETHANDLE_H

#include "toonz/txsheethandlecore.h"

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

// The current xsheet for the interface (step 16c of doc/nexttoonz_core_noqt.md,
// decision Q16-A (b)): TXsheetHandleCore (toonz/txsheethandlecore.h, toonzlib, no Qt) with
// the Qt signals TXsheetHandle always had, emitted by a listener this object adds
// to itself first, so at the same moments and in the same order as
// before. Every handle the program makes is one of these (the core takes
// and gives TXsheetHandleCore; qtHandle() turns one back, toonzqt/qthandle.h).

class DVAPI TXsheetHandle final : public QObject, public TXsheetHandleCore {
  Q_OBJECT

public:
  TXsheetHandle();
  ~TXsheetHandle();

signals:
  void xsheetSwitched();
  void xsheetChanged();
  void xsheetSoundChanged();
  void xsheetCameraChange(int);
  void zoomScaleChanged();
};

#endif
