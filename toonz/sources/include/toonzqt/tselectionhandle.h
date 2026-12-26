#pragma once

#ifndef TSELECTIONHANDLE_H
#define TSELECTIONHANDLE_H

#include "toonz/tselectionhandlecore.h"
#include "toonzqt/menubarcommand.h"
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

// forward declaration
class TSelection;

//=============================================================================
// TSelectionHandle
//-----------------------------------------------------------------------------

//! The current selection for the interface: TSelectionHandleCore (no Qt) with
//! the Qt signals this class always had, emitted by a listener it adds to
//! itself first. The Qt program's current one (also the core's
//! TSelectionHandleCore::getCurrent()) is always one of these.
class DVAPI TSelectionHandle final : public QObject,
                                     public TSelectionHandleCore {
  Q_OBJECT

public:
  TSelectionHandle();
  ~TSelectionHandle();

  static TSelectionHandle *getCurrent();

signals:
  void selectionSwitched(TSelection *oldSelection, TSelection *newSelection);
  void selectionChanged(TSelection *selection);
};

#endif  // TSELECTIONHANDLE_H
