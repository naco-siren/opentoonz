#pragma once

#ifndef TSELECTION_H
#define TSELECTION_H

#include "toonz/tcommandtable.h"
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

//=============================================================================
// TSelection
//-----------------------------------------------------------------------------

//! What is selected, of one kind (cells, strokes, hooks...); at most one
//! selection is current (TSelectionHandleCore), and its commands are those
//! that work.
class DVAPI TSelection {
public:
  class View {
  public:
    virtual ~View() {};

    virtual void onSelectionChanged() = 0;
    virtual void enableCommands() {}
  };

  typedef std::vector<std::pair<std::string, std::wstring>> CommandNames;

public:
  TSelection();
  virtual ~TSelection();

  // override this to define selection related commands
  virtual void enableCommands() {
    if (m_view) m_view->enableCommands();
  }

  // call selection handler enableCommand()
  void enableCommand(CommandId cmdId, CommandHandlerInterface *handler);

  // overridden enableCommands() will call enableCommand()
  template <class T>
  inline void enableCommand(T *target, CommandId cmdId, void (T::*method)()) {
    enableCommand(cmdId, new CommandHandlerHelper<T>(target, method));
  }

  template <class T, typename R>
  inline void enableCommand(T *target, CommandId cmdId, void (T::*method)(R),
                            R value) {
    enableCommand(cmdId,
                  new CommandHandlerHelper2<T, R>(target, method, value));
  }

  void makeCurrent();
  void makeNotCurrent();
  static TSelection *getCurrent();
  static void setCurrent(TSelection *selection);

  virtual bool isEmpty() const = 0;

  //! Whether these are styles of a palette: a tool that changes the current
  //! style unselects them first.
  virtual bool isStyleSelection() const { return false; }
  virtual void selectNone()    = 0;
  virtual bool keepItemsWhenFocusMovesTo(TSelection *) const { return false; }

  void setView(View *view) { m_view = view; }
  View *getView() const { return m_view; }

  void notifyView();

  // specify alternative command name when the selection is current.
  // the commands must be "Edit" category.
  const CommandNames &alternativeCommandNames() const {
    return m_alternativeCommandNames;
  }

private:
  View *m_view;

protected:
  CommandNames m_alternativeCommandNames;
};

#endif  // TSELECTION_H
