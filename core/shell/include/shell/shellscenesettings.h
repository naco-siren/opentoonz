#pragma once

#ifndef SHELLSCENESETTINGS_H
#define SHELLSCENESETTINGS_H

// The camera's size and the frame rate, as the form of a native shell has them
// (section 10.4 of doc/nexttoonz_native_shell_tools.md): what it offers, what
// it takes, and both changed in one step of undo.

#include "tgeometry.h"
#include "toonz/txsheetcmdcontext.h"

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

class DVAPI ShellSceneSettings {
public:
  //! Pixels to a side. (The scene may come with more: that can stay.)
  static const int MaxSide = 8192;

  struct Preset {
    const char *name;
    TDimension size;
  };
  static const std::vector<Preset> &presets();
  static const std::vector<double> &rates();

  //! What was typed; false: it is no number, or one that cannot be. The
  //! decimals may be behind a comma.
  static bool readSide(const std::string &text, int &side);
  static bool readRate(const std::string &text, double &rate);
  static std::string rateText(double rate);  //!< 24, 23.976

  explicit ShellSceneSettings(ShellApplication &app);
  TDimension size() const;  //!< of the current camera, in pixels
  double rate() const;
  //! Nothing done if both are what they were, or a tool is at work.
  TCmdResult set(const TDimension &size, double rate);

private:
  ShellApplication &m_app;
};

#endif
