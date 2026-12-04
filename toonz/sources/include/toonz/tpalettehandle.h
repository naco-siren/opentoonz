#pragma once

#ifndef TPALETTEHANDLE_H
#define TPALETTEHANDLE_H

#include "toonz/tpalettehandlecore.h"

// Qt includes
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

// The current palette and style for the interface (step 16c of doc/nexttoonz_core_noqt.md,
// decision Q16-A (b)): TPaletteHandleCore (toonz/tpalettehandlecore.h, toonzlib, no Qt) with
// the Qt signals TPaletteHandle always had, emitted by a listener this object adds
// to itself first, so at the same moments and in the same order as
// before. Every handle the program makes is one of these (the core takes
// and gives TPaletteHandleCore; qtHandle() turns one back, toonzqt/qthandle.h).

class DVAPI TPaletteHandle final : public QObject, public TPaletteHandleCore {
  Q_OBJECT

public:
  TPaletteHandle();
  ~TPaletteHandle();

signals:
  void paletteSwitched();
  void paletteChanged();
  void paletteTitleChanged();
  void colorStyleSwitched();
  void colorStyleChanged(bool);
  void colorStyleChangedOnMouseRelease();
  void paletteDirtyFlagChanged();
  void paletteLockChanged();

  // what this handle broadcasts to the receivers PaletteController
  // connects (in the core since step 16c; nothing connects to these)
  void broadcastPaletteChanged();
  void broadcastPaletteTitleChanged();
  void broadcastColorStyleSwitched();
  void broadcastColorStyleChanged(bool);
  void broadcastColorStyleChangedOnMouseRelease();
};

#endif
