#pragma once

#ifndef TONIONSKINMASKHANDLE_H
#define TONIONSKINMASKHANDLE_H

#include "toonz/tonionskinmaskhandlecore.h"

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

// The onion skin mask for the interface (step 16c of doc/nexttoonz_core_noqt.md,
// decision Q16-A (b)): TOnionSkinMaskHandleCore (toonz/tonionskinmaskhandlecore.h, toonzlib, no Qt) with
// the Qt signals TOnionSkinMaskHandle always had, emitted by a listener this object adds
// to itself first, so at the same moments and in the same order as
// before. Every handle the program makes is one of these (the core takes
// and gives TOnionSkinMaskHandleCore; qtHandle() turns one back, toonzqt/qthandle.h).

class DVAPI TOnionSkinMaskHandle final : public QObject,
                                         public TOnionSkinMaskHandleCore {
  Q_OBJECT

public:
  TOnionSkinMaskHandle();
  ~TOnionSkinMaskHandle();

signals:
  void onionSkinMaskChanged();
  void onionSkinMaskSwitched();
};

#endif
