#pragma once

#ifndef PALETTECONTROLLER_H
#define PALETTECONTROLLER_H

#include "toonz/palettecontrollercore.h"
#include "toonz/tpalettehandle.h"
#include "toonzqt/qthandle.h"

// Qt includes
#include <QColor>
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

//=============================================================================
// PaletteController
//-----------------------------------------------------------------------------

//! PaletteControllerCore for the interface (step 16d of
//! doc/nexttoonz_core_noqt.md): its palette handles are Qt ones
//! (TPaletteHandle), its getters give them as such, and it emits the
//! signals it always had.
class DVAPI PaletteController final : public QObject,
                                      public PaletteControllerCore {
  Q_OBJECT

public:
  PaletteController();
  ~PaletteController();

  TPaletteHandle *getCurrentLevelPalette() const {
    return qtHandle<TPaletteHandle>(
        PaletteControllerCore::getCurrentLevelPalette());
  }
  TPaletteHandle *getCurrentCleanupPalette() const {
    return qtHandle<TPaletteHandle>(
        PaletteControllerCore::getCurrentCleanupPalette());
  }
  TPaletteHandle *getCurrentPalette() const {
    return qtHandle<TPaletteHandle>(
        PaletteControllerCore::getCurrentPalette());
  }

  // the colour as the interface has it
  void notifyColorPassivePicked(const QColor &col) {
    emit colorPassivePicked(col);
  }

public slots:
  void editLevelPalette() { PaletteControllerCore::editLevelPalette(); }
  void editCleanupPalette() { PaletteControllerCore::editCleanupPalette(); }

signals:
  void colorAutoApplyEnabled(bool enabled);
  void colorSampleChanged(const TPixel32 &);

  // Signal to update the lock button of the palette viewer
  void checkPaletteLock();

  // used in the color model
  void colorPassivePicked(const QColor &);
  void stylePassivePicked(const int, const int, const int);
};

#endif  // PALETTECONTROLLER_H
