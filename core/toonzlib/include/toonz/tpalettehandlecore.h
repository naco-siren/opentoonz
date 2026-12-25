#pragma once

#ifndef TPALETTEHANDLECORE_H
#define TPALETTEHANDLECORE_H

// TnzCore includes
#include "tcommon.h"
#include "tlistenerlist.h"
#include "tpalette.h"

#include <functional>
#include <vector>

#undef DVAPI
#undef DVVAR
#ifdef TOONZLIB_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

// The current palette and style without Qt (step 16c of doc/nexttoonz_core_noqt.md, decision
// Q16-A (b)): the state and what changes it; what was a Qt signal is an
// event for the listeners (tlistenerlist.h: called at once, after the state
// changed, in the order they were added). The interface uses the Qt class
// of the old name, TPaletteHandle (toonz/tpalettehandle.h, toonzqt), which is one of these
// and emits the signals as before.
//
// A handle tells some changes to the handles it broadcasts to (itself, and
// whatever PaletteController connects): what the Qt signals broadcast*
// connected to the receivers' signals did, in the order of connecting.
class DVAPI TPaletteHandleCore {
public:
  enum class Event {
    PaletteSwitched,
    PaletteChanged,
    PaletteTitleChanged,
    ColorStyleSwitched,
    ColorStyleChanged,  //!< the value: whether the style is being dragged
    ColorStyleChangedOnMouseRelease,
    PaletteDirtyFlagChanged,
    PaletteLockChanged,
    // what this handle broadcasts (before its receivers are told)
    BroadcastPaletteChanged,
    BroadcastPaletteTitleChanged,
    BroadcastColorStyleSwitched,
    BroadcastColorStyleChanged,  //!< the value: as ColorStyleChanged
    BroadcastColorStyleChangedOnMouseRelease
  };
  typedef std::function<void(Event event, bool value)> Listener;

  TPaletteHandleCore();
  virtual ~TPaletteHandleCore();

  int addListener(Listener listener) {
    return m_listeners.add(std::move(listener));
  }
  void removeListener(int id) { m_listeners.remove(id); }
  //! Before every other listener (PaletteControllerCore's own reactions).
  int addListenerFirst(Listener listener) {
    return m_listeners.addFront(std::move(listener));
  }

  TPalette *getPalette() const;

  int getStyleIndex() const;

  int getStyleParamIndex() const;

  TColorStyle *getStyle() const;

  void setPalette(TPalette *palette, int styleIndex = -1);

  void setStyleIndex(int index, bool forceEmit = false);

  void setStyleParamIndex(int index);

public:
  void notifyPaletteSwitched() { notify(Event::PaletteSwitched); }
  void notifyPaletteChanged();
  void notifyPaletteTitleChanged();
  void notifyColorStyleSwitched();
  // unchange the dirty flag when undo operation
  void notifyColorStyleChanged(bool onDragging   = true,
                               bool setDirtyFlag = true);
  void notifyPaletteDirtyFlagChanged() { notify(Event::PaletteDirtyFlagChanged); }
  void notifyPaletteLockChanged() { notify(Event::PaletteLockChanged); }

  void toggleAutopaint();

private:
  friend class PaletteControllerCore;
  //! From now on, what this handle broadcasts is also told to the receiver
  //! (as a Qt connection: twice if connected twice).
  bool connectBroadcasts(TPaletteHandleCore *receiver);
  //! Undoes every connectBroadcasts to the receiver.
  bool disconnectBroadcasts(TPaletteHandleCore *receiver);

  bool notify(Event event, bool value = false) {
    return m_listeners.notify(event, value);
  }
  //! False if a listener destroyed this handle.
  bool broadcast(Event broadcastEvent, Event event, bool value = false);

  TPalette *m_palette;

  int m_styleIndex;
  int m_styleParamIndex;

  TListenerList<Event, bool> m_listeners;
  std::vector<TPaletteHandleCore *> m_receivers;  // the order of connecting
  std::vector<TPaletteHandleCore *> m_sources;    // who broadcasts to this
};

#endif
