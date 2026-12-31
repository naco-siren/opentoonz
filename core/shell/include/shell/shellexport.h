#pragma once

#ifndef SHELLEXPORT_H
#define SHELLEXPORT_H

// The scene as a movie or as pictures (section 10 of
// doc/nexttoonz_native_shell_tools.md): what the form offers, and the render,
// which writes into a folder of its own beside the place where the files are to
// be. Only when all are written they go there; until then, and if it is
// cancelled or fails, what had been there stays as it was. The scene must not
// be edited meanwhile: the render reads the drawings themselves.

#include "tfilepath.h"
#include "tgeometry.h"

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

namespace nt {
class Engine;
}

class DVAPI ShellExport {
public:
  //! The movies need initMovieIo() (shell/shellmovie.h).
  enum class Format { Mp4, Mov, Png };
  static const char *ending(Format format);  //!< mp4
  static bool hasTransparency(Format format) { return format != Format::Mp4; }

  struct Settings {
    Format format = Format::Mp4;
    TFilePath folder;   //!< need not be there yet
    std::wstring name;  //!< without the ending
    bool isAll = true;
    int from = 1, to = 1;  //!< frames, both included; what they are if isAll
  };
  //! What the scene says: where it was exported to last, by the Qt
  //! application as well.
  static Settings settings(ShellApplication &app);
  static int frameCount(ShellApplication &app);  //!< of the whole scene

  static bool isSizeGood(Format format, const TDimension &size);
  static bool isNameGood(const std::wstring &name);
  static std::wstring fileName(const Settings &settings);  //!< the first one's
  //! The files that would be written over.
  static std::vector<TFilePath> existing(const Settings &settings);

  //! Main thread only, as everything here. One at a time.
  ShellExport(ShellApplication &app, nt::Engine &engine);
  //! Cancels, and waits, if it was not over.
  ~ShellExport();
  ShellExport(const ShellExport &)            = delete;
  ShellExport &operator=(const ShellExport &) = delete;

  //! The settings become the scene's, and the render begins, once each frame
  //! was made ready, which takes a while with a large scene; so does what the
  //! renderer does on the main thread before the first one, after this has
  //! returned. \p meanwhile is called in between, for the window's events: it
  //! may cancel(), and must not touch the scene or end this. False: it is over
  //! already.
  bool start(const Settings &settings,
             const std::function<void()> &meanwhile = nullptr);

  enum class State { Preparing, Rendering, Finishing, Done, Canceled, Failed };
  //! To be called again and again, until isOver().
  State work();
  bool isOver() const;
  int framesDone() const;   //!< While Preparing, those that are ready.
  int framesTotal() const;  //!< 0: not known yet

  void cancel();  //!< Goes on until the frames that are at work are done.

  std::wstring problem() const;                 //!< why it failed, a sentence
  const std::vector<TFilePath> &files() const;  //!< when it is Done, in order

  //! For tests: each file is written as if the disk were full.
  void setIsFull(bool isFull);

private:
  class Imp;
  std::unique_ptr<Imp> m_imp;
};

#endif
