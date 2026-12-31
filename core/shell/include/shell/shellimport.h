#pragma once

#ifndef SHELLIMPORT_H
#define SHELLIMPORT_H

// Pictures and drawings from elsewhere become levels of the scene (section 11
// of doc/nexttoonz_native_shell_tools.md). The files are always copied into
// the project, on another thread, and what they are copied from is left as it
// is; when all are there the levels are put into the cells, in one step of
// undo. What the user is asked, and is shown meanwhile, is the window's.

#include "tfilepath.h"
#include "toonz/txsheetcmdcontext.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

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

class DVAPI ShellImport {
public:
  //! What is going to be a level.
  struct Source {
    TFilePath chosen;               //!< the file, or the first one, chosen
    std::vector<TFilePath> frames;  //!< in order; one, unless it is a sequence
    //! Only one of the frames was chosen: the user is asked, and all are taken
    //! if this stays true. False: the chosen one alone.
    bool isToAsk = false, isWhole = true;
  };

  //! Why a file was not taken.
  struct Problem {
    enum Reason { Kind, IsFolder, CannotRead, CannotWrite, DiskFull };
    TFilePath file;
    Reason reason;
    std::wstring text() const;  //!< a sentence for the user
  };

  //! What the chosen files are: numbered ones that belong together are one
  //! level, whichever way the number is written (shot.0001.png, shot_0001.png,
  //! shot0001.png, 0001.png). Reads the folders they are in.
  static std::vector<Source> look(const std::vector<TFilePath> &chosen,
                                  std::vector<Problem> &problems);
  //! The endings of what is read, in small letters: for the file panel.
  static const std::vector<std::string> &types();

  //! To the current cell. Main thread only, as everything here.
  ShellImport(ShellApplication &app, std::vector<Source> sources);
  //! Cancels, if it was not finished.
  ~ShellImport();
  ShellImport(const ShellImport &)            = delete;
  ShellImport &operator=(const ShellImport &) = delete;

  //! Begins to copy. False: the user does not want the layers above to get
  //! other numbers, and nothing was done.
  bool start();
  double progress() const;  //!< 0 to 1
  bool isCopied() const;    //!< finish() does not have to wait
  //! What was copied goes. Waits for the file that is being read.
  void cancel();
  //! Puts the levels into the cells. What failed is left out, and its files
  //! go: problems() has it. Nothing done if there was nothing else.
  TCmdResult finish();
  const std::vector<Problem> &problems() const;

  //! Asked before each piece of a file is written, on the other thread; what
  //! it returns, unless 0, is the errno of that. For tests.
  void setCheck(std::function<int()> check);

private:
  class Imp;
  std::unique_ptr<Imp> m_imp;
};

#endif
