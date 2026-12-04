#pragma once

#ifndef TXSHLEVELHANDLECORE_H
#define TXSHLEVELHANDLECORE_H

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

// The current level without Qt (step 16c of doc/nexttoonz_core_noqt.md, decision
// Q16-A (b)): the state and what changes it; what was a Qt signal is an
// event for the listeners (tlistenerlist.h: called at once, after the state
// changed, in the order they were added). The interface uses the Qt class
// of the old name, TXshLevelHandle (toonz/txshlevelhandle.h, toonzqt), which is one of these
// and emits the signals as before.

class TXshLevel;
class TXshSimpleLevel;

class DVAPI TXshLevelHandleCore {
public:
  enum class Event {
    XshLevelSwitched,  //!< the level: the one before, if it still exists
    XshLevelChanged,
    XshLevelViewChanged,
    XshLevelTitleChanged,
    XshCanvasSizeChanged
  };
  typedef std::function<void(Event event, TXshLevel *level)> Listener;

  TXshLevelHandleCore();
  virtual ~TXshLevelHandleCore();

  int addListener(Listener listener) {
    return m_listeners.add(std::move(listener));
  }
  void removeListener(int id) { m_listeners.remove(id); }

  TXshLevel *getLevel() const;
  TXshSimpleLevel *getSimpleLevel() const;  // helper function: returns
                                            // getLevel()->getSimpleLevel() or 0
  void setLevel(TXshLevel *level);

  void notifyLevelChange() {
    m_listeners.notify(Event::XshLevelChanged, nullptr);
  }
  void notifyLevelViewChange() {
    m_listeners.notify(Event::XshLevelViewChanged, nullptr);
  }
  void notifyLevelTitleChange() {
    m_listeners.notify(Event::XshLevelTitleChanged, nullptr);
  }
  void notifyCanvasSizeChange() {
    m_listeners.notify(Event::XshCanvasSizeChanged, nullptr);
  }

private:
  TXshLevel *m_level;
  TListenerList<Event, TXshLevel *> m_listeners;
};

#endif
