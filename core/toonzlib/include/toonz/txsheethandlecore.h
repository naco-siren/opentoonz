#pragma once

#ifndef TXSHEETHANDLECORE_H
#define TXSHEETHANDLECORE_H

#include "tcommon.h"
#include "tlistenerlist.h"

#include <functional>

#undef DVAPI
#undef DVVAR
#ifdef TOONZLIB_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

// The current xsheet without Qt (step 16c of doc/nexttoonz_core_noqt.md, decision
// Q16-A (b)): the state and what changes it; what was a Qt signal is an
// event for the listeners (tlistenerlist.h: called at once, after the state
// changed, in the order they were added). The interface uses the Qt class
// of the old name, TXsheetHandle (toonz/txsheethandle.h, toonzqt), which is one of these
// and emits the signals as before.

class TXsheet;

class DVAPI TXsheetHandleCore {
public:
  enum class Event {
    XsheetSwitched,
    XsheetChanged,
    XsheetSoundChanged,
    XsheetCameraChange,  //!< the value: the camera index
    ZoomScaleChanged
  };
  typedef std::function<void(Event event, int value)> Listener;

  TXsheetHandleCore();
  virtual ~TXsheetHandleCore();

  int addListener(Listener listener) {
    return m_listeners.add(std::move(listener));
  }
  void removeListener(int id) { m_listeners.remove(id); }

  TXsheet *getXsheet() const;
  void setXsheet(TXsheet *xsheet);

  void notifyXsheetChanged() { m_listeners.notify(Event::XsheetChanged, 0); }
  void notifyXsheetSwitched() { m_listeners.notify(Event::XsheetSwitched, 0); }
  void notifyXsheetSoundChanged() {
    m_listeners.notify(Event::XsheetSoundChanged, 0);
  }
  void changeXsheetCamera(int index) {
    m_listeners.notify(Event::XsheetCameraChange, index);
  }
  void notifyZoomScaleChanged(int factor) {
    m_zoomFactor = factor;
    m_listeners.notify(Event::ZoomScaleChanged, 0);
  }
  int getZoomFactor() { return m_zoomFactor; }

private:
  TXsheet *m_xsheet;
  int m_zoomFactor;
  TListenerList<Event, int> m_listeners;
};

#endif
