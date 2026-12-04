#pragma once

#ifndef TCOLUMNHANDLECORE_H
#define TCOLUMNHANDLECORE_H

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

// The current column without Qt (step 16c of doc/nexttoonz_core_noqt.md, decision
// Q16-A (b)): the state and what changes it; what was a Qt signal is an
// event for the listeners (tlistenerlist.h: called at once, after the state
// changed, in the order they were added). The interface uses the Qt class
// of the old name, TColumnHandle (toonz/tcolumnhandle.h, toonzqt), which is one of these
// and emits the signals as before.

class TXshColumn;

class DVAPI TColumnHandleCore {
public:
  enum class Event { ColumnIndexSwitched };
  typedef std::function<void(Event event)> Listener;

  TColumnHandleCore();
  virtual ~TColumnHandleCore();

  int addListener(Listener listener) {
    return m_listeners.add(std::move(listener));
  }
  void removeListener(int id) { m_listeners.remove(id); }

  TXshColumn *getColumn() const;
  void setColumn(TXshColumn *column);

  int getColumnIndex() const { return m_columnIndex; }
  void setColumnIndex(int index);

  void notifyColumnIndexSwitched() {
    m_listeners.notify(Event::ColumnIndexSwitched);
  }

private:
  TXshColumn *m_column;
  int m_columnIndex;
  TListenerList<Event> m_listeners;
};

#endif
