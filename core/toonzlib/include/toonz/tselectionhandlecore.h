#pragma once

#ifndef TSELECTIONHANDLECORE_H
#define TSELECTIONHANDLECORE_H

#include "tlistenerlist.h"
#include "tcommon.h"

#include <string>
#include <utility>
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

class TSelection;
class CommandHandlerInterface;

//=============================================================================
// TSelectionHandleCore
//-----------------------------------------------------------------------------

//! The current selection, without Qt; the interface's, with Qt signals, is
//! TSelectionHandle (toonzqt).
class DVAPI TSelectionHandleCore {
public:
  enum class Event {
    SelectionSwitched,  //!< the two selections: the one before, the new one
    SelectionChanged    //!< the current one, twice
  };
  typedef std::function<void(Event event, TSelection *oldSelection,
                             TSelection *selection)>
      Listener;

private:
  std::vector<TSelection *> m_selectionStack;
  std::vector<std::string> m_enabledCommandIds;
  TListenerList<Event, TSelection *, TSelection *> m_listeners;

public:
  TSelectionHandleCore();
  virtual ~TSelectionHandleCore();

  int addListener(Listener listener) {
    return m_listeners.add(std::move(listener));
  }
  void removeListener(int id) { m_listeners.remove(id); }

  TSelection *getSelection() const;
  void setSelection(TSelection *selection);

  void pushSelection();
  void popSelection();

  // called by TSelection::enableCommand
  void enableCommand(std::string cmdId, CommandHandlerInterface *handler);
  //! The current selection has given it something to do.
  bool isCommandEnabled(const std::string &cmdId) const;

  void notifySelectionChanged();

  //! The program's. The first time it is asked for, makes the one
  //! setMaker() was given, a TSelectionHandleCore without it.
  static TSelectionHandleCore *getCurrent();
  //! For the interface: called before getCurrent().
  static void setMaker(TSelectionHandleCore *(*maker)());
};

#endif
