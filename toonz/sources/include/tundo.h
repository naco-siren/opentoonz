#pragma once

#ifndef T_UNDO_INCLUDED
#define T_UNDO_INCLUDED

#include <memory>

// TnzCore includes
#include "tsmartpointer.h"

// Qt includes

// ---------------------------------------------------------------------------
// TEMPORARY EXCEPTION, Phase 2 step 10h of doc/nexttoonz_core_noqt.md, to be
// REMOVED in step 16. Do NOT copy this pattern for anything else.
//
// The rule is that a core class looks the same in the build with Qt and in
// the one without (Qt types forward-declared, their members defined in
// *_qt.cpp). TUndo and TUndoManager are the one exception: the history
// string (a virtual returning QString) and the manager (a QObject with
// signals) exist only with Qt, so that tnzbase, which includes this header
// for its parameters' undos, builds without Qt; step 16 replaces both
// (the history string as a TTranslatableText, the manager's signals as
// observers) and removes these conditions. Without Qt, TUndoManager and
// TUndoScopedBlock are not declared at all: nothing in that build can hand
// an undo to the Qt side.
// ---------------------------------------------------------------------------
#if defined(QT_CORE_LIB) && !defined(NEXTTOONZ_WITH_QT)
#error "tundo.h: a target with QtCore but without NEXTTOONZ_WITH_QT would see the other layout of TUndo"
#endif
#ifdef NEXTTOONZ_WITH_QT
#include <QObject>
#include <QString>
#endif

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
#ifdef NEXTTOONZ_WITH_QT  // temporary exception, see the top of the file
  virtual QString getHistoryString() {
    return QObject::tr("Unidentified Action");
  }
#endif
  virtual int getHistoryType() { return 0; }  // HistoryType::Unidentified

private:
  // Noncopyable
  TUndo(const TUndo &undo);
  TUndo &operator=(const TUndo &undo);
};

//************************************************************************
//    TUndoManager  class
//************************************************************************

#ifdef NEXTTOONZ_WITH_QT  // temporary exception, see the top of the file

class DVAPI TUndoManager final : public QObject {
  Q_OBJECT

public:
  TUndoManager();
  ~TUndoManager();

  static TUndoManager *manager();

  void beginBlock();
  void endBlock();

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

Q_SIGNALS:

  void historyChanged();

  void somethingChanged();

private:
  struct TUndoManagerImp;
  std::unique_ptr<TUndoManagerImp> m_imp;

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

#endif  // NEXTTOONZ_WITH_QT

#endif  // T_UNDO_INCLUDED
