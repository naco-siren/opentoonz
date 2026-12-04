#pragma once

#ifndef TFXHANDLECORE_H
#define TFXHANDLECORE_H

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

// The current fx without Qt (step 16c of doc/nexttoonz_core_noqt.md, decision
// Q16-A (b)): the state and what changes it; what was a Qt signal is an
// event for the listeners (tlistenerlist.h: called at once, after the state
// changed, in the order they were added). The interface uses the Qt class
// of the old name, TFxHandle (toonz/tfxhandle.h, toonzqt), which is one of these
// and emits the signals as before.

class TFx;

class DVAPI TFxHandleCore {
public:
  enum class Event {
    FxSwitched,
    FxChanged,
    FxPresetSaved,
    FxPresetRemoved,
    FxSettingsShouldBeSwitched
  };
  typedef std::function<void(Event event)> Listener;

  TFxHandleCore();
  virtual ~TFxHandleCore();

  int addListener(Listener listener) {
    return m_listeners.add(std::move(listener));
  }
  void removeListener(int id) { m_listeners.remove(id); }

  TFx *getFx() const { return m_fx; }
  void setFx(TFx *fx, bool doSwitchFxSettings = true);

  void notifyFxChanged() { m_listeners.notify(Event::FxChanged); }
  void notifyFxPresetSaved() { m_listeners.notify(Event::FxPresetSaved); }
  void notifyFxPresetRemoved() { m_listeners.notify(Event::FxPresetRemoved); }
  void onFxNodeDoubleClicked() {
    m_listeners.notify(Event::FxSettingsShouldBeSwitched);
  }

private:
  TFx *m_fx;
  TListenerList<Event> m_listeners;
};

#endif
