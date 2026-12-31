#pragma once

#ifndef SHELLRECOVERY_H
#define SHELLRECOVERY_H

// What the user did since the last save, kept beside the scene in case the
// program ends without having asked (section 9.19 of
// doc/nexttoonz_native_shell_tools.md). Unlike the Qt application's automatic
// save it never writes the scene's own files: the copy is in a folder of its
// own, goes when the scene is saved or let go, and is offered at the next
// start when it is still there.
//
// The main thread only takes copies, a drawing at a time, so that nothing is
// held up; another thread compares, compresses and writes. The scene is copied
// in one go when all its changed drawings are, so what is there always fits
// together, and the list of what belongs to it is replaced last.

#include "tfilepath.h"

#include <ctime>
#include <memory>
#include <string>

#undef DVAPI
#undef DVVAR
#ifdef TNZSHELL_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

class ShellApplication;
class ShellDocument;

class DVAPI ShellRecovery {
public:
  //! \p folder is made when there is something to write. One of the program's
  //! own: nothing else may be in it. The copy goes when \p document is saved
  //! or let go.
  ShellRecovery(ShellApplication &app, ShellDocument &document,
                const TFilePath &folder);
  //! What was copied stays: the document is closed before, unless something
  //! went wrong.
  ~ShellRecovery();
  ShellRecovery(const ShellRecovery &)            = delete;
  ShellRecovery &operator=(const ShellRecovery &) = delete;

  //! A few milliseconds' worth of copying, if it is time for that and the tool
  //! is not at work. When to call it again, in seconds.
  double work();

  //! How long after a change, in seconds: the preference of the Qt application
  //! when somebody changed it, else two minutes.
  static double preferredDelay();
  void setDelay(double seconds);

  //! Asks about each copy a program left that is no longer there, the newest
  //! first, until one is opened. True: one was.
  bool offer();

  //! Waits until all that was copied is written; for tests.
  void finish();
  //! How often the list was written, and how many drawings; for tests.
  int writtenLists() const;
  int writtenDrawings() const;

private:
  class Imp;
  std::unique_ptr<Imp> m_imp;
};

#endif
