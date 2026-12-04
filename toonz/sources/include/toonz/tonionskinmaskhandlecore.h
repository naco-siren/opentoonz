#pragma once

#ifndef TONIONSKINMASKHANDLECORE_H
#define TONIONSKINMASKHANDLECORE_H

#include "tcommon.h"
#include "tlistenerlist.h"
#include "toonz/onionskinmask.h"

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

// The onion skin mask without Qt (step 16c of doc/nexttoonz_core_noqt.md, decision
// Q16-A (b)): the state and what changes it; what was a Qt signal is an
// event for the listeners (tlistenerlist.h: called at once, after the state
// changed, in the order they were added). The interface uses the Qt class
// of the old name, TOnionSkinMaskHandle (toonz/tonionskinmaskhandle.h, toonzqt), which is one of these
// and emits the signals as before.

class DVAPI TOnionSkinMaskHandleCore {
public:
  enum class Event { OnionSkinMaskChanged, OnionSkinMaskSwitched };
  typedef std::function<void(Event event)> Listener;

  TOnionSkinMaskHandleCore();
  virtual ~TOnionSkinMaskHandleCore();

  int addListener(Listener listener) {
    return m_listeners.add(std::move(listener));
  }
  void removeListener(int id) { m_listeners.remove(id); }

  const OnionSkinMask &getOnionSkinMask() const;
  void setOnionSkinMask(const OnionSkinMask &onionSkinMask);

  void notifyOnionSkinMaskChanged() {
    m_listeners.notify(Event::OnionSkinMaskChanged);
  }

  void clear();

private:
  OnionSkinMask m_onionSkinMask;
  TListenerList<Event> m_listeners;
};

#endif
