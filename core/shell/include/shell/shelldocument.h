#pragma once

#ifndef SHELLDOCUMENT_H
#define SHELLDOCUMENT_H

// The scene a native shell has open: new, open, save, undo, the frame and the
// column (section 7 of doc/nexttoonz_native_shell_tools.md). The rules are
// those of the Qt application's IoCmd (toonz/sources/toonz/iocommand.cpp),
// without importing from another project, copying the levels of a scene's own
// folder elsewhere, subxsheets, automatic saves and the recent files.
//
// Everything on the main thread.

#include "tfilepath.h"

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
class ToonzScene;

namespace nt {
class Engine;
}

class DVAPI ShellDocument {
public:
  //! What is asked and told on screen.
  class DVAPI Host {
  public:
    enum class Answer { Save, DontSave, Cancel };
    virtual ~Host() {}
    //! The scene has changes that are not saved.
    virtual Answer askToSave(const std::wstring &sceneName) = 0;
    //! False: not to go on.
    virtual bool askToContinue(const std::wstring &question) = 0;
    //! Where to save a scene that was never saved; false: nowhere.
    virtual bool askWhereToSave(TFilePath &path)   = 0;
    virtual void tell(const std::wstring &message) = 0;
  };

  ShellDocument(ShellApplication &app, nt::Engine &engine, Host &host);
  ShellDocument(const ShellDocument &)            = delete;
  ShellDocument &operator=(const ShellDocument &) = delete;

  // Each asks about what is not saved first, and says on screen what went
  // wrong. False: the scene that was open still is, and as it was.

  bool newScene();
  bool open(const TFilePath &path);

  // False: not all was saved, and it counts as changed still.

  bool save();
  //! \p path was agreed on: a scene there is written over.
  bool saveAs(const TFilePath &path);

  //! The scene may be let go: it is saved, or the user does not want it to be.
  bool mayLeave();

  //! The program ends: the scene goes, and with it the folder of one that was
  //! never saved. Nobody is asked.
  void close();

  bool isModified() const;
  std::wstring name() const;

  //! False: nothing to undo, or the tool is at work.
  bool undo();
  bool redo();

  void stepFrame(int by);
  void stepColumn(int by);

private:
  ShellApplication &m_app;
  nt::Engine &m_engine;
  Host &m_host;
  bool m_isSaving = false;

  ToonzScene *scene() const;
  void letGoOfScene();
  void show(ToonzScene *scene);
  bool write(const TFilePath &path);
  bool writeLevels();
};

#endif
