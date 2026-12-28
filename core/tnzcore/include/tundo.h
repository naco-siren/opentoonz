#pragma once

#ifndef T_UNDO_INCLUDED
#define T_UNDO_INCLUDED

#include <memory>

// TnzCore includes
#include "tsmartpointer.h"

#include "tlistenerlist.h"

#include <functional>
#include <string>

#undef DVAPI
#undef DVVAR
#ifdef TNZCORE_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

//************************************************************************
//    TUndo  class
//************************************************************************

class DVAPI TUndo {
public:
  // To be called in the last of the block when undo
  bool m_isLastInBlock = true;
  // To be called in the last of the block when redo
  bool m_isLastInRedoBlock = true;

public:
  TUndo() {}
  virtual ~TUndo() {}

  virtual int getSize() const = 0;

  virtual void undo() const = 0;
  virtual void redo() const = 0;

  virtual void onAdd() {}

  // for history viewer panel
  //! The text the history panel shows, in the interface's language (step
  //! 16 of doc/nexttoonz_core_noqt.md: a QString before). By default
  //! "Unidentified Action", translated in the build with Qt as
  //! QObject::tr did.
  virtual std::wstring getHistoryString();
  virtual int getHistoryType() { return 0; }  // HistoryType::Unidentified

private:
  // Noncopyable
  TUndo(const TUndo &undo);
  TUndo &operator=(const TUndo &undo);
};

//************************************************************************
//    TUndoManager  class
//************************************************************************

class DVAPI TUndoManager final {

public:
  TUndoManager();
  ~TUndoManager();

  static TUndoManager *manager();

  void beginBlock();
  void endBlock();

  //! While a step is being undone or done again it is put aside, and added when
  //! that is over (with a block the same).
  void add(TUndo *undo);

  bool undo();
  bool redo();

  void reset();

  /*!If forward = false remove n elements in the stack before m_imp->m_current;
else if forward = true remove n elements in the stack after m_imp->m_current.
If n = -1 remove all elements before or after m_imp->m_current.*/

  void popUndo(int n = -1, bool forward = false);

  //! undo() and redo() methods call TUndoManager::manager()->skip() if
  //! they want another undo/redo performed

  void skip();

  //! Set the size of memory used for undo redo.
  //! \b memorySyze is expressed in MB
  void setUndoMemorySize(int memorySyze);

  // for history viewer pane
  int getHistoryCount();
  int getCurrentHistoryIndex();
  TUndo *getUndoItem(int index);

  //! What the manager tells when the history changes (the signals of a
  //! QObject before step 16; the interface gets them as Qt signals from
  //! TUndoManagerSignals, toonzqt): HistoryChanged when the list or the
  //! current position changes, SomethingChanged after an undo is added
  //! (and done). The rules of TListenerList (tlistenerlist.h).
  enum class Event { HistoryChanged, SomethingChanged };
  typedef std::function<void(Event event)> Listener;
  int addListener(Listener listener) {
    return m_listeners.add(std::move(listener));
  }
  void removeListener(int id) { m_listeners.remove(id); }

private:
  TListenerList<Event> m_listeners;

private:
  struct TUndoManagerImp;
  std::unique_ptr<TUndoManagerImp> m_imp;

  void addWhatWasAddedMeanwhile();

private:
  // Noncopyable
  TUndoManager(const TUndoManager &);
  TUndoManager &operator=(const TUndoManager &);
};

//************************************************************************
//    TUndoScopedBlock  class
//************************************************************************

struct TUndoScopedBlock {
  TUndoScopedBlock() { TUndoManager::manager()->beginBlock(); }
  ~TUndoScopedBlock() { TUndoManager::manager()->endBlock(); }

private:
  // Noncopyable
  TUndoScopedBlock(const TUndoScopedBlock &);
  TUndoScopedBlock &operator=(const TUndoScopedBlock &);
};

#endif  // T_UNDO_INCLUDED
