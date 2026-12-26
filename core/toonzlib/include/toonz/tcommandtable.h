#pragma once

#ifndef TCOMMANDTABLE_H
#define TCOMMANDTABLE_H

#include "tcommon.h"

#include <string>

#undef DVAPI
#undef DVVAR
#ifdef TOONZLIB_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

//! What a command does.
class CommandHandlerInterface {
public:
  virtual ~CommandHandlerInterface() {}
  virtual void execute() = 0;
};

//! Command identifier (e.g. "MI_Copy"): not the command's name ("&Copy").
typedef const char *CommandId;

//-----------------------------------------------------------------------------

//! A handler that calls a method of an object.
template <class T>
class CommandHandlerHelper final : public CommandHandlerInterface {
  T *m_target;
  void (T::*m_method)();

public:
  CommandHandlerHelper(T *target, void (T::*method)())
      : m_target(target), m_method(method) {}
  void execute() override { (m_target->*m_method)(); }
};

template <class T, typename R>
class CommandHandlerHelper2 final : public CommandHandlerInterface {
  T *m_target;
  void (T::*m_method)(R value);
  R m_value;

public:
  CommandHandlerHelper2(T *target, void (T::*method)(R), R value)
      : m_target(target), m_method(method), m_value(value) {}
  void execute() override { (m_target->*m_method)(m_value); }
};

//-----------------------------------------------------------------------------

//! The program's commands, as the tools and the selections need them: what
//! runs for a command, and the state of its menu item. The interface installs
//! its own (the Qt program's is CommandManager); without one, or until then
//! (the tools give their commands while the program's static objects are
//! made), handlers are kept here and handed over to the one installed.
class DVAPI TCommandTable {
public:
  virtual ~TCommandTable() {}

  //! Takes \p handler (nullptr: the command does nothing) and destroys the
  //! one there was.
  virtual void setHandler(CommandId id, CommandHandlerInterface *handler) = 0;
  virtual void execute(CommandId id)                                      = 0;

  //! The menu item's check mark; setting it does not run the command.
  virtual bool isChecked(CommandId id) const          = 0;
  virtual void setChecked(CommandId id, bool checked) = 0;
  virtual void setEnabled(CommandId id, bool enabled) = 0;

  //! Gives the menu item another text for a while; empty: its own again.
  virtual void setText(CommandId id, const std::wstring &text) = 0;

  static TCommandTable *instance();
  //! \p table must live as long as the program.
  static void install(TCommandTable *table);
};

#endif
